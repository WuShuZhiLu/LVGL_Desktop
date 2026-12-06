/**
 * @file    process_runtime.cpp
 * @brief   后台应用运行时:app-host 在回桌面时挂起而不是退出
 */
#include <ldesk/app/process_runtime.h>
#include <ldesk/display/display_backend.h>
#include <ldesk/input/input_router.h>
#include <ldesk/core/conf.h>
#include <ldesk/core/log.h>
#include <ldesk/settings.h>
#include <ldesk/shell/shell.h>

#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <spawn.h>
#include <string>
#include <sys/socket.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

namespace ldesk
{

namespace
{

struct UiSettings
{
    std::string theme;
    std::string locale;
    std::string wallpaper;
    std::string rotation;

    bool operator!=(const UiSettings &other) const
    {
        return theme != other.theme || locale != other.locale ||
               wallpaper != other.wallpaper || rotation != other.rotation;
    }
};

UiSettings read_ui_settings()
{
    ldesk_settings_init(nullptr);
    return {ldesk_settings_get("theme.mode", ""),
            ldesk_settings_get("i18n.locale", ""),
            ldesk_settings_get("ui.wallpaper", ""),
            ldesk_settings_get("display.rotation", "")};
}

bool send_byte(int fd, char value)
{
    if (fd < 0) return false;
    ssize_t written;
    do
    {
        written = send(fd, &value, 1, MSG_NOSIGNAL);
    } while (written < 0 && errno == EINTR);
    return written == 1;
}

bool recv_byte(int fd, char &value)
{
    if (fd < 0) return false;
    ssize_t got;
    do
    {
        got = recv(fd, &value, 1, 0);
    } while (got < 0 && errno == EINTR);
    return got == 1;
}

bool recv_exact(int fd, void *data, size_t size)
{
    if (fd < 0) return false;
    uint8_t *out = static_cast<uint8_t *>(data);
    size_t filled = 0;
    while (filled < size)
    {
        ssize_t got;
        do
        {
            got = recv(fd, out + filled, size - filled, 0);
        } while (got < 0 && errno == EINTR);
        if (got <= 0) return false;
        filled += (size_t)got;
    }
    return true;
}

void restart_async(void *user_data)
{
    auto *callback = static_cast<std::function<void()> *>(user_data);
    if (callback != nullptr)
    {
        if (*callback) (*callback)();
        delete callback;
    }
}

/* Reaping an app-host can take hundreds of milliseconds: it deletes the LVGL
   widget tree, unloads the .so and tears down its DRM/input fds. Never block
   the Shell UI thread on that; wait for the child on a detached thread. */
void reap_async(pid_t pid, std::string app_id)
{
    if (pid <= 0) return;
    std::thread([pid, app_id = std::move(app_id)]() {
        int status = 0;
        bool reaped = false;
        for (int attempt = 0; attempt < 400; attempt++)
        {
            const pid_t rc = waitpid(pid, &status, WNOHANG);
            if (rc == pid)
            {
                reaped = true;
                break;
            }
            if (rc < 0)
            {
                if (errno == EINTR) continue;
                /* Another reaper (close_all) may have taken this child. */
                if (errno == ECHILD) return;
                break;
            }
            usleep(5000);
        }
        if (!reaped)
        {
            kill(pid, SIGTERM);
            while (waitpid(pid, &status, 0) < 0 && errno == EINTR) { }
        }
        if (WIFEXITED(status))
        {
            LDESK_LOGI("app %s exited (code=%d)", app_id.c_str(),
                       WEXITSTATUS(status));
        }
        else if (WIFSIGNALED(status))
        {
            LDESK_LOGW("app %s crashed (signal=%d)", app_id.c_str(),
                       WTERMSIG(status));
        }
    }).detach();
}

} /* namespace */

void ProcessRuntime::set_context(IDisplayBackend *backend, InputRouter *input,
                                 const ConfDisplay *display, const ConfInput *input_conf)
{
    m_backend = backend;
    m_input = input;
    m_display = display;
    m_input_conf = input_conf;
}

bool ProcessRuntime::spawn_host(const AppInfo &app, AppInstance &inst)
{
    const char *host_env = getenv("LDESK_APP_HOST");
    const char *host_path = (host_env != nullptr && host_env[0] != '\0')
                                ? host_env : "/usr/local/bin/ldesk-app-host";

    int handshake[2] = {-1, -1};
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, handshake) != 0)
    {
        LDESK_LOGE("app handshake socket failed: %s", strerror(errno));
        return false;
    }

    LDESK_LOGI("app %s starting (%s)", app.id.c_str(), app.so_path.c_str());
    /* Stop the capture thread before dropping DRM master: a cursor-plane
       ioctl after the drop would fail and disable hardware cursor for good. */
    m_input->suspend();
    m_backend->yield();

    /* Build the child environment in the parent.  posix_spawn uses
       CLONE_VFORK internally, which is safe in a process that now has LVGL
       draw-unit threads; fork()+setenv() in the child would be fragile. */
    char number[32];
    snprintf(number, sizeof(number), "%d", handshake[1]);
    setenv("LDESK_EXIT_FD", number, 1);
    setenv("LDESK_APP_SO", app.so_path.c_str(), 1);
    setenv("LDESK_DISPLAY_BACKEND", m_display->backend.c_str(), 1);
    setenv("LDESK_DISPLAY_DEVICE", m_display->device.c_str(), 1);
    snprintf(number, sizeof(number), "%d", m_display->width);
    setenv("LDESK_DISPLAY_WIDTH", number, 1);
    snprintf(number, sizeof(number), "%d", m_display->height);
    setenv("LDESK_DISPLAY_HEIGHT", number, 1);
    snprintf(number, sizeof(number), "%d", m_display->rotation);
    setenv("LDESK_DISPLAY_ROTATION", number, 1);
    float diagonal = m_display->diagonal_in;
    if (diagonal <= 0.0f && m_backend->dpi() > 0)
    {
        const double pixels = std::sqrt((double)m_display->width * m_display->width +
                                        (double)m_display->height * m_display->height);
        diagonal = (float)(pixels / m_backend->dpi());
    }
    snprintf(number, sizeof(number), "%.2f", diagonal);
    setenv("LDESK_DISPLAY_DIAGONAL_IN", number, 1);
    setenv("LDESK_INPUT_TOUCH", m_input_conf->touch.c_str(), 1);
    setenv("LDESK_INPUT_MOUSE", m_input_conf->mouse.c_str(), 1);
    setenv("LDESK_INPUT_KEYBOARD", m_input_conf->keyboard.c_str(), 1);
    setenv("LDESK_INPUT_SOFTKEY", m_input_conf->softkey.c_str(), 1);
    if (!m_next_file.empty())
    {
        setenv("LDESK_APP_FILE", m_next_file.c_str(), 1);
        m_next_file.clear();
    }
    else
    {
        unsetenv("LDESK_APP_FILE");
    }

    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_addclose(&actions, handshake[0]);
    char *child_argv[] = {const_cast<char *>("ldesk-app-host"), nullptr};
    pid_t pid = -1;
    const int spawn_rc = posix_spawn(&pid, host_path, &actions, nullptr,
                                     child_argv, environ);
    posix_spawn_file_actions_destroy(&actions);
    if (spawn_rc != 0)
    {
        LDESK_LOGE("spawn app-host failed: %s", strerror(spawn_rc));
        close(handshake[0]);
        close(handshake[1]);
        m_backend->acquire();
        m_backend->restore();
        m_input->resume(*m_input_conf, m_backend->width(), m_backend->height(),
                        m_display->rotation);
        return false;
    }

    close(handshake[1]);
    inst.control_fd = handshake[0];
    inst.pid = (int)pid;
    inst.suspended = false;
    return true;
}

