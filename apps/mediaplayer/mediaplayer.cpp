/**
 * @file    mediaplayer.cpp
 * @brief   音乐/视频播放器:媒体库 + 播放页 + 外部解码后端
 * @note    解码通过系统 gst-launch-1.0 或 ffmpeg/ffplay 完成;没有可用后端时
 *          仍可浏览媒体并给出明确提示。
 */
#include <ldesk/app.h>
#include <ldesk/app_ui.h>
#include <ldesk/async_task.h>
#include <ldesk/file_picker.h>
#include <ldesk/layout.h>
#include <ldesk/settings.h>
#include <ldesk/swipe_gesture.h>
#include <ldesk/theme.h>

#include <lvgl.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <memory>
#include <mutex>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <string>
#include <strings.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <vector>

extern char **environ;

namespace
{

constexpr int kVideoW = 480;
constexpr int kVideoH = 270;
constexpr size_t kVideoBytes = (size_t)kVideoW * kVideoH * 3;
constexpr int kMaxFiles = 240;

const char *T(const char *key);
void rebuild();

enum class MediaKind
{
    Audio,
    Video
};

struct MediaFile
{
    std::string name;
    std::string path;
    MediaKind kind = MediaKind::Audio;
};

struct Metrics
{
    bool compact = false;
    bool portrait = false;
    bool has_mouse = false;
    int w = 800;
    int h = 480;
    int header_h = 84;
    int pad = 14;
    int gap = 10;
    int button = 48;
    int row_h = 60;
    int radius = 12;
};

struct State
{
    Metrics m;
    std::vector<MediaFile> files;
    std::vector<int> queue;
    int tab = 0;
    int queue_index = -1;
    bool player_view = false;
    std::string current_path;
    std::string picker_dir;
    lv_obj_t *root = nullptr;
    lv_obj_t *list_scroll = nullptr;
    lv_obj_t *video_area = nullptr;
    lv_obj_t *video_img = nullptr;
    lv_obj_t *video_hint = nullptr;
    lv_obj_t *cover = nullptr;
    lv_obj_t *title = nullptr;
    lv_obj_t *subtitle = nullptr;
    lv_obj_t *play_btn = nullptr;
    lv_obj_t *play_label = nullptr;
    lv_obj_t *progress = nullptr;
    lv_obj_t *elapsed = nullptr;
    lv_obj_t *duration = nullptr;
    lv_timer_t *timer = nullptr;
    int timer_tick = 0;
    uint32_t frame_seq = 0;
    lv_image_dsc_t video_dsc = {};
    std::vector<uint8_t> video_bgra;
    bool video_dsc_ready = false;
};

State g;
ldesk::SwipeGesture g_swipe;

bool command_exists(const char *name)
{
    static const char *paths[] = {"/usr/local/bin/", "/usr/bin/", "/bin/"};
    for (const char *dir : paths)
    {
        std::string path = std::string(dir) + name;
        if (access(path.c_str(), X_OK) == 0) return true;
    }
    const char *env_path = getenv("PATH");
    if (env_path != nullptr)
    {
        std::string path(env_path);
        size_t start = 0;
        while (start <= path.size())
        {
            const size_t end = path.find(':', start);
            const std::string dir = path.substr(
                start, end == std::string::npos ? std::string::npos : end - start);
            if (!dir.empty())
            {
                const std::string candidate = dir + "/" + name;
                if (access(candidate.c_str(), X_OK) == 0) return true;
            }
            if (end == std::string::npos) break;
            start = end + 1;
        }
    }
    return false;
}

struct BackendCaps
{
    bool gst = false;
    bool ffmpeg = false;
    bool ffplay = false;
    bool ffprobe = false;
};

BackendCaps caps()
{
    static BackendCaps value = {
        command_exists("gst-launch-1.0"),
        command_exists("ffmpeg"),
        command_exists("ffplay"),
        command_exists("ffprobe"),
    };
    return value;
}

std::string quote(const std::string &value)
{
    std::string out = "'";
    for (char c : value)
    {
        if (c == '\'') out += "'\\''";
        else out += c;
    }
    out += "'";
    return out;
}

std::string run_capture(const std::string &command)
{
    FILE *pipe = popen(command.c_str(), "r");
    if (pipe == nullptr) return {};
    std::string out;
    char buffer[256];
    while (fgets(buffer, sizeof(buffer), pipe) != nullptr)
    {
        out += buffer;
        if (out.size() > 4096) break;
    }
    pclose(pipe);
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r' ||
                            out.back() == ' '))
    {
        out.pop_back();
    }
    return out;
}

int probe_duration(const std::string &path)
{
    const BackendCaps c = caps();
    if (!c.ffprobe) return 0;
    const std::string value = run_capture(
        "ffprobe -v error -show_entries format=duration "
        "-of default=noprint_wrappers=1:nokey=1 " + quote(path) +
        " 2>/dev/null");
    const double seconds = atof(value.c_str());
    if (seconds <= 0.0 || seconds > 60.0 * 60.0 * 24.0) return 0;
    return (int)(seconds + 0.5);
}

int wait_status(pid_t pid, int timeout_ms)
{
    if (pid <= 0) return -1;
    for (int elapsed = 0; elapsed <= timeout_ms; elapsed += 5)
    {
        int status = 0;
        const pid_t rc = waitpid(pid, &status, WNOHANG);
        if (rc == pid) return status;
        if (rc < 0 && errno != EINTR) return -1;
        usleep(5000);
    }
    return -2;
}

/**
 * @brief 外部解码进程。音频走 playbin/ffplay;视频优先 ffmpeg 原始帧,
 *        没有 ffmpeg 时退回 gst fdsink。
 */
class Player
{
public:
    ~Player() { stop(); }

