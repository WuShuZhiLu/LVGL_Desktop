#include "settings_internal.h"

#include <ldesk/async_task.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <functional>
#include <sys/wait.h>
#include <unistd.h>

namespace lds
{

namespace
{
lv_obj_t *g_net_menu = nullptr;
bool g_net_busy = false;      /* 网络操作执行中,忽略新的操作 */
bool g_net_loading = false;   /* 网络状态查询中,避免重复发起 */
}

/* nm 操作与重新查询的结果,由工作线程产出 */
struct NetResult
{
    bool ok = true;
    const char *error_key = "";  /* 失败时的文案键,仅 UI 线程翻译 */
    NetworkState net;
};

std::string run_capture(const char *cmd)
{
    FILE *pipe = popen(cmd, "r");
    if (pipe == nullptr) return {};
    char buf[512];
    std::string out;
    while (fgets(buf, sizeof(buf), pipe) != nullptr)
    {
        out += buf;
    }
    pclose(pipe);
    return out;
}

int run_args(const std::vector<std::string> &args, const std::string *stdin_data)
{
    if (args.empty()) return 1;
    int pipefd[2] = {-1, -1};
    if (stdin_data != nullptr && pipe(pipefd) != 0) return 1;
    const pid_t pid = fork();
    if (pid < 0)
    {
        if (pipefd[0] >= 0) { close(pipefd[0]); close(pipefd[1]); }
        return 1;
    }
    if (pid == 0)
    {
        if (stdin_data != nullptr)
        {
            dup2(pipefd[0], STDIN_FILENO);
            close(pipefd[0]);
            close(pipefd[1]);
        }
        const int devnull = open("/dev/null", O_WRONLY);
        if (devnull >= 0)
        {
            dup2(devnull, STDOUT_FILENO);
            dup2(devnull, STDERR_FILENO);
            close(devnull);
        }
        std::vector<char *> argv;
        argv.reserve(args.size() + 1);
        for (const std::string &arg : args)
        {
            argv.push_back(const_cast<char *>(arg.c_str()));
        }
        argv.push_back(nullptr);
        execvp(argv[0], argv.data());
        _exit(127);
    }
    if (stdin_data != nullptr)
    {
        close(pipefd[0]);
        const std::string data = *stdin_data + "\n";
        size_t offset = 0;
        while (offset < data.size())
        {
            const ssize_t wrote = write(pipefd[1], data.data() + offset, data.size() - offset);
            if (wrote <= 0) break;
            offset += (size_t)wrote;
        }
        close(pipefd[1]);
    }
    int status = 0;
    waitpid(pid, &status, 0);
    return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}

std::vector<std::string> split_t(const std::string &line)
{
    std::vector<std::string> fields;
    std::string cur;
    for (size_t i = 0; i < line.size(); i++)
    {
        const char c = line[i];
        if (c == '\\' && i + 1 < line.size())
        {
            cur.push_back(line[++i]);
        }
        else if (c == ':')
        {
            fields.push_back(cur);
            cur.clear();
        }
        else if (c != '\r' && c != '\n')
        {
            cur.push_back(c);
        }
    }
    fields.push_back(cur);
    return fields;
}

std::string trim_text(std::string text)
{
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r' || text.back() == ' '))
    {
        text.pop_back();
    }
    size_t b = 0;
    while (b < text.size() && (text[b] == ' ' || text[b] == '\t')) b++;
    return text.substr(b);
}

bool nm_available()
{
    return !trim_text(run_capture("command -v nmcli 2>/dev/null")).empty();
}

void apply_show_line(const std::vector<std::string> &fields, NetworkState &net, bool wifi)
{
    if (fields.size() < 2) return;
    const std::string &key = fields[0];
    const std::string &value = fields[1];
    std::string clean = value;
    const size_t slash = clean.find('/');
    if (key.rfind("IP4.ADDRESS", 0) == 0)
    {
        if (slash != std::string::npos) clean.resize(slash);
        (wifi ? net.wifi_ip : net.wired_ip) = clean;
    }
    else if (key.rfind("IP4.GATEWAY", 0) == 0)
    {
        (wifi ? net.wifi_gateway : net.wired_gateway) = clean;
    }
    else if (key.rfind("IP4.DNS", 0) == 0)
    {
        if (wifi && net.wifi_dns.empty()) net.wifi_dns = clean;
        if (!wifi && net.wired_dns.empty()) net.wired_dns = clean;
    }
    else if (key == "GENERAL.HWADDR")
    {
        (wifi ? net.wifi_mac : net.wired_mac) = clean;
    }
}

bool is_secure(const std::string &security)
{
    return !security.empty() && security != "--";
}

/**
 * @brief 查询网络状态,只产出数据
 * @note   会同步执行多次 nmcli,须在工作线程调用
 */
NetworkState query_net()
{
    NetworkState net;
    net.nm = nm_available();
    if (!net.nm) return net;

    /* Older nmcli builds may not support "radio"; treat empty output as on. */
    const std::string radio = trim_text(run_capture("nmcli radio wifi 2>/dev/null"));
    net.wifi_enabled = radio != "disabled";

    const std::string status = run_capture(
        "nmcli -t -f DEVICE,TYPE,STATE,CONNECTION device status 2>/dev/null");
    size_t start = 0;
    while (start < status.size())
    {
        size_t end = status.find('\n', start);
        if (end == std::string::npos) end = status.size();
        const std::vector<std::string> f = split_t(status.substr(start, end - start));
        start = end + 1;
        if (f.size() < 4) continue;
        if (f[1] == "wifi" || f[0].rfind("wlan", 0) == 0)
        {
            net.wifi_dev = f[0];
            net.wifi_connected = f[2] == "connected";
            net.wifi_conn = f[3];
        }
        else if (f[1] == "ethernet" || f[0].rfind("eth", 0) == 0)
        {
            net.wired_dev = f[0];
            net.wired_connected = f[2] == "connected";
            net.wired_conn = f[3];
        }
    }

    if (!net.wifi_dev.empty())
    {
        const std::string list = run_capture(
            "nmcli -t -f ACTIVE,SSID,SIGNAL,SECURITY device wifi list 2>/dev/null");
        start = 0;
        while (start < list.size())
        {
            size_t end = list.find('\n', start);
            if (end == std::string::npos) end = list.size();
            const std::vector<std::string> f = split_t(list.substr(start, end - start));
            start = end + 1;
            if (f.size() < 4 || f[1].empty()) continue;
            WifiNetwork n;
            n.active = f[0] == "yes";
            n.ssid = f[1];
            n.signal = atoi(f[2].c_str());
            n.security = f[3] == "--" ? "" : f[3];
            bool duplicate = false;
            for (const WifiNetwork &old : net.networks)
            {
                if (old.ssid == n.ssid)
                {
                    duplicate = true;
                    break;
                }
            }
            if (duplicate) continue;
            if (n.active)
            {
                net.wifi_connected = true;
                net.wifi_ssid = n.ssid;
            }
            net.networks.push_back(n);
        }

        const std::string show = run_capture(
            F("nmcli -t -f IP4.ADDRESS,IP4.GATEWAY,IP4.DNS,GENERAL.HWADDR device show %s 2>/dev/null",
              net.wifi_dev.c_str()).c_str());
        size_t pos = 0;
        while (pos < show.size())
        {
            size_t end = show.find('\n', pos);
            if (end == std::string::npos) end = show.size();
            apply_show_line(split_t(show.substr(pos, end - pos)), net, true);
            pos = end + 1;
        }
        if (net.wifi_ssid.empty() && net.wifi_connected)
        {
            net.wifi_ssid = net.wifi_conn;
        }
    }

    if (!net.wired_dev.empty())
    {
        const std::string show = run_capture(
            F("nmcli -t -f IP4.ADDRESS,IP4.GATEWAY,IP4.DNS,GENERAL.HWADDR device show %s 2>/dev/null",
              net.wired_dev.c_str()).c_str());
        size_t pos = 0;
        while (pos < show.size())
        {
            size_t end = show.find('\n', pos);
            if (end == std::string::npos) end = show.size();
            apply_show_line(split_t(show.substr(pos, end - pos)), net, false);
            pos = end + 1;
        }
    }
    return net;
}

bool connect_wifi(const std::string &ssid, const std::string &password)
{
    std::vector<std::string> args = {"nmcli"};
    const bool secure = !password.empty();
    if (secure) args.push_back("--ask");
    args.insert(args.end(), {"device", "wifi", "connect", ssid});
    return run_args(args, secure ? &password : nullptr) == 0;
}

/**
 * @brief 应用后台结果:更新网络状态与错误提示,仍在网络页时刷新界面
 */
void net_state_apply(const NetResult &result)
{
    g_net_busy = false;
    g.net_stale = false;
    g.net = result.net;
    g.net_error = result.ok ? std::string() : T(result.error_key);
    if (g.current == Page::Network) rebuild_all();
}

/**
 * @brief 在工作线程执行 op(返回非 0 表示失败)并重新查询网络状态
 * @param error_key 失败文案键
 * @param apply     结果处理,在 UI 线程执行
 */
void net_run_async(std::function<int()> op, const char *error_key,
                   std::function<void(const NetResult &)> apply = net_state_apply)
{
    g_net_busy = true;
    ldesk::async_run<NetResult>(
        [op, error_key]()
        {
            NetResult result;
            result.ok = op() == 0;
            result.error_key = error_key;
            result.net = query_net();
            return result;
        },
        apply);
}

/** 查询网络状态;g.net_stale 为 true 时由页面渲染触发 */
void net_load_async()
{
    g_net_loading = true;
    ldesk::async_run<NetworkState>(
        []() { return query_net(); },
        [](const NetworkState &net)
        {
            g_net_loading = false;
            g.net_stale = false;
            g.net = net;
            if (g.current == Page::Network) rebuild_all();
        });
}

void net_async_reset()
{
    g_net_busy = false;
    g_net_loading = false;
}

void disconnect_wifi()
{
    if (g_net_busy || g.net.wifi_dev.empty()) return;
    const std::string dev = g.net.wifi_dev;
    net_run_async([dev]() { return run_args({"nmcli", "device", "disconnect", dev}, nullptr); },
                  "settings.network.disconnectFailed");
}

void forget_wifi()
{
    if (g_net_busy || g.net.wifi_conn.empty()) return;
    const std::string conn = g.net.wifi_conn;
    net_run_async([conn]() { return run_args({"nmcli", "connection", "delete", conn}, nullptr); },
                  "settings.network.disconnectFailed");
}

void scan_wifi()
{
    if (g_net_busy) return;
    net_run_async([]()
                  {
                      /* rescan 紧接上次扫描会返回非 0,结果不影响列表刷新 */
                      run_args({"nmcli", "device", "wifi", "rescan"}, nullptr);
                      usleep(350000);
                      return 0;
                  },
                  "settings.network.disconnectFailed");
}

void wired_toggle()
{
    if (g_net_busy || g.net.wired_dev.empty()) return;
    const std::string dev = g.net.wired_dev;
    const std::string action = g.net.wired_connected ? "disconnect" : "connect";
    net_run_async([dev, action]() { return run_args({"nmcli", "device", action, dev}, nullptr); },
                  "settings.network.disconnectFailed");
}

/* -------------------------------------------------------------- overlays */

void close_modal()
{
    if (g_net_menu != nullptr)
    {
        g_net_menu = nullptr;
    }
    if (g.modal != nullptr)
    {
        lv_obj_delete(g.modal);
        g.modal = nullptr;
    }
    g.modal_error = nullptr;
    g.modal_password = nullptr;
    g.modal_keyboard = nullptr;
}

void modal_cancel(lv_event_t *)
{
    close_modal();
}

void open_forget_confirm();

void modal_join(lv_event_t *)
{
    if (g.modal_password == nullptr) return;
    const std::string password = lv_textarea_get_text(g.modal_password);
    if (g.connect_secure && password.size() < 8)
    {
        if (g.modal_error != nullptr)
        {
            lv_label_set_text(g.modal_error, T("settings.network.connectFailed"));
            lv_obj_clear_flag(g.modal_error, LV_OBJ_FLAG_HIDDEN);
        }
        return;
    }
    if (g_net_busy) return;
    /* 连接成功才关闭弹窗;失败时弹窗仍在则原地提示 */
    const std::string ssid = g.connect_ssid;
    net_run_async([ssid, password]() { return connect_wifi(ssid, password) ? 0 : 1; },
                  "settings.network.connectFailed",
                  [](const NetResult &result)
                  {
                      const bool in_modal = !result.ok && g.modal_error != nullptr;
                      net_state_apply(result);
                      if (result.ok)
                      {
                          close_modal();
                      }
                      else if (in_modal && g.modal_error != nullptr)
                      {
                          lv_label_set_text(g.modal_error, T("settings.network.connectFailed"));
                          lv_obj_clear_flag(g.modal_error, LV_OBJ_FLAG_HIDDEN);
                      }
                      else if (!result.ok)
                      {
                          rebuild_all();
                      }
                  });
}

lv_obj_t *modal_overlay()
{
    lv_obj_t *overlay = box(lv_layer_top());
    lv_obj_set_size(overlay, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_color(overlay, lv_color_hex(0x05070a), 0);
    lv_obj_set_style_bg_opa(overlay, 160, 0);
    lv_obj_add_flag(overlay, LV_OBJ_FLAG_CLICKABLE);
    g.modal = overlay;
    return overlay;
}

void open_connect_modal(const std::string &ssid, bool secure)
{
    close_modal();
    g.connect_ssid = ssid;
    g.connect_secure = secure;

    lv_obj_t *overlay = modal_overlay();
    lv_obj_add_event_cb(overlay, modal_cancel, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *sheet = card(overlay);
    /* Leave room for a full-size password field and keyboard on the 3.5"
       panel; the old 480x400 sheet made the input row feel cramped. */
    const int sheet_w = std::min(g.display_w - 24, 740);
    const int sheet_h = std::min(g.display_h - 8, 470);
    lv_obj_set_size(sheet, sheet_w, sheet_h);
    lv_obj_center(sheet);
    lv_obj_add_flag(sheet, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_pad_all(sheet, 16, 0);
    flex_col(sheet, 8);
    lv_obj_add_event_cb(sheet, [](lv_event_t *e) { lv_event_stop_bubbling(e); },
                        LV_EVENT_CLICKED, nullptr);

    lv_obj_t *title = label(sheet,
        F("%s %s", T("settings.network.connect"), ssid.c_str()).c_str(),
        font_body(), col_text());
    lv_obj_set_width(title, lv_pct(100));
    lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
    label(sheet, T("settings.network.secured"), font_tiny(), col_dim());

    lv_obj_t *field = lv_textarea_create(sheet);
    lv_obj_set_width(field, lv_pct(100));
    lv_obj_set_height(field, g.compact ? 60 : 52);
    lv_textarea_set_one_line(field, true);
    lv_textarea_set_password_mode(field, true);
    lv_textarea_set_placeholder_text(field, T("settings.network.password"));
    lv_obj_set_style_bg_color(field, C(col_surface2()), 0);
    lv_obj_set_style_text_color(field, C(col_text()), 0);
    lv_obj_set_style_text_font(field, font_body(), 0);
    lv_obj_set_style_pad_left(field, 14, 0);
    lv_obj_set_style_border_width(field, 1, 0);
    lv_obj_set_style_border_color(field, C(col_border()), 0);
    lv_obj_set_style_radius(field, 8, 0);
    g.modal_password = field;

    lv_obj_t *error = label(sheet, T("settings.network.connectFailed"),
                            font_tiny(), col_danger());
    lv_obj_add_flag(error, LV_OBJ_FLAG_HIDDEN);
    g.modal_error = error;

    lv_obj_t *keyboard = lv_keyboard_create(sheet);
    lv_obj_set_width(keyboard, lv_pct(100));
    lv_obj_set_height(keyboard, g.compact ? 230 : 200);
    lv_keyboard_set_textarea(keyboard, field);
    lv_obj_set_style_bg_color(keyboard, C(col_surface2()), 0);
    lv_obj_set_style_text_font(keyboard, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(keyboard, C(col_text()), 0);
    lv_obj_set_style_radius(keyboard, 8, 0);
    g.modal_keyboard = keyboard;

    lv_obj_t *actions = box(sheet);
    lv_obj_set_width(actions, lv_pct(100));
    flex_row(actions, 8);
    lv_obj_t *spacer = box(actions);
    lv_obj_set_flex_grow(spacer, 1);
    lv_obj_t *cancel = solid_button(actions, T("settings.network.cancel"),
                                    col_surface2(), col_text());
    lv_obj_t *join = solid_button(actions, T("settings.network.join"),
                                  col_accent(), 0xffffff);
    lv_obj_set_height(cancel, g.compact ? 44 : 36);
    lv_obj_set_height(join, g.compact ? 44 : 36);
    lv_obj_add_event_cb(cancel, modal_cancel, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(join, modal_join, LV_EVENT_CLICKED, nullptr);
}

void open_forget_confirm()
{
    close_modal();
    lv_obj_t *overlay = modal_overlay();
    lv_obj_add_event_cb(overlay, modal_cancel, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *sheet = card(overlay);
    lv_obj_set_size(sheet, 320, 158);
    lv_obj_center(sheet);
    lv_obj_add_flag(sheet, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_pad_all(sheet, 16, 0);
    flex_col(sheet, 6);
    label(sheet, T("settings.network.forgetTitle"), font_body(), col_text());
    lv_obj_t *body = label(sheet, T("settings.network.forgetBody"), font_tiny(), col_dim());
    lv_obj_set_width(body, lv_pct(100));
    lv_label_set_long_mode(body, LV_LABEL_LONG_WRAP);
    lv_obj_t *spacer = box(sheet);
    lv_obj_set_flex_grow(spacer, 1);
    lv_obj_t *actions = box(sheet);
    lv_obj_set_width(actions, lv_pct(100));
    flex_row(actions, 8);
    lv_obj_t *left = box(actions);
    lv_obj_set_flex_grow(left, 1);
    lv_obj_t *cancel = solid_button(actions, T("settings.network.cancel"),
                                    col_surface2(), col_text());
    lv_obj_t *forget = solid_button(actions, T("settings.network.forget"),
                                    col_danger(), 0xffffff);
    lv_obj_set_height(cancel, 30);
    lv_obj_set_height(forget, 30);
    lv_obj_add_event_cb(cancel, modal_cancel, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(forget, [](lv_event_t *) {
        close_modal();
        forget_wifi();
    }, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(sheet, [](lv_event_t *e) { lv_event_stop_bubbling(e); },
                        LV_EVENT_CLICKED, nullptr);
}

void open_net_menu(lv_obj_t *anchor)
{
    close_modal();
    lv_obj_t *overlay = modal_overlay();
    lv_obj_set_style_bg_opa(overlay, LV_OPA_TRANSP, 0);
    lv_obj_add_event_cb(overlay, modal_cancel, LV_EVENT_CLICKED, nullptr);

    lv_area_t a = {};
    lv_obj_get_coords(anchor, &a);
    lv_obj_t *menu = card(overlay);
    lv_obj_set_size(menu, 156, 86);
    lv_obj_add_flag(menu, LV_OBJ_FLAG_CLICKABLE);
    int x = a.x2 - 156 + 1;
    int y = a.y2 + 6;
    if (x < 8) x = 8;
    if (y > 480 - 86 - 8) y = 480 - 86 - 8;
    lv_obj_set_pos(menu, x, y);
    lv_obj_set_style_pad_all(menu, 4, 0);
    flex_col(menu, 0);
    lv_obj_add_event_cb(menu, [](lv_event_t *e) { lv_event_stop_bubbling(e); },
                        LV_EVENT_CLICKED, nullptr);
    g_net_menu = menu;

    lv_obj_t *disconnect = lv_button_create(menu);
    lv_obj_remove_style_all(disconnect);
    lv_obj_add_flag(disconnect, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(disconnect, lv_pct(100), 31);
    lv_obj_set_style_radius(disconnect, 6, 0);
    lv_obj_set_style_pad_left(disconnect, 9, 0);
    lv_obj_set_style_bg_color(disconnect, C(col_surface2()), 0);
    lv_obj_set_style_bg_opa(disconnect, 0, 0);
    lv_obj_set_style_bg_opa(disconnect, 80, LV_STATE_PRESSED);
    lv_obj_t *dlabel = label(disconnect, T("settings.network.disconnect"),
                             font_tiny(), col_text());
    lv_obj_align(dlabel, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_add_event_cb(disconnect, [](lv_event_t *) {
        close_modal();
        disconnect_wifi();
    }, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *line = divider(menu);
    lv_obj_set_height(line, 1);

    lv_obj_t *forget = lv_button_create(menu);
    lv_obj_remove_style_all(forget);
    lv_obj_add_flag(forget, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(forget, lv_pct(100), 31);
    lv_obj_set_style_radius(forget, 6, 0);
    lv_obj_set_style_pad_left(forget, 9, 0);
    lv_obj_set_style_bg_opa(forget, 0, 0);
    lv_obj_set_style_bg_color(forget, C(col_danger()), 0);
    lv_obj_set_style_bg_opa(forget, 40, LV_STATE_PRESSED);
    lv_obj_t *flabel = label(forget, T("settings.network.forget"),
                             font_tiny(), col_danger());
    lv_obj_align(flabel, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_add_event_cb(forget, [](lv_event_t *) {
        open_forget_confirm();
    }, LV_EVENT_CLICKED, nullptr);
}

/* ------------------------------------------------------------ components */

void start_connect(const std::string &ssid, bool secure)
{
    if (secure)
    {
        open_connect_modal(ssid, true);
        return;
    }
    if (g_net_busy) return;
    net_run_async([ssid]() { return connect_wifi(ssid, "") ? 0 : 1; },
                  "settings.network.connectFailed");
}

void net_tab_clicked(lv_event_t *e)
{
    g.net_tab = (int)(intptr_t)lv_event_get_user_data(e);
    rebuild_all();
}

lv_obj_t *net_tab_button(lv_obj_t *parent, const char *text, int tab)
{
    const bool selected = g.net_tab == tab;
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_remove_style_all(btn);
    lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_height(btn, 28);
    lv_obj_set_width(btn, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_left(btn, 14, 0);
    lv_obj_set_style_pad_right(btn, 14, 0);
    lv_obj_set_style_radius(btn, 6, 0);
    lv_obj_set_style_bg_color(btn, C(col_surface()), 0);
    lv_obj_set_style_bg_opa(btn, selected ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_t *l = label(btn, text, font_small(), selected ? col_text() : col_dim());
    lv_obj_center(l);
    lv_obj_add_event_cb(btn, net_tab_clicked, LV_EVENT_CLICKED, (void *)(intptr_t)tab);
    return btn;
}

lv_obj_t *signal_bars(lv_obj_t *parent, int level, int height)
{
    lv_obj_t *wrap = box(parent);
    lv_obj_set_size(wrap, 18, height);
    flex_row(wrap, 2);
    lv_obj_set_flex_align(wrap, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END,
                          LV_FLEX_ALIGN_END);
    const int heights[4] = {4, 7, 10, 13};
    for (int i = 0; i < 4; i++)
    {
        lv_obj_t *b = box(wrap);
        lv_obj_set_size(b, 3, heights[i] * height / 13);
        lv_obj_set_style_radius(b, 1, 0);
        lv_obj_set_style_bg_color(b, C(i < level ? col_accent() : col_surface2()), 0);
        lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    }
    return wrap;
}

lv_obj_t *status_pill(lv_obj_t *parent, bool on)
{
    lv_obj_t *pill_obj = box(parent);
    lv_obj_set_height(pill_obj, 20);
    lv_obj_set_style_bg_color(pill_obj, C(on ? col_success() : col_surface2()), 0);
    lv_obj_set_style_bg_opa(pill_obj, on ? 30 : LV_OPA_COVER, 0);
    lv_obj_set_style_radius(pill_obj, 999, 0);
    lv_obj_set_style_pad_left(pill_obj, 7, 0);
    lv_obj_set_style_pad_right(pill_obj, 7, 0);
    flex_row(pill_obj, 4);
    lv_obj_t *dot = box(pill_obj);
    lv_obj_set_size(dot, 4, 4);
    lv_obj_set_style_radius(dot, 999, 0);
    lv_obj_set_style_bg_color(dot, C(on ? col_success() : col_dim()), 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
    lv_obj_t *text = label(pill_obj,
                           T(on ? "settings.network.connected" : "settings.network.disconnected"),
                           font_tiny(), on ? col_success() : col_dim());
    lv_obj_set_style_text_letter_space(text, 0, 0);
    return pill_obj;
}

lv_obj_t *net_kv(lv_obj_t *parent, const char *key, const std::string &value)
{
    lv_obj_t *row = box(parent);
    lv_obj_set_width(row, lv_pct(100));
    lv_obj_set_height(row, 16);
    flex_row(row, 6);
    lv_obj_t *k = label(row, key, font_tiny(), col_dim());
    lv_obj_set_flex_grow(k, 1);
    lv_obj_set_width(k, 1);
    lv_label_set_long_mode(k, LV_LABEL_LONG_DOT);
    lv_obj_t *v = label(row, value.c_str(), font_mono_small(), col_text());
    lv_obj_set_style_text_align(v, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_width(v, lv_pct(58));
    lv_label_set_long_mode(v, LV_LABEL_LONG_DOT);
    return row;
}

void net_grid(lv_obj_t *parent, const std::string &ip, const std::string &gateway,
              const std::string &dns, const std::string &mac)
{
    lv_obj_t *grid = box(parent);
    lv_obj_set_width(grid, lv_pct(100));
    lv_obj_set_style_pad_top(grid, 6, 0);
    lv_obj_set_style_border_width(grid, 1, 0);
    lv_obj_set_style_border_side(grid, LV_BORDER_SIDE_TOP, 0);
    lv_obj_set_style_border_color(grid, C(col_border()), 0);
    lv_obj_set_style_border_opa(grid, LV_OPA_60, 0);
    flex_row(grid, 18);
    lv_obj_t *left = box(grid);
    lv_obj_set_flex_grow(left, 1);
    lv_obj_set_width(left, 1);
    flex_col(left, 3);
    lv_obj_t *right = box(grid);
    lv_obj_set_flex_grow(right, 1);
    lv_obj_set_width(right, 1);
    flex_col(right, 3);
    net_kv(left, T("settings.network.ip"), ip.empty() ? "—" : ip);
    net_kv(left, T("settings.network.dns"), dns.empty() ? "—" : dns);
    net_kv(right, T("settings.network.gateway"), gateway.empty() ? "—" : gateway);
    net_kv(right, T("settings.network.mac"), mac.empty() ? "—" : mac);
    lv_obj_t *sep = box(grid);
    lv_obj_set_size(sep, 1, 38);
    lv_obj_add_flag(sep, LV_OBJ_FLAG_FLOATING);
    lv_obj_align(sep, LV_ALIGN_CENTER, 0, 1);
    lv_obj_set_style_bg_color(sep, C(col_border()), 0);
    lv_obj_set_style_bg_opa(sep, LV_OPA_60, 0);
}

lv_obj_t *net_icon(lv_obj_t *parent, bool wired)
{
    lv_obj_t *icon = box(parent);
    lv_obj_set_size(icon, 34, 34);
    lv_obj_set_style_bg_color(icon, C(col_accent()), 0);
    lv_obj_set_style_bg_opa(icon, 33, 0);
    lv_obj_set_style_radius(icon, 10, 0);
    lv_obj_t *img = icon_img(icon,
        wired ? accent_icon(&ic_plug_17_accent_dark, &ic_plug_17_accent_light)
              : accent_icon(&ic_wifi_17_accent_dark, &ic_wifi_17_accent_light));
    lv_obj_center(img);
    return icon;
}

lv_obj_t *scan_button(lv_obj_t *parent)
{
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_remove_style_all(btn);
    lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_height(btn, 22);
    flex_row(btn, 4);
    icon_img(btn, accent_icon(&ic_refresh_12_accent_dark, &ic_refresh_12_accent_light));
    label(btn, T("settings.network.scan"), font_tiny(), col_accent());
    lv_obj_add_event_cb(btn, [](lv_event_t *) { scan_wifi(); }, LV_EVENT_CLICKED, nullptr);
    return btn;
}

void network_connect_clicked(lv_event_t *e)
{
    const int index = (int)(intptr_t)lv_event_get_user_data(e);
    if (index < 0 || index >= (int)g.net.networks.size()) return;
    const WifiNetwork net = g.net.networks[index];
    start_connect(net.ssid, is_secure(net.security));
}

void set_wifi_enabled(bool on)
{
    if (g_net_busy) return;
    net_run_async([on]() {
        return run_args({"nmcli", "radio", "wifi", on ? "on" : "off"},
                        nullptr) == 0 ? 0 : 1;
    }, "settings.network.wifiToggleFailed");
}

void wifi_switch_card(lv_obj_t *parent)
{
    lv_obj_t *card_obj = card(parent);
    lv_obj_set_width(card_obj, lv_pct(100));
    lv_obj_set_height(card_obj, g.compact ? 54 : 46);
    lv_obj_set_style_pad_left(card_obj, 15, 0);
    lv_obj_set_style_pad_right(card_obj, 12, 0);
    lv_obj_set_style_pad_top(card_obj, 8, 0);
    lv_obj_set_style_pad_bottom(card_obj, 8, 0);
    flex_row(card_obj, 10);

    lv_obj_t *title = label(card_obj, T("settings.network.wifiRadio"),
                            font_small(), col_text());
    lv_obj_set_flex_grow(title, 1);
    lv_obj_set_width(title, 1);
    lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_LEFT, 0);

    const bool on = g.net.wifi_enabled;
    label(card_obj, T(on ? "settings.network.wifiOn" : "settings.network.wifiOff"),
          font_tiny(), on ? col_success() : col_dim());

    lv_obj_t *sw = lv_button_create(card_obj);
    lv_obj_remove_style_all(sw);
    lv_obj_add_flag(sw, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(sw, 48, 26);
    lv_obj_set_style_radius(sw, 999, 0);
    lv_obj_set_style_bg_color(sw, C(on ? col_accent() : col_surface2()), 0);
    lv_obj_set_style_bg_opa(sw, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(sw, 1, 0);
    lv_obj_set_style_border_color(sw, C(col_border()), 0);
    lv_obj_t *knob = lv_obj_create(sw);
    lv_obj_remove_style_all(knob);
    lv_obj_clear_flag(knob, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(knob, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(knob, 20, 20);
    lv_obj_set_pos(knob, on ? 24 : 3, 3);
    lv_obj_set_style_radius(knob, 999, 0);
    lv_obj_set_style_bg_color(knob, lv_color_hex(0xffffff), 0);
    lv_obj_set_style_bg_opa(knob, LV_OPA_COVER, 0);
    lv_obj_set_style_shadow_width(knob, 3, 0);
    lv_obj_set_style_shadow_opa(knob, 50, 0);
    lv_obj_add_event_cb(sw, [](lv_event_t *) {
        set_wifi_enabled(!g.net.wifi_enabled);
    }, LV_EVENT_CLICKED, nullptr);
}

/* ------------------------------------------------------------------ page */

void render_network()
{
    /* 先进入页面,网络信息在后台加载完成后刷新 */
    if (g.net_stale && !g_net_loading)
    {
        net_load_async();
    }
    if (g.net_stale)
    {
        label(card(g.page), T("settings.common.loading"), font_body(), col_dim());
        return;
    }
    if (!g.net.nm)
    {
        lv_obj_t *c = card(g.page);
        label(c, T("settings.network.unavailable"), font_body(), col_text());
        label(c, T("settings.network.nmcliMissing"), font_small(), col_dim());
        return;
    }
    if (!g.net_error.empty())
    {
        label(g.page, g.net_error.c_str(), font_body(), col_danger());
    }

    lv_obj_t *tabs = box(g.page);
    lv_obj_set_style_bg_color(tabs, C(col_surface2()), 0);
    lv_obj_set_style_bg_opa(tabs, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(tabs, 8, 0);
    lv_obj_set_style_pad_all(tabs, 2, 0);
    flex_row(tabs, 2);
    net_tab_button(tabs, T("settings.network.wifi"), 0);
    net_tab_button(tabs, T("settings.network.wired"), 1);

    if (g.net_tab == 0)
    {
        wifi_switch_card(g.page);
        if (!g.net.wifi_enabled)
        {
            lv_obj_t *off = card(g.page);
            label(off, T("settings.network.wifiOff"), font_body(), col_text());
            lv_obj_t *hint = label(off, T("settings.network.wifiOffHint"),
                                   font_small(), col_dim());
            lv_obj_set_width(hint, lv_pct(100));
            lv_label_set_long_mode(hint, LV_LABEL_LONG_WRAP);
            return;
        }
        lv_obj_t *current = card(g.page);
        lv_obj_set_style_pad_left(current, 15, 0);
        lv_obj_set_style_pad_right(current, 15, 0);
        lv_obj_set_style_pad_top(current, 12, 0);
        lv_obj_set_style_pad_bottom(current, 12, 0);
        flex_col(current, 0);

        lv_obj_t *top = box(current);
        lv_obj_set_width(top, lv_pct(100));
        lv_obj_set_style_pad_bottom(top, 4, 0);
        flex_row(top, 10);
        net_icon(top, false);

        lv_obj_t *heading = box(top);
        lv_obj_set_flex_grow(heading, 1);
        lv_obj_set_width(heading, 1);
        flex_col(heading, 2);
        const bool connected = g.net.wifi_connected;
        const std::string title = connected && !g.net.wifi_ssid.empty()
                                      ? g.net.wifi_ssid
                                      : T("settings.network.disconnected");
        lv_obj_t *title_label = label(heading, title.c_str(), font_body(), col_text());
        lv_obj_set_width(title_label, lv_pct(100));
        lv_label_set_long_mode(title_label, LV_LABEL_LONG_DOT);
        std::string sub;
        if (connected)
        {
            std::string security;
            for (const WifiNetwork &n : g.net.networks)
            {
                if (n.ssid == g.net.wifi_ssid)
                {
                    security = n.security;
                    break;
                }
            }
            sub = g.net.wifi_dev;
            if (!security.empty()) sub += " · " + security;
            else sub += " · " + std::string(T("settings.network.open"));
        }
        else
        {
            sub = g.net.wifi_dev.empty() ? T("settings.network.noWifi")
                                         : T("settings.network.disconnected");
        }
        lv_obj_t *sub_label = label(heading, sub.c_str(), font_tiny(), col_dim());
        lv_obj_set_width(sub_label, lv_pct(100));
        lv_label_set_long_mode(sub_label, LV_LABEL_LONG_DOT);

        lv_obj_t *right = box(top);
        flex_row(right, 6);
        status_pill(right, connected);
        if (connected)
        {
            int level = 0;
            for (const WifiNetwork &n : g.net.networks)
            {
                if (n.ssid == g.net.wifi_ssid) level = n.signal;
            }
            signal_bars(right, level >= 75 ? 4 : level >= 50 ? 3 : level >= 25 ? 2 : 1, 13);
            lv_obj_t *more = lv_button_create(right);
            lv_obj_remove_style_all(more);
            lv_obj_add_flag(more, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_set_size(more, 28, 28);
            lv_obj_t *icon = icon_img(more, dim_icon(&ic_more_16_dim_dark,
                                                     &ic_more_16_dim_light));
            lv_obj_center(icon);
            lv_obj_add_event_cb(more, [](lv_event_t *e) {
                open_net_menu((lv_obj_t *)lv_event_get_user_data(e));
            }, LV_EVENT_CLICKED, more);
        }

        net_grid(current, connected ? g.net.wifi_ip : std::string(),
                 connected ? g.net.wifi_gateway : std::string(),
                 connected ? g.net.wifi_dns : std::string(),
                 connected ? g.net.wifi_mac : std::string());

        lv_obj_t *head = box(g.page);
        lv_obj_set_width(head, lv_pct(100));
        lv_obj_set_height(head, 22);
        lv_obj_set_style_pad_top(head, 2, 0);
        flex_row(head, 8);
        lv_obj_t *available = section_label(head, T("settings.network.available"));
        lv_obj_set_flex_grow(available, 1);
        scan_button(head);

        lv_obj_t *list = box(g.page);
        lv_obj_set_width(list, lv_pct(100));
        flex_col(list, 0);
        bool any = false;
        for (size_t i = 0; i < g.net.networks.size(); i++)
        {
            const WifiNetwork &net = g.net.networks[i];
            if (net.active) continue;
            any = true;
            lv_obj_t *row = box(list);
            lv_obj_set_width(row, lv_pct(100));
            lv_obj_set_height(row, 44);
            lv_obj_set_style_border_width(row, 1, 0);
            lv_obj_set_style_border_side(row, LV_BORDER_SIDE_BOTTOM, 0);
            lv_obj_set_style_border_color(row, C(col_border()), 0);
            lv_obj_set_style_border_opa(row, LV_OPA_60, 0);
            flex_row(row, 10);
            lv_obj_t *sig = box(row);
            lv_obj_set_size(sig, 20, 13);
            signal_bars(sig, net.signal >= 75 ? 4 : net.signal >= 50 ? 3
                             : net.signal >= 25 ? 2 : 1, 12);
            lv_obj_t *info = box(row);
            lv_obj_set_flex_grow(info, 1);
            lv_obj_set_width(info, 1);
            flex_col(info, 1);
            lv_obj_t *ssid_row = box(info);
            flex_row(ssid_row, 4);
            lv_obj_t *ssid = label(ssid_row, net.ssid.c_str(), font_small(), col_text());
            lv_obj_set_width(ssid, LV_SIZE_CONTENT);
            if (is_secure(net.security))
            {
                icon_img(ssid_row, dim_icon(&ic_lock_10_dim_dark, &ic_lock_10_dim_light));
            }
            label(info, net.security.empty() ? T("settings.network.open")
                                             : net.security.c_str(),
                  font_mono_small(), col_dim());
            lv_obj_t *connect = text_button(row, T("settings.network.connect"), col_accent());
            lv_obj_add_event_cb(connect, network_connect_clicked, LV_EVENT_CLICKED,
                                (void *)(intptr_t)i);
        }
        if (!any)
        {
            label(list, T("settings.network.noNetworks"), font_tiny(), col_dim());
        }
        lv_obj_t *note = label(g.page, T("settings.network.note"), font_tiny(), col_dim());
        lv_obj_set_width(note, lv_pct(100));
        lv_label_set_long_mode(note, LV_LABEL_LONG_WRAP);
    }
    else
    {
        lv_obj_t *current = card(g.page);
        lv_obj_set_style_pad_left(current, 15, 0);
        lv_obj_set_style_pad_right(current, 15, 0);
        lv_obj_set_style_pad_top(current, 12, 0);
        lv_obj_set_style_pad_bottom(current, 12, 0);
        flex_col(current, 0);

        lv_obj_t *top = box(current);
        lv_obj_set_width(top, lv_pct(100));
        lv_obj_set_style_pad_bottom(top, 4, 0);
        flex_row(top, 10);
        net_icon(top, true);
        lv_obj_t *heading = box(top);
        lv_obj_set_flex_grow(heading, 1);
        lv_obj_set_width(heading, 1);
        flex_col(heading, 2);
        label(heading, T("settings.network.wiredTitle"), font_body(), col_text());
        const std::string wired_sub = g.net.wired_dev.empty()
            ? T("settings.network.noCable")
            : g.net.wired_dev + (g.net.wired_connected ? std::string() : " · " + std::string(T("settings.network.disconnected")));
        label(heading, wired_sub.c_str(), font_tiny(), col_dim());
        lv_obj_t *right = box(top);
        status_pill(right, g.net.wired_connected);

        net_grid(current,
                 g.net.wired_connected ? g.net.wired_ip : std::string(),
                 g.net.wired_connected ? g.net.wired_gateway : std::string(),
                 g.net.wired_connected ? g.net.wired_dns : std::string(),
                 g.net.wired_connected ? g.net.wired_mac : std::string());

        lv_obj_t *actions = box(current);
        lv_obj_set_width(actions, lv_pct(100));
        lv_obj_set_style_pad_top(actions, 10, 0);
        lv_obj_set_style_border_width(actions, 1, 0);
        lv_obj_set_style_border_side(actions, LV_BORDER_SIDE_TOP, 0);
        lv_obj_set_style_border_color(actions, C(col_border()), 0);
        lv_obj_set_style_border_opa(actions, LV_OPA_60, 0);
        flex_row(actions, 8);
        lv_obj_t *action = solid_button(actions,
            T(g.net.wired_connected ? "settings.network.disconnect" : "settings.network.connect"),
            g.net.wired_connected ? col_surface2() : col_accent(),
            g.net.wired_connected ? col_text() : 0xffffff);
        lv_obj_set_height(action, 28);
        lv_obj_set_style_text_font(lv_obj_get_child(action, 0), font_tiny(), 0);
        lv_obj_add_event_cb(action, [](lv_event_t *) { wired_toggle(); },
                            LV_EVENT_CLICKED, nullptr);
    }
}

} /* namespace lds */