char ProcessRuntime::wait_handoff(AppInstance &inst)
{
    for (;;)
    {
        char message = 0;
        if (!recv_byte(inst.control_fd, message))
        {
            LDESK_LOGW("app-host ended without a display handoff");
            return 0;
        }
        if (message != 'L')
        {
            return message;
        }

        /* 'L' + u16 app_len + u16 path_len + app_id + path.  The app follows
           this with its normal background handoff ('R'). */
        uint8_t lengths[4] = {};
        if (!recv_exact(inst.control_fd, lengths, sizeof(lengths)))
        {
            return 0;
        }
        const size_t app_len = (size_t)lengths[0] | ((size_t)lengths[1] << 8);
        const size_t path_len = (size_t)lengths[2] | ((size_t)lengths[3] << 8);
        if (app_len == 0 || app_len > 255 || path_len > 4096)
        {
            LDESK_LOGW("app-host sent an invalid launch request");
            return 0;
        }
        std::string app(app_len, '\0');
        std::string path(path_len, '\0');
        if (!recv_exact(inst.control_fd, app.data(), app_len) ||
            !recv_exact(inst.control_fd, path.data(), path_len))
        {
            return 0;
        }
        m_pending_launch_id = app;
        m_pending_launch_file = path;
        LDESK_LOGI("app requested launch: %s (%s)", app.c_str(), path.c_str());
    }
}

void ProcessRuntime::take_display_back(AppInstance &inst, char message)
{
    m_backend->acquire();
    /* Resume input before the (possibly vblank-blocking) SetCrtc: taps that
       land during the display handoff are captured instead of being dropped
       on the floor. */
    if (!m_input->resume(*m_input_conf, m_backend->width(), m_backend->height(),
                         m_display->rotation))
    {
        LDESK_LOGW("input: failed to resume after app %s",
                   inst.app != nullptr ? inst.app->id.c_str() : "?");
    }
    m_backend->restore();
    if (message == 'R' || message == 'X')
    {
        send_byte(inst.control_fd, 'A');
    }
}