    bool start(const std::string &path, MediaKind kind, int position_sec)
    {
        stop();
        m_path = path;
        m_kind = kind;
        m_position_base = std::max(0, position_sec);
        m_started = std::chrono::steady_clock::now();
        m_paused = false;
        m_done = false;
        m_seq = 0;
        m_take_seq = 0;
        m_error.clear();
        m_duration = probe_duration(path);

        const BackendCaps c = caps();
        m_can_seek = c.ffplay || c.ffmpeg;

        if (kind == MediaKind::Video && c.ffmpeg)
        {
            std::string cmd = "exec ffmpeg -v error -nostdin -re ";
            if (m_position_base > 0)
            {
                cmd += "-ss " + std::to_string(m_position_base) + " ";
            }
            cmd += "-i " + quote(path) +
                   " -an -vf \"scale=" + std::to_string(kVideoW) + ":" +
                   std::to_string(kVideoH) +
                   ":force_original_aspect_ratio=decrease,pad=" +
                   std::to_string(kVideoW) + ":" + std::to_string(kVideoH) +
                   ":(ow-iw)/2:(oh-ih)/2\" -pix_fmt rgb24 -f rawvideo pipe:1";
            m_video_pid = spawn(cmd, true);
            if (m_video_pid > 0)
            {
                if (c.ffplay)
                {
                    std::string audio = "exec ffplay -nodisp -autoexit -loglevel quiet ";
                    if (m_position_base > 0)
                    {
                        audio += "-ss " + std::to_string(m_position_base) + " ";
                    }
                    audio += quote(path);
                    m_audio_pid = spawn(audio, false);
                }
                start_reader();
                return true;
            }
        }
        else if (kind == MediaKind::Video && c.gst)
        {
            std::string cmd =
                "exec gst-launch-1.0 -q filesrc location=" + quote(path) +
                " ! decodebin name=d d. ! queue ! videoconvert ! videoscale "
                "add-borders=true ! videorate ! video/x-raw,format=RGB,width=" +
                std::to_string(kVideoW) + ",height=" + std::to_string(kVideoH) +
                ",framerate=30/1 ! fdsink fd=1 sync=false d. ! queue ! "
                "audioconvert ! audioresample ! autoaudiosink";
            m_video_pid = spawn(cmd, true);
            if (m_video_pid > 0)
            {
                start_reader();
                return true;
            }
        }

        if (kind == MediaKind::Audio && c.gst)
        {
            const std::string uri = "file://" + path;
            std::string cmd = "exec gst-launch-1.0 -q playbin uri=" + quote(uri);
            m_audio_pid = spawn(cmd, false);
            if (m_audio_pid > 0) return true;
        }
        if (c.ffplay)
        {
            std::string cmd = "exec ffplay -nodisp -autoexit -loglevel quiet ";
            if (m_position_base > 0)
            {
                cmd += "-ss " + std::to_string(m_position_base) + " ";
            }
            cmd += quote(path);
            m_audio_pid = spawn(cmd, false);
            if (m_audio_pid > 0) return true;
        }

        m_error = T(c.gst || c.ffplay ? "media.backendFailed" : "media.noBackend");
        return false;
    }

    void stop()
    {
        m_stop_reader = true;
        if (m_pipe >= 0)
        {
            close(m_pipe);
            m_pipe = -1;
        }
        if (m_reader.joinable()) m_reader.join();
        stop_process(m_video_pid);
        stop_process(m_audio_pid);
        m_paused = false;
        m_done = true;
        m_frame.clear();
    }

    void toggle_pause()
    {
        if (!running()) return;
        if (m_paused)
        {
            if (m_video_pid > 0) kill(m_video_pid, SIGCONT);
            if (m_audio_pid > 0) kill(m_audio_pid, SIGCONT);
            m_started = std::chrono::steady_clock::now();
            m_paused = false;
        }
        else
        {
            m_position_base = position();
            if (m_video_pid > 0) kill(m_video_pid, SIGSTOP);
            if (m_audio_pid > 0) kill(m_audio_pid, SIGSTOP);
            m_paused = true;
        }
    }

    void seek(int seconds)
    {
        if (!m_can_seek || m_path.empty()) return;
        const bool was_paused = m_paused;
        start(m_path, m_kind, seconds);
        if (was_paused) toggle_pause();
    }

    bool running() const
    {
        return !m_done && (m_video_pid > 0 || m_audio_pid > 0);
    }

    bool paused() const { return m_paused; }
    bool can_seek() const { return m_can_seek; }
    int duration() const { return m_duration; }
    const std::string &error() const { return m_error; }
    MediaKind kind() const { return m_kind; }

    int position() const
    {
        if (!running() && m_done) return m_position_base;
        if (m_paused) return m_position_base;
        const auto now = std::chrono::steady_clock::now();
        const int elapsed = (int)std::chrono::duration_cast<std::chrono::seconds>(
                                now - m_started).count();
        return m_position_base + std::max(0, elapsed);
    }

    bool take_frame(std::vector<uint8_t> &out, uint32_t &seq)
    {
        const std::lock_guard<std::mutex> lock(m_mutex);
        if (m_take_seq == m_seq) return false;
        m_take_seq = m_seq;
        seq = m_seq;
        out = m_frame;
        return !out.empty();
    }

    void poll_finished()
    {
        if (m_done) return;
        if (m_video_pid > 0)
        {
            int status = 0;
            if (waitpid(m_video_pid, &status, WNOHANG) == m_video_pid)
            {
                m_video_pid = -1;
            }
        }
        if (m_audio_pid > 0)
        {
            int status = 0;
            if (waitpid(m_audio_pid, &status, WNOHANG) == m_audio_pid)
            {
                m_audio_pid = -1;
            }
        }
        if (m_video_pid <= 0 && m_audio_pid <= 0) m_done = true;
    }

private:
    static void stop_process(pid_t &pid)
    {
        if (pid <= 0) return;
        kill(pid, SIGTERM);
        if (wait_status(pid, 300) == -2) kill(pid, SIGKILL);
        int status = 0;
        waitpid(pid, &status, 0);
        pid = -1;
    }

