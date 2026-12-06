/**
 * @file    process_runtime.cpp
 * @brief   让出模型运行时实现
 */
#include <ldesk/app/process_runtime.h>
#include <ldesk/display/display_backend.h>
#include <ldesk/input/input_router.h>
#include <ldesk/core/conf.h>
#include <ldesk/core/log.h>
#include <ldesk/settings.h>
#include <ldesk/shell/shell.h>

#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <spawn.h>
#include <string>
#include <sys/socket.h>
#include <sys/wait.h>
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

bool write_byte(int fd, char value)
{
    ssize_t written;
    do
    {
        written = write(fd, &value, 1);
    } while (written < 0 && errno == EINTR);
    return written == 1;
}

bool read_byte(int fd, char &value)
{
    ssize_t got;
    do
    {
        got = read(fd, &value, 1);
    } while (got < 0 && errno == EINTR);
    return got == 1;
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

bool ProcessRuntime::start(const AppInfo &app, lv_obj_t *, AppInstance &)
{
    if (m_backend == nullptr || m_input == nullptr || m_display == nullptr ||
        m_input_conf == nullptr)
    {
        LDESK_LOGE("process runtime has no context");
        return false;
    }

    const char *host_env = getenv("LDESK_APP_HOST");
    const char *host_path = (host_env != nullptr && host_env[0] != '\0')
                                ? host_env : "/usr/local/bin/ldesk-app-host";

    const UiSettings before = read_ui_settings();

    /* Socketpair handshake: app-host drops DRM master and tells us before it
       destroys its framebuffers; we restore the Shell scanout and ack. */
    int handshake[2] = {-1, -1};
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, handshake) != 0)
    {
        LDESK_LOGW("app handshake socket failed: %s", strerror(errno));
        handshake[0] = -1;
        handshake[1] = -1;
    }

    /* 让出显示与输入;只挂起后端,保留 LVGL indev,避免在事件回调里删除
       正在处理的 indev。 */
    LDESK_LOGI("app %s starting (%s)", app.id.c_str(), app.so_path.c_str());
    m_backend->yield();
    m_input->suspend();

    /* Build the child environment in the parent.  posix_spawn uses
       CLONE_VFORK internally, which is safe in a process that now has LVGL
       draw-unit threads; fork()+setenv() in the child would be fragile. */
    char number[32];
    if (handshake[1] >= 0)
    {
        snprintf(number, sizeof(number), "%d", handshake[1]);
        setenv("LDESK_EXIT_FD", number, 1);
    }
    else
    {
        unsetenv("LDESK_EXIT_FD");
    }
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

    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    if (handshake[0] >= 0)
    {
        posix_spawn_file_actions_addclose(&actions, handshake[0]);
    }
    char *child_argv[] = {const_cast<char *>("ldesk-app-host"), nullptr};
    pid_t pid = -1;
    const int spawn_rc = posix_spawn(&pid, host_path, &actions, nullptr,
                                     child_argv, environ);
    posix_spawn_file_actions_destroy(&actions);
    if (spawn_rc != 0)
    {
        LDESK_LOGE("spawn app-host failed: %s", strerror(spawn_rc));
        if (handshake[0] >= 0) close(handshake[0]);
        if (handshake[1] >= 0) close(handshake[1]);
        m_input->resume(*m_input_conf, m_backend->width(), m_backend->height(),
                        m_display->rotation);
        m_backend->acquire();
        return false;
    }

    m_pid = pid;
    if (handshake[0] >= 0) close(handshake[1]);

    /* Wait for the app to drop master, then take the scanout back before it
       destroys its buffers. EOF means it exited/crashed without the handshake. */
    char ready = 0;
    const bool app_ready = handshake[0] >= 0 && read_byte(handshake[0], ready) &&
                           ready == 'R';

    if (!m_input->resume(*m_input_conf, m_backend->width(), m_backend->height(),
                         m_display->rotation))
    {
        LDESK_LOGW("input: failed to resume after app %s", app.id.c_str());
    }
    m_backend->acquire();
    m_backend->restore();
    if (handshake[0] >= 0)
    {
        if (app_ready) write_byte(handshake[0], 'A');
        close(handshake[0]);
    }

    int status = 0;
    waitpid(pid, &status, 0);
    m_pid = -1;

    if (WIFEXITED(status))
    {
        LDESK_LOGI("app %s exited (code=%d)", app.id.c_str(), WEXITSTATUS(status));
    }
    else if (WIFSIGNALED(status))
    {
        LDESK_LOGW("app %s crashed (signal=%d)", app.id.c_str(), WTERMSIG(status));
    }

    /* A Settings app may have changed theme/language/wallpaper; only rebuild
       the Shell in that case. Terminal/Filemgr switches must not flicker. */
    const UiSettings after = read_ui_settings();
    const int saved_rotation = atoi(after.rotation.c_str());
    if (!after.rotation.empty() && m_display != nullptr &&
        saved_rotation != m_display->rotation)
    {
        /* Apply a saved orientation even if it was left pending by a previous
           session. Rotation is only read by the display backend at startup. */
        if (m_restart)
        {
            m_restart();
            return true;
        }
        LDESK_LOGW("display rotation changed, but this runtime cannot restart");
    }
    if (before != after)
    {
        shell_reload();
    }
    return true;
}

void ProcessRuntime::stop(AppInstance &)
{
    if (m_pid > 0)
    {
        kill(m_pid, SIGTERM);
    }
}

void ProcessRuntime::set_foreground(AppInstance &, bool)
{
}

} /* namespace ldesk */