void ProcessRuntime::finish_instance(AppInstance &inst)
{
    if (inst.control_fd >= 0)
    {
        close(inst.control_fd);
        inst.control_fd = -1;
    }
    if (inst.pid > 0)
    {
        reap_async((pid_t)inst.pid,
                   inst.app != nullptr ? inst.app->id : std::string("?"));
        inst.pid = -1;
    }
    inst.running = false;
    inst.suspended = false;
}

void ProcessRuntime::apply_settings_change(const std::string &before_theme,
                                           const std::string &before_locale,
                                           const std::string &before_wallpaper,
                                           const std::string &before_rotation)
{
    const UiSettings after = read_ui_settings();
    const int saved_rotation = atoi(after.rotation.c_str());
    if (!after.rotation.empty() && m_display != nullptr &&
        saved_rotation != m_display->rotation && m_restart)
    {
        if (m_restart_pending == 0)
        {
            m_restart_pending = 1;
            /* Do not exec inside the app handoff call: AppManager still holds
               the instance. Run it from the next LVGL async cycle, after all
               bookkeeping has unwound. */
            auto *callback = new std::function<void()>(m_restart);
            lv_async_call(restart_async, callback);
        }
        return;
    }

    if (before_theme != after.theme || before_locale != after.locale ||
        before_wallpaper != after.wallpaper || before_rotation != after.rotation)
    {
        shell_reload();
    }
}

bool ProcessRuntime::start(const AppInfo &app, lv_obj_t *, AppInstance &inst)
{
    if (m_backend == nullptr || m_input == nullptr || m_display == nullptr ||
        m_input_conf == nullptr)
    {
        LDESK_LOGE("process runtime has no context");
        return false;
    }

    const UiSettings before = read_ui_settings();
    if (!spawn_host(app, inst))
    {
        return false;
    }

    /* app-host keeps running after the user returns home.  The first
       handoff therefore means "the app is now in the background", not
       "the app exited". */
    const char message = wait_handoff(inst);
    take_display_back(inst, message);
    if (message == 'R')
    {
        inst.running = true;
        inst.suspended = true;
        LDESK_LOGI("app %s suspended in background", app.id.c_str());
    }
    else
    {
        finish_instance(inst);
    }

    apply_settings_change(before.theme, before.locale, before.wallpaper,
                          before.rotation);
    return true;
}

void ProcessRuntime::set_foreground(AppInstance &inst, bool foreground)
{
    if (!foreground || !inst.running || inst.control_fd < 0)
    {
        return;
    }

    const std::string before_theme = ldesk_settings_get("theme.mode", "");
    const std::string before_locale = ldesk_settings_get("i18n.locale", "");
    const std::string before_wallpaper = ldesk_settings_get("ui.wallpaper", "");
    const std::string before_rotation = ldesk_settings_get("display.rotation", "");

    m_input->suspend();
    m_backend->yield();
    if (!send_byte(inst.control_fd, 'G'))
    {
        LDESK_LOGW("app %s resume failed: %s",
                   inst.app != nullptr ? inst.app->id.c_str() : "?",
                   strerror(errno));
        take_display_back(inst, 0);
        finish_instance(inst);
        return;
    }

    const char message = wait_handoff(inst);
    take_display_back(inst, message);
    if (message == 'R')
    {
        inst.running = true;
        inst.suspended = true;
        LDESK_LOGI("app %s suspended in background",
                   inst.app != nullptr ? inst.app->id.c_str() : "?");
    }
    else
    {
        finish_instance(inst);
    }

    apply_settings_change(before_theme, before_locale, before_wallpaper,
                          before_rotation);
}

void ProcessRuntime::stop(AppInstance &inst)
{
    if (inst.control_fd >= 0)
    {
        /* A suspended app-host blocks on this socket.  Ask it to exit; the
           display is already yielded, so no second DRM handoff is needed. */
        send_byte(inst.control_fd, 'Q');
        close(inst.control_fd);
        inst.control_fd = -1;
    }
    if (inst.pid > 0)
    {
        reap_async((pid_t)inst.pid,
                   inst.app != nullptr ? inst.app->id : std::string("?"));
        inst.pid = -1;
    }
    inst.running = false;
    inst.suspended = false;
}

void ProcessRuntime::wait_for_children(int timeout_ms)
{
    const auto deadline = std::chrono::steady_clock::now() +
                          std::chrono::milliseconds(timeout_ms);
    for (;;)
    {
        int status = 0;
        const pid_t rc = waitpid(-1, &status, WNOHANG);
        if (rc > 0) continue;
        if (rc < 0 && errno == EINTR) continue;
        if (rc < 0 && errno == ECHILD) return;
        if (std::chrono::steady_clock::now() >= deadline) return;
        usleep(2000);
    }
}

} /* namespace ldesk */