    pid_t spawn(const std::string &command, bool capture)
    {
        int pipefd[2] = {-1, -1};
        if (capture && pipe(pipefd) != 0) return -1;
        posix_spawn_file_actions_t actions;
        posix_spawn_file_actions_init(&actions);
        if (capture)
        {
            posix_spawn_file_actions_adddup2(&actions, pipefd[1], STDOUT_FILENO);
            posix_spawn_file_actions_addclose(&actions, pipefd[0]);
            posix_spawn_file_actions_addclose(&actions, pipefd[1]);
        }
        char *argv[] = {
            const_cast<char *>("/bin/sh"),
            const_cast<char *>("-c"),
            const_cast<char *>(command.c_str()),
            nullptr,
        };
        pid_t pid = -1;
        const int rc = posix_spawn(&pid, "/bin/sh", &actions, nullptr, argv, environ);
        posix_spawn_file_actions_destroy(&actions);
        if (capture)
        {
            close(pipefd[1]);
            m_pipe = pipefd[0];
            const int flags = fcntl(m_pipe, F_GETFL, 0);
            fcntl(m_pipe, F_SETFL, flags | O_NONBLOCK);
        }
        if (rc != 0)
        {
            if (m_pipe >= 0)
            {
                close(m_pipe);
                m_pipe = -1;
            }
            return -1;
        }
        return pid;
    }

    void start_reader()
    {
        m_stop_reader = false;
        m_reader = std::thread([this]() {
            std::vector<uint8_t> frame(kVideoBytes);
            size_t filled = 0;
            while (!m_stop_reader)
            {
                if (m_pipe < 0) break;
                struct pollfd pfd = {};
                pfd.fd = m_pipe;
                pfd.events = POLLIN;
                const int ready = poll(&pfd, 1, 50);
                if (ready < 0 && errno != EINTR) break;
                if (ready <= 0) continue;
                const ssize_t got = read(m_pipe, frame.data() + filled,
                                         kVideoBytes - filled);
                if (got < 0 && (errno == EAGAIN || errno == EINTR)) continue;
                if (got <= 0) break;
                filled += (size_t)got;
                if (filled == kVideoBytes)
                {
                    {
                        const std::lock_guard<std::mutex> lock(m_mutex);
                        m_frame.swap(frame);
                        m_seq++;
                    }
                    frame.resize(kVideoBytes);
                    filled = 0;
                }
            }
        });
    }

    using clock = std::chrono::steady_clock;
    std::string m_path;
    MediaKind m_kind = MediaKind::Audio;
    pid_t m_video_pid = -1;
    pid_t m_audio_pid = -1;
    int m_pipe = -1;
    int m_duration = 0;
    int m_position_base = 0;
    bool m_paused = false;
    bool m_done = true;
    bool m_can_seek = false;
    std::string m_error;
    clock::time_point m_started = clock::now();
    std::thread m_reader;
    std::atomic<bool> m_stop_reader{false};
    std::mutex m_mutex;
    std::vector<uint8_t> m_frame;
    uint32_t m_seq = 0;
    uint32_t m_take_seq = 0;
};

Player g_player;

const ldesk_theme_t *th() { return ldesk_app_theme(); }
uint32_t c_bg() { return th()->bg; }
uint32_t c_surface() { return th()->surface; }
uint32_t c_surface2() { return th()->surface2; }
uint32_t c_text() { return th()->text; }
uint32_t c_dim() { return th()->text_dim; }
uint32_t c_accent() { return th()->accent; }
uint32_t c_border() { return th()->border; }
const char *T(const char *key) { return ldesk_app_tr(key); }

const lv_font_t *font_at(int px)
{
    const lv_font_t *font = ldesk_app_font_cjk(px);
    return font != nullptr ? font : ldesk_app_font();
}

bool env_flag(const char *name)
{
    const char *value = getenv(name);
    return value != nullptr && strcmp(value, "1") == 0;
}

bool is_video_ext(const std::string &name)
{
    static const char *exts[] = {".mp4", ".mkv", ".avi", ".mov", ".webm",
                                 ".ts", ".m4v", ".flv"};
    for (const char *ext : exts)
    {
        const size_t n = strlen(ext);
        if (name.size() > n &&
            strcasecmp(name.c_str() + name.size() - n, ext) == 0)
        {
            return true;
        }
    }
    return false;
}

bool is_audio_ext(const std::string &name)
{
    static const char *exts[] = {".mp3", ".flac", ".wav", ".ogg", ".m4a",
                                 ".aac", ".opus", ".wma"};
    for (const char *ext : exts)
    {
        const size_t n = strlen(ext);
        if (name.size() > n &&
            strcasecmp(name.c_str() + name.size() - n, ext) == 0)
        {
            return true;
        }
    }
    return false;
}

std::string join_path(const std::string &dir, const std::string &name)
{
    if (dir.empty() || dir == "/") return "/" + name;
    return dir + "/" + name;
}

std::string parent_path(const std::string &path)
{
    const size_t slash = path.find_last_of('/');
    if (slash == std::string::npos || slash == 0) return "/";
    return path.substr(0, slash);
}

