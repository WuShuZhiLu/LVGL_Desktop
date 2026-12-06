/**
 * @file    page_debug.cpp
 * @brief   Settings -> Debug: desktop MJPEG casting service
 */
#include "settings_internal.h"
#include <ldesk/async_task.h>

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <ifaddrs.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <signal.h>
#include <string>
#include <sys/wait.h>
#include <unistd.h>

namespace lds
{

namespace
{

constexpr const char *kCastPidFile = "/tmp/ldesk-cast.pid";
std::string g_cast_error;
bool g_cast_busy = false;

pid_t cast_pid()
{
    FILE *file = fopen(kCastPidFile, "r");
    if (file == nullptr) return -1;
    long pid = -1;
    const bool ok = fscanf(file, "%ld", &pid) == 1;
    fclose(file);
    return ok && pid > 0 ? (pid_t)pid : -1;
}

bool cast_running()
{
    const pid_t pid = cast_pid();
    if (pid <= 0) return false;
    return kill(pid, 0) == 0 || errno == EPERM;
}

std::string cast_ip()
{
    struct ifaddrs *ifaddr = nullptr;
    if (getifaddrs(&ifaddr) != 0) return "127.0.0.1";
    std::string fallback = "127.0.0.1";
    for (struct ifaddrs *ifa = ifaddr; ifa != nullptr; ifa = ifa->ifa_next)
    {
        if (ifa->ifa_addr == nullptr || ifa->ifa_addr->sa_family != AF_INET)
            continue;
        const auto *addr = reinterpret_cast<sockaddr_in *>(ifa->ifa_addr);
        char text[INET_ADDRSTRLEN] = {};
        if (inet_ntop(AF_INET, &addr->sin_addr, text, sizeof(text)) == nullptr)
            continue;
        if (strcmp(text, "127.0.0.1") == 0) continue;
        freeifaddrs(ifaddr);
        return text;
    }
    freeifaddrs(ifaddr);
    return fallback;
}

std::string cast_url()
{
    return "http://" + cast_ip() + ":8099/";
}

bool cast_start()
{
    if (cast_running()) return true;
    unlink(kCastPidFile);

    const char *bin = getenv("LDESK_CAST_BIN");
    if (bin == nullptr || bin[0] == '\0')
    {
        bin = "/usr/local/bin/ldesk-cast";
    }

    const pid_t pid = fork();
    if (pid < 0) return false;
    if (pid == 0)
    {
        setsid();
        const pid_t child = fork();
        if (child < 0) _exit(1);
        if (child > 0) _exit(0);
        execl(bin, "ldesk-cast", "--port", "8099", (char *)nullptr);
        _exit(127);
    }

    int status = 0;
    waitpid(pid, &status, 0);
    for (int i = 0; i < 40; i++)
    {
        if (cast_running()) return true;
        usleep(50000);
    }
    return false;
}

bool cast_stop()
{
    const pid_t pid = cast_pid();
    if (pid > 0)
    {
        kill(pid, SIGTERM);
        for (int i = 0; i < 40; i++)
        {
            if (kill(pid, 0) != 0 && errno == ESRCH) break;
            usleep(50000);
        }
    }
    unlink(kCastPidFile);
    return true;
}

void refresh_debug_async(void *)
{
    rebuild_all();
}

/**
 * @brief 启停投屏:等待子进程就绪的工作放后台线程,UI 线程只在完成后刷新
 */
void cast_toggle(lv_event_t *)
{
    if (g_cast_busy) return;
    const bool starting = !cast_running();
    g_cast_error.clear();
    g_cast_busy = true;
    lv_async_call(refresh_debug_async, nullptr);
    ldesk::async_run<bool>(
        [starting]() { return starting ? cast_start() : cast_stop(); },
        [starting](const bool ok)
        {
            g_cast_busy = false;
            if (!ok) g_cast_error = T("settings.debug.startFailed");
            if (g.current == Page::Debug) rebuild_all();
        });
}

lv_obj_t *status_dot(lv_obj_t *parent, bool on)
{
    lv_obj_t *dot = box(parent);
    lv_obj_set_size(dot, 9, 9);
    lv_obj_set_style_radius(dot, 999, 0);
    lv_obj_set_style_bg_color(dot, C(on ? col_success() : col_dim()), 0);
    lv_obj_set_style_bg_opa(dot, on ? LV_OPA_COVER : 110, 0);
    return dot;
}

} /* namespace */

void render_debug()
{
    const bool running = cast_running();

    lv_obj_t *c = card(g.page);
    flex_col(c, 10);

    lv_obj_t *head = box(c);
    lv_obj_set_width(head, lv_pct(100));
    flex_row(head, 10);
    lv_obj_t *title = section_label(head, T("settings.debug.title"));
    lv_obj_set_flex_grow(title, 1);
    pill(head, "MJPEG · HTTP", col_surface2(), col_dim());

    lv_obj_t *desc = label(c, T("settings.debug.desc"), font_small(), col_dim());
    lv_obj_set_width(desc, lv_pct(100));
    lv_label_set_long_mode(desc, LV_LABEL_LONG_WRAP);

    lv_obj_t *status = box(c);
    lv_obj_set_width(status, lv_pct(100));
    lv_obj_set_style_bg_color(status, C(col_surface2()), 0);
    lv_obj_set_style_bg_opa(status, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(status, 12, 0);
    lv_obj_set_style_pad_all(status, 12, 0);
    flex_row(status, 12);

    status_dot(status, running);

    lv_obj_t *copy = box(status);
    lv_obj_set_flex_grow(copy, 1);
    lv_obj_set_width(copy, 1);
    flex_col(copy, 2);
    label(copy, T(running ? "settings.debug.running" : "settings.debug.stopped"),
          font_body(), col_text());
    lv_obj_t *hint = label(copy, running ? cast_url().c_str()
                                         : T("settings.debug.offHint"),
                           font_mono_small(), col_dim());
    lv_obj_set_width(hint, lv_pct(100));
    lv_label_set_long_mode(hint, LV_LABEL_LONG_DOT);

    lv_obj_t *toggle = solid_button(
        status, T(running ? "settings.debug.stop" : "settings.debug.start"),
        running ? col_surface() : col_accent(),
        running ? col_text() : 0xffffff);
    lv_obj_add_event_cb(toggle, cast_toggle, LV_EVENT_CLICKED, nullptr);
    if (g_cast_busy)
    {
        lv_obj_add_state(toggle, LV_STATE_DISABLED);
    }

    if (!g_cast_error.empty())
    {
        lv_obj_t *error = label(c, g_cast_error.c_str(), font_tiny(), col_danger());
        lv_obj_set_width(error, lv_pct(100));
    }

    lv_obj_t *info = card(g.page);
    flex_col(info, 0);
    lv_obj_t *service = data_row(info, T("settings.debug.service"), "ldesk-cast");
    lv_obj_set_style_pad_top(service, 2, 0);
    data_row(info, T("settings.debug.protocol"), "MJPEG / HTTP");
    data_row(info, T("settings.debug.port"), "8099", true);
}

} /* namespace lds */