std::string base_name(const std::string &path)
{
    const size_t slash = path.find_last_of('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

std::string home_dir()
{
    const char *home = getenv("HOME");
    return (home != nullptr && home[0] != '\0') ? home : "/home";
}

std::string format_time(int seconds)
{
    if (seconds < 0) seconds = 0;
    char text[32];
    if (seconds >= 3600)
    {
        snprintf(text, sizeof(text), "%d:%02d:%02d", seconds / 3600,
                 (seconds / 60) % 60, seconds % 60);
    }
    else
    {
        snprintf(text, sizeof(text), "%d:%02d", seconds / 60, seconds % 60);
    }
    return text;
}

lv_obj_t *box(lv_obj_t *parent)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(obj, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    return obj;
}

void flex_row(lv_obj_t *obj, int gap)
{
    lv_obj_set_flex_flow(obj, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(obj, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(obj, gap, 0);
}

void flex_col(lv_obj_t *obj, int gap)
{
    lv_obj_set_flex_flow(obj, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(obj, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(obj, gap, 0);
}

lv_obj_t *label(lv_obj_t *parent, const char *text, const lv_font_t *font,
                uint32_t color)
{
    lv_obj_t *obj = lv_label_create(parent);
    lv_label_set_text(obj, text != nullptr ? text : "");
    lv_obj_set_style_text_font(obj, font, 0);
    lv_obj_set_style_text_color(obj, lv_color_hex(color), 0);
    return obj;
}

lv_obj_t *circle_button(lv_obj_t *parent, int size)
{
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_remove_style_all(btn);
    lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(btn, size, size);
    lv_obj_set_style_radius(btn, 999, 0);
    lv_obj_set_style_bg_color(btn, lv_color_hex(c_surface2()), 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(btn, 1, 0);
    lv_obj_set_style_border_color(btn, lv_color_hex(c_border()), 0);
    return btn;
}

void symbol_button(lv_obj_t *btn, const char *symbol, uint32_t color)
{
    lv_obj_t *text = label(btn, symbol, &lv_font_montserrat_20, color);
    lv_obj_center(text);
}

void save_files()
{
    std::string text;
    for (const MediaFile &file : g.files)
    {
        if (!text.empty()) text += '\n';
        text += file.path;
    }
    ldesk_app_settings_set("mediaplayer.files", text.c_str());
}

void load_files()
{
    g.files.clear();
    const std::string text = ldesk_settings_get("mediaplayer.files", "");
    size_t start = 0;
    while (start < text.size() && g.files.size() < kMaxFiles)
    {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string path = text.substr(start, end - start);
        start = end + 1;
        if (path.empty()) continue;
        struct stat st = {};
        if (stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) continue;
        const std::string name = base_name(path);
        const bool video = is_video_ext(name);
        const bool audio = is_audio_ext(name);
        if (!video && !audio) continue;
        bool duplicate = false;
        for (const MediaFile &file : g.files)
        {
            if (file.path == path)
            {
                duplicate = true;
                break;
            }
        }
        if (!duplicate)
        {
            g.files.push_back({name, path, video ? MediaKind::Video
                                                 : MediaKind::Audio});
        }
    }
}

void add_file(const std::string &path)
{
    struct stat st = {};
    if (stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) return;
    const std::string name = base_name(path);
    const bool video = is_video_ext(name);
    const bool audio = is_audio_ext(name);
    if (!video && !audio) return;
    for (const MediaFile &file : g.files)
    {
        if (file.path == path) return;
    }
    g.files.push_back({name, path, video ? MediaKind::Video : MediaKind::Audio});
    save_files();
}

void scan_media()
{
    load_files();
}

void pick_media()
{
    std::string dir = g.picker_dir;
    struct stat st = {};
    if (dir.empty() || stat(dir.c_str(), &st) != 0 || !S_ISDIR(st.st_mode))
    {
        dir = home_dir();
    }
    ldesk::FilePicker::open(dir, ldesk::FilePickerKind::Media,
        [](const std::string &path) {
            g.picker_dir = parent_path(path);
            ldesk_app_settings_set("mediaplayer.dir", g.picker_dir.c_str());
            add_file(path);
            const std::string name = base_name(path);
            g.tab = is_video_ext(name) ? 1 : 0;
            rebuild();
        });
}

std::vector<int> tab_indices()
{
    std::vector<int> out;
    for (size_t i = 0; i < g.files.size(); i++)
    {
        const bool video = g.files[i].kind == MediaKind::Video;
        if ((g.tab == 0 && !video) || (g.tab == 1 && video)) out.push_back((int)i);
    }
    return out;
}

void rebuild();
void close_player();

void open_player(int file_index)
{
    if (file_index < 0 || file_index >= (int)g.files.size()) return;
    g.queue = tab_indices();
    g.queue_index = -1;
    for (size_t i = 0; i < g.queue.size(); i++)
    {
        if (g.queue[i] == file_index)
        {
            g.queue_index = (int)i;
            break;
        }
    }
    g.player_view = true;
    g.current_path = g.files[file_index].path;
    g_player.start(g.files[file_index].path, g.files[file_index].kind, 0);
    rebuild();
}

void play_relative(int delta)
{
    if (g.queue.empty()) return;
    if (g.queue_index < 0) g.queue_index = 0;
    else g.queue_index = (g.queue_index + delta + (int)g.queue.size()) %
                         (int)g.queue.size();
    const int file_index = g.queue[g.queue_index];
    if (file_index < 0 || file_index >= (int)g.files.size()) return;
    g.current_path = g.files[file_index].path;
    g_player.start(g.files[file_index].path, g.files[file_index].kind, 0);
    g.frame_seq = 0;
    g.video_dsc_ready = false;
    rebuild();
}

void close_player()
{
    g_player.stop();
    g.player_view = false;
    g.queue.clear();
    g.queue_index = -1;
    g.current_path.clear();
    if (g.timer != nullptr)
    {
        lv_timer_delete(g.timer);
        g.timer = nullptr;
    }
    g.video_dsc_ready = false;
    rebuild();
}

void go_back()
{
    if (g.player_view)
    {
        close_player();
        return;
    }
    ldesk_app_request_home();
}

const MediaFile *current_file()
{
    if (!g.player_view || g.current_path.empty()) return nullptr;
    for (const MediaFile &file : g.files)
    {
        if (file.path == g.current_path) return &file;
    }
    return nullptr;
}

void update_progress_labels()
{
    if (!g.player_view || g.progress == nullptr) return;
    const int duration = g_player.duration();
    const int position = g_player.position();
    if (g.elapsed != nullptr)
    {
        lv_label_set_text(g.elapsed, format_time(position).c_str());
    }
    if (g.duration != nullptr)
    {
        lv_label_set_text(g.duration,
                          duration > 0 ? format_time(duration).c_str() : "--:--");
    }
    if (duration > 0)
    {
        lv_slider_set_range(g.progress, 0, duration);
        if (!lv_obj_has_state(g.progress, LV_STATE_PRESSED))
        {
            lv_slider_set_value(g.progress, std::min(position, duration),
                                LV_ANIM_OFF);
        }
    }
}

void update_play_button()
{
    if (g.play_label == nullptr) return;
    const bool playing = g_player.running() && !g_player.paused();
    lv_label_set_text(g.play_label,
                      playing ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY);
}

void toggle_playback()
{
    if (g_player.running())
    {
        g_player.toggle_pause();
    }
    else if (const MediaFile *file = current_file())
    {
        g_player.start(file->path, file->kind, 0);
        g.video_dsc_ready = false;
    }
    update_play_button();
    update_progress_labels();
}

void player_tick(lv_timer_t *)
{
    if (!g.player_view) return;
    g_player.poll_finished();
    if (!g_player.running() && g_player.duration() > 0 &&
        g_player.position() >= g_player.duration() - 1)
    {
        update_play_button();
    }
    if (g_player.kind() == MediaKind::Video)
    {
        std::vector<uint8_t> frame;
        uint32_t seq = 0;
        if (g_player.take_frame(frame, seq))
        {
            if (!g.video_dsc_ready)
            {
                g.video_bgra.resize((size_t)kVideoW * kVideoH * 4);
                g.video_dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
                g.video_dsc.header.cf = LV_COLOR_FORMAT_ARGB8888;
                g.video_dsc.header.w = kVideoW;
                g.video_dsc.header.h = kVideoH;
                g.video_dsc.header.stride = kVideoW * 4;
                g.video_dsc.data_size = g.video_bgra.size();
                g.video_dsc.data = g.video_bgra.data();
                g.video_dsc_ready = true;
                if (g.video_img != nullptr && lv_obj_is_valid(g.video_img))
                {
                    lv_image_set_src(g.video_img, &g.video_dsc);
                }
            }
            for (int y = 0; y < kVideoH; y++)
            {
                const uint8_t *src = frame.data() + (size_t)y * kVideoW * 3;
                uint8_t *dst = g.video_bgra.data() + (size_t)y * kVideoW * 4;
                for (int x = 0; x < kVideoW; x++)
                {
                    dst[x * 4 + 0] = src[x * 3 + 2];
                    dst[x * 4 + 1] = src[x * 3 + 1];
                    dst[x * 4 + 2] = src[x * 3 + 0];
                    dst[x * 4 + 3] = 0xff;
                }
            }
            g.frame_seq = seq;
            if (g.video_hint != nullptr && lv_obj_is_valid(g.video_hint))
            {
                lv_obj_add_flag(g.video_hint, LV_OBJ_FLAG_HIDDEN);
            }
            if (g.video_img != nullptr && lv_obj_is_valid(g.video_img))
            {
                lv_obj_invalidate(g.video_img);
            }
        }
    }
    if (++g.timer_tick >= 8)
    {
        g.timer_tick = 0;
        update_progress_labels();
        update_play_button();
    }
}

void build_header(lv_obj_t *root)
{
    const Metrics &m = g.m;
    lv_obj_t *header = box(root);
    lv_obj_set_size(header, m.w, m.header_h);
    lv_obj_set_pos(header, 0, 0);
    lv_obj_set_style_pad_left(header, m.pad, 0);
    lv_obj_set_style_pad_right(header, m.pad, 0);
    flex_row(header, 10);

    lv_obj_t *back = circle_button(header, m.button);
    symbol_button(back, LV_SYMBOL_LEFT, c_text());
    lv_obj_add_event_cb(back, [](lv_event_t *) { go_back(); },
                        LV_EVENT_CLICKED, nullptr);

    lv_obj_t *title_col = box(header);
    lv_obj_set_flex_grow(title_col, 1);
    lv_obj_set_width(title_col, 1);
    flex_col(title_col, 1);
    std::string title = g.player_view && current_file() != nullptr
                            ? current_file()->name
                            : T("media.title");
    std::string subtitle;
    if (g.player_view && current_file() != nullptr)
    {
        subtitle = current_file()->kind == MediaKind::Video
                       ? T("media.video")
                       : T("media.audio");
        if (g_player.duration() > 0)
        {
            subtitle += " · " + format_time(g_player.duration());
        }
    }
    else
    {
        subtitle = T("media.subtitle");
    }
    lv_obj_t *title_label = label(title_col, title.c_str(),
                                  font_at(m.compact ? 22 : 20), c_text());
    lv_obj_set_width(title_label, lv_pct(100));
    lv_label_set_long_mode(title_label, LV_LABEL_LONG_DOT);
    lv_obj_t *sub = label(title_col, subtitle.c_str(),
                          font_at(m.compact ? 14 : 13), c_dim());
    lv_obj_set_width(sub, lv_pct(100));
    lv_label_set_long_mode(sub, LV_LABEL_LONG_DOT);

    if (!g.player_view)
    {
        lv_obj_t *add = circle_button(header, m.button);
        symbol_button(add, LV_SYMBOL_PLUS, c_text());
        lv_obj_add_event_cb(add, [](lv_event_t *) { pick_media(); },
                            LV_EVENT_CLICKED, nullptr);
        lv_obj_t *refresh = circle_button(header, m.button);
        symbol_button(refresh, LV_SYMBOL_REFRESH, c_text());
        lv_obj_add_event_cb(refresh, [](lv_event_t *) {
            scan_media();
            rebuild();
        }, LV_EVENT_CLICKED, nullptr);
    }
}

void build_library(lv_obj_t *root)
{
    const Metrics &m = g.m;
    lv_obj_t *tabs = box(root);
    lv_obj_set_size(tabs, m.w - m.pad * 2, 34);
    lv_obj_set_pos(tabs, m.pad, m.header_h);
    lv_obj_set_style_bg_color(tabs, lv_color_hex(c_surface2()), 0);
    lv_obj_set_style_bg_opa(tabs, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(tabs, 8, 0);
    lv_obj_set_style_pad_all(tabs, 2, 0);
    flex_row(tabs, 2);
    for (int i = 0; i < 2; i++)
    {
        const bool selected = g.tab == i;
        lv_obj_t *btn = lv_button_create(tabs);
        lv_obj_remove_style_all(btn);
        lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_flex_grow(btn, 1);
        lv_obj_set_height(btn, 30);
        lv_obj_set_style_radius(btn, 6, 0);
        lv_obj_set_style_bg_color(btn, lv_color_hex(c_surface()), 0);
        lv_obj_set_style_bg_opa(btn, selected ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        lv_obj_t *text = label(btn, T(i == 0 ? "media.music" : "media.videos"),
                               font_at(14), selected ? c_text() : c_dim());
        lv_obj_center(text);
        lv_obj_add_event_cb(btn, [](lv_event_t *e) {
            g.tab = (int)(intptr_t)lv_event_get_user_data(e);
            rebuild();
        }, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }

    lv_obj_t *scroll = lv_obj_create(root);
    lv_obj_set_size(scroll, m.w, m.h - m.header_h - 40);
    lv_obj_set_pos(scroll, 0, m.header_h + 40);
    lv_obj_set_style_pad_left(scroll, m.pad, 0);
    lv_obj_set_style_pad_right(scroll, m.pad, 0);
    lv_obj_set_style_pad_top(scroll, 6, 0);
    lv_obj_set_style_pad_bottom(scroll, 12, 0);
    lv_obj_set_style_bg_opa(scroll, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(scroll, 0, 0);
    lv_obj_set_flex_flow(scroll, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(scroll, 6, 0);
    g.list_scroll = scroll;

    const std::vector<int> visible = tab_indices();
    if (visible.empty())
    {
        lv_obj_t *empty = box(scroll);
        lv_obj_set_size(empty, lv_pct(100), 170);
        lv_obj_set_flex_flow(empty, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(empty, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        label(empty, T("media.empty"), font_at(20), c_dim());
        label(empty, T("media.emptyHint"), font_at(14), c_dim());
        lv_obj_t *add = lv_button_create(empty);
        lv_obj_set_size(add, 160, 42);
        lv_obj_set_style_radius(add, 8, 0);
        lv_obj_set_style_bg_color(add, lv_color_hex(c_accent()), 0);
        lv_obj_set_style_bg_opa(add, LV_OPA_COVER, 0);
        lv_obj_t *txt = label(add, T("picker.addMedia"), font_at(16), 0xffffff);
        lv_obj_center(txt);
        lv_obj_add_event_cb(add, [](lv_event_t *) { pick_media(); },
                            LV_EVENT_CLICKED, nullptr);
        return;
    }

    for (int index : visible)
    {
        const MediaFile &file = g.files[index];
        lv_obj_t *row = lv_button_create(scroll);
        lv_obj_remove_style_all(row);
        lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_size(row, lv_pct(100), m.row_h);
        lv_obj_set_style_radius(row, m.radius, 0);
        lv_obj_set_style_bg_color(row, lv_color_hex(c_surface()), 0);
        lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
        lv_obj_set_style_pad_left(row, 12, 0);
        lv_obj_set_style_pad_right(row, 12, 0);
        flex_row(row, 12);

        lv_obj_t *icon_box = box(row);
        lv_obj_set_size(icon_box, 38, 38);
        lv_obj_set_style_radius(icon_box, 10, 0);
        lv_obj_set_style_bg_color(icon_box, lv_color_hex(c_accent()), 0);
        lv_obj_set_style_bg_opa(icon_box, 30, 0);
        lv_obj_t *icon = label(icon_box,
                               file.kind == MediaKind::Video ? LV_SYMBOL_VIDEO
                                                             : LV_SYMBOL_AUDIO,
                               &lv_font_montserrat_20, c_accent());
        lv_obj_center(icon);

        lv_obj_t *text_col = box(row);
        lv_obj_set_flex_grow(text_col, 1);
        lv_obj_set_width(text_col, 1);
        flex_col(text_col, 1);
        lv_obj_t *name = label(text_col, file.name.c_str(), font_at(16),
                               c_text());
        lv_obj_set_width(name, lv_pct(100));
        lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
        const size_t dot = file.name.find_last_of('.');
        std::string meta = dot == std::string::npos
                               ? T("media.unknown")
                               : file.name.substr(dot + 1);
        for (char &c : meta) c = (char)toupper((unsigned char)c);
        label(text_col, meta.c_str(), font_at(12), c_dim());

        lv_obj_t *play = lv_label_create(row);
        lv_label_set_text(play, LV_SYMBOL_PLAY);
        lv_obj_set_style_text_font(play, &lv_font_montserrat_20, 0);
        lv_obj_set_style_text_color(play, lv_color_hex(c_accent()), 0);

        lv_obj_add_event_cb(row, [](lv_event_t *e) {
            open_player((int)(intptr_t)lv_event_get_user_data(e));
        }, LV_EVENT_CLICKED, (void *)(intptr_t)index);
    }
}

void build_player(lv_obj_t *root)
{
    const Metrics &m = g.m;
    const MediaFile *file = current_file();
    if (file == nullptr)
    {
        close_player();
        return;
    }

    if (file->kind == MediaKind::Video)
    {
        lv_obj_t *area = lv_obj_create(root);
        lv_obj_set_size(area, m.w, m.h - m.header_h - 116);
        lv_obj_set_pos(area, 0, m.header_h);
        lv_obj_set_style_bg_color(area, lv_color_hex(0x050607), 0);
        lv_obj_set_style_bg_opa(area, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(area, 0, 0);
        lv_obj_set_style_radius(area, 0, 0);
        lv_obj_set_style_pad_all(area, 0, 0);
        g.video_area = area;
        lv_obj_t *img = lv_image_create(area);
        lv_obj_set_size(img, kVideoW, kVideoH);
        lv_obj_center(img);
        g.video_img = img;
        if (g.video_dsc_ready)
        {
            lv_image_set_src(img, &g.video_dsc);
        }
        lv_obj_t *hint = label(area, T("media.videoLoading"),
                               font_at(14), c_dim());
        lv_obj_center(hint);
        g.video_hint = hint;
        if (g.video_dsc_ready) lv_obj_add_flag(hint, LV_OBJ_FLAG_HIDDEN);
    }
    else
    {
        lv_obj_t *cover = lv_obj_create(root);
        lv_obj_set_size(cover, m.w, m.h - m.header_h - 116);
        lv_obj_set_pos(cover, 0, m.header_h);
        lv_obj_set_style_bg_color(cover, lv_color_hex(c_surface()), 0);
        lv_obj_set_style_bg_opa(cover, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(cover, 0, 0);
        lv_obj_set_style_radius(cover, 0, 0);
        lv_obj_set_flex_flow(cover, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(cover, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_row(cover, 12, 0);

        lv_obj_t *art = lv_obj_create(cover);
        lv_obj_remove_style_all(art);
        lv_obj_set_size(art, 170, 170);
        lv_obj_set_style_radius(art, 28, 0);
        lv_obj_set_style_bg_color(art, lv_color_hex(c_accent()), 0);
        lv_obj_set_style_bg_grad_color(art, lv_color_hex(0xd946ef), 0);
        lv_obj_set_style_bg_grad_dir(art, LV_GRAD_DIR_VER, 0);
        lv_obj_set_style_bg_opa(art, LV_OPA_COVER, 0);
        lv_obj_set_style_shadow_width(art, 24, 0);
        lv_obj_set_style_shadow_opa(art, 45, 0);
        lv_obj_set_style_shadow_color(art, lv_color_hex(c_accent()), 0);
        lv_obj_t *icon = label(art, LV_SYMBOL_AUDIO, &lv_font_montserrat_28,
                               0xffffff);
        lv_obj_set_style_text_font(icon, &lv_font_montserrat_28, 0);
        lv_obj_center(icon);
        lv_obj_t *name = label(cover, file->name.c_str(), font_at(20), c_text());
        lv_obj_set_width(name, lv_pct(80));
        lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_CENTER, 0);
        g.cover = cover;
    }

    lv_obj_t *controls = box(root);
    lv_obj_set_size(controls, m.w, 116);
    lv_obj_set_pos(controls, 0, m.h - 116);
    lv_obj_set_style_bg_color(controls, lv_color_hex(c_surface()), 0);
    lv_obj_set_style_bg_opa(controls, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(controls, 1, 0);
    lv_obj_set_style_border_side(controls, LV_BORDER_SIDE_TOP, 0);
    lv_obj_set_style_border_color(controls, lv_color_hex(c_border()), 0);
    lv_obj_set_style_pad_left(controls, m.pad, 0);
    lv_obj_set_style_pad_right(controls, m.pad, 0);
    lv_obj_set_style_pad_top(controls, 8, 0);
    flex_col(controls, 6);

    lv_obj_t *progress_row = box(controls);
    lv_obj_set_width(progress_row, lv_pct(100));
    flex_row(progress_row, 8);
    g.elapsed = label(progress_row, "0:00", font_at(12), c_dim());
    lv_obj_set_width(g.elapsed, 46);
    lv_obj_set_style_text_align(g.elapsed, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_t *bar = lv_slider_create(progress_row);
    lv_obj_set_flex_grow(bar, 1);
    lv_obj_set_height(bar, 10);
    lv_slider_set_range(bar, 0, 1);
    lv_obj_set_style_bg_color(bar, lv_color_hex(c_surface2()), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(bar, lv_color_hex(c_accent()), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(bar, lv_color_hex(c_accent()), LV_PART_KNOB);
    g.progress = bar;
    g.duration = label(progress_row, "--:--", font_at(12), c_dim());
    lv_obj_set_width(g.duration, 52);
    lv_obj_set_style_text_align(g.duration, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_add_event_cb(bar, [](lv_event_t *e) {
        if (g.progress != nullptr && g_player.can_seek())
        {
            g_player.seek(lv_slider_get_value(g.progress));
            update_progress_labels();
        }
    }, LV_EVENT_RELEASED, nullptr);

    lv_obj_t *buttons = box(controls);
    lv_obj_set_width(buttons, lv_pct(100));
    flex_row(buttons, 14);
    lv_obj_set_flex_align(buttons, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t *prev = circle_button(buttons, m.button);
    symbol_button(prev, LV_SYMBOL_LEFT, c_text());
    lv_obj_add_event_cb(prev, [](lv_event_t *) { play_relative(-1); },
                        LV_EVENT_CLICKED, nullptr);
    lv_obj_t *play = circle_button(buttons, m.button + 8);
    g.play_btn = play;
    g.play_label = label(play, LV_SYMBOL_PLAY,
                         &lv_font_montserrat_20, c_text());
    lv_obj_center(g.play_label);
    lv_obj_add_event_cb(play, [](lv_event_t *) { toggle_playback(); },
                        LV_EVENT_CLICKED, nullptr);
    update_play_button();
    lv_obj_t *next = circle_button(buttons, m.button);
    symbol_button(next, LV_SYMBOL_RIGHT, c_text());
    lv_obj_add_event_cb(next, [](lv_event_t *) { play_relative(1); },
                        LV_EVENT_CLICKED, nullptr);

    if (!g_player.error().empty())
    {
        lv_obj_t *error = label(controls, g_player.error().c_str(),
                                font_at(12), c_dim());
        lv_obj_set_width(error, lv_pct(100));
        lv_label_set_long_mode(error, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_align(error, LV_TEXT_ALIGN_CENTER, 0);
    }

    update_progress_labels();
    if (g.timer == nullptr)
    {
        g.timer = lv_timer_create(player_tick, 33, nullptr);
        g.timer_tick = 0;
    }
}

void rebuild()
{
    if (g.root == nullptr) return;
    if (g_swipe.active()) g_swipe.deinit();
    lv_obj_clean(g.root);
    g.list_scroll = nullptr;
    g.video_area = nullptr;
    g.video_img = nullptr;
    g.video_hint = nullptr;
    g.cover = nullptr;
    g.progress = nullptr;
    g.elapsed = nullptr;
    g.duration = nullptr;
    g.play_btn = nullptr;
    g.play_label = nullptr;

    build_header(g.root);
    if (g.player_view) build_player(g.root);
    else build_library(g.root);

    ldesk::SwipeGesture::Config cfg;
    cfg.root = g.root;
    cfg.width = g.m.w;
    cfg.height = g.m.h;
    cfg.icon_size = g.m.compact ? 64 : 48;
    cfg.debug_font = font_at(14);
    cfg.backdrop_color = c_bg();
    cfg.dim_color = c_dim();
    cfg.debug_bg_color = c_surface2();
    cfg.can_start = [] { return true; };
    cfg.on_back = [] { go_back(); };
    cfg.on_home = [] {
        if (g_player.running() && g_player.kind() == MediaKind::Video &&
            !g_player.paused())
        {
            g_player.toggle_pause();
        }
        ldesk_app_request_home();
    };
    g_swipe.init(cfg);
    g_swipe.set_scrolls(g.player_view ? g.video_area : g.list_scroll, nullptr);
}

void init_metrics(int width, int height)
{
    Metrics &m = g.m;
    m.w = width;
    m.h = height;
    m.has_mouse = env_flag("LDESK_HAS_MOUSE");
    const ldesk::ScreenLayout layout = ldesk::screen_layout(width, height);
    m.compact = layout.small;
    m.portrait = layout.portrait;
    m.header_h = m.compact ? 84 : 56;
    m.pad = m.compact ? 14 : 18;
    m.gap = m.compact ? 10 : 12;
    m.button = m.compact ? 48 : 44;
    m.row_h = m.compact ? 60 : 56;
    m.radius = m.compact ? 12 : 14;
}

} /* namespace */

extern "C" int ldesk_app_main(lv_obj_t *parent)
{
    if (parent == nullptr) return 1;
    lv_obj_t *screen = lv_screen_active();
    init_metrics((int)lv_obj_get_width(screen), (int)lv_obj_get_height(screen));
    const BackendCaps available = caps();
    fprintf(stderr, "mediaplayer: backend gst=%d ffmpeg=%d ffplay=%d ffprobe=%d\n",
            available.gst ? 1 : 0, available.ffmpeg ? 1 : 0,
            available.ffplay ? 1 : 0, available.ffprobe ? 1 : 0);
    g.picker_dir = ldesk_settings_get("mediaplayer.dir", "");
    if (g.picker_dir.empty()) g.picker_dir = home_dir();
    load_files();

    const char *initial = getenv("LDESK_APP_FILE");
    if (initial != nullptr && initial[0] != '\0')
    {
        const std::string path(initial);
        add_file(path);
        for (size_t i = 0; i < g.files.size(); i++)
        {
            if (g.files[i].path == path)
            {
                g.tab = g.files[i].kind == MediaKind::Video ? 1 : 0;
                g.root = lv_obj_create(parent);
                lv_obj_set_size(g.root, lv_pct(100), lv_pct(100));
                lv_obj_set_pos(g.root, 0, 0);
                lv_obj_set_style_pad_all(g.root, 0, 0);
                lv_obj_set_style_border_width(g.root, 0, 0);
                lv_obj_set_style_radius(g.root, 0, 0);
                lv_obj_set_style_bg_color(g.root, lv_color_hex(c_bg()), 0);
                lv_obj_set_style_bg_opa(g.root, LV_OPA_COVER, 0);
                open_player((int)i);
                return 0;
            }
        }
    }

    g.root = lv_obj_create(parent);
    lv_obj_set_size(g.root, lv_pct(100), lv_pct(100));
    lv_obj_set_pos(g.root, 0, 0);
    lv_obj_set_style_pad_all(g.root, 0, 0);
    lv_obj_set_style_border_width(g.root, 0, 0);
    lv_obj_set_style_radius(g.root, 0, 0);
    lv_obj_set_style_bg_color(g.root, lv_color_hex(c_bg()), 0);
    lv_obj_set_style_bg_opa(g.root, LV_OPA_COVER, 0);
    rebuild();
    return 0;
}

extern "C" void ldesk_app_deinit(void)
{
    g_player.stop();
    g_swipe.deinit();
    if (g.timer != nullptr)
    {
        lv_timer_delete(g.timer);
        g.timer = nullptr;
    }
    g.files.clear();
    g.root = nullptr;
}
