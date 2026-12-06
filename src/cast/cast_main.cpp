/**
 * @file    cast_main.cpp
 * @brief   ldesk-cast: MJPEG-over-HTTP screen mirroring daemon
 *
 * Reads the newest logical frame from /dev/shm/ldesk-screen.  The display
 * process owns the DRM/fbdev scanout and publishes frames here, so this daemon
 * survives app switches and never touches DRM master.
 */
#include <ldesk/cast/frame_shm.h>
#include <ldesk/core/log.h>

#include <arpa/inet.h>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ifaddrs.h>
#include <jpeglib.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace
{

constexpr const char *kPidFile = "/tmp/ldesk-cast.pid";
volatile sig_atomic_t g_running = 1;
int g_listen_fd = -1;
int g_port = 8099;

void on_term(int)
{
    g_running = 0;
    unlink(kPidFile);
    if (g_listen_fd >= 0)
    {
        close(g_listen_fd);
        g_listen_fd = -1;
    }
}

bool is_running(const char *pidfile)
{
    FILE *file = fopen(pidfile, "r");
    if (file == nullptr) return false;
    long pid = 0;
    const bool ok = fscanf(file, "%ld", &pid) == 1;
    fclose(file);
    return ok && pid > 0 && (kill((pid_t)pid, 0) == 0 || errno == EPERM);
}

std::string local_ip()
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

bool send_all(int fd, const void *data, size_t len)
{
    const auto *ptr = static_cast<const uint8_t *>(data);
    while (len > 0)
    {
        const ssize_t sent = send(fd, ptr, len, MSG_NOSIGNAL);
        if (sent <= 0) return false;
        ptr += sent;
        len -= (size_t)sent;
    }
    return true;
}

bool encode_jpeg(const uint8_t *bgrx, int width, int height, int stride,
                 std::vector<uint8_t> &out)
{
    if (bgrx == nullptr || width <= 0 || height <= 0 || stride < width * 4)
        return false;

    jpeg_compress_struct cinfo = {};
    jpeg_error_mgr jerr = {};
    cinfo.err = jpeg_std_error(&jerr);
    jpeg_create_compress(&cinfo);

    unsigned char *mem = nullptr;
    unsigned long mem_size = 0;
    jpeg_mem_dest(&cinfo, &mem, &mem_size);

    cinfo.image_width = (JDIMENSION)width;
    cinfo.image_height = (JDIMENSION)height;
    cinfo.input_components = 4;
    cinfo.in_color_space = JCS_EXT_BGRX;
    jpeg_set_defaults(&cinfo);
    jpeg_set_quality(&cinfo, 80, TRUE);
    jpeg_start_compress(&cinfo, TRUE);
    while (cinfo.next_scanline < cinfo.image_height)
    {
        JSAMPROW row = const_cast<JSAMPROW>(
            bgrx + (size_t)cinfo.next_scanline * (size_t)stride);
        jpeg_write_scanlines(&cinfo, &row, 1);
    }
    jpeg_finish_compress(&cinfo);
    out.assign(mem, mem + mem_size);
    free(mem);
    jpeg_destroy_compress(&cinfo);
    return true;
}

std::string page_html(const std::string &ip)
{
    return "<!doctype html><html><head><meta charset=\"utf-8\">"
           "<meta name=\"viewport\" content=\"width=device-width\">"
           "<title>ldesk screen</title>"
           "<style>body{background:#0b0d10;color:#e8eef5;font-family:system-ui,"
           "sans-serif;margin:0;padding:18px}h1{font-size:18px;margin:0 0 6px}"
           "p{margin:0 0 14px;color:#9aa3b0;font-size:13px}"
           "img{display:block;width:min(100%,1280px);border-radius:12px;"
           "box-shadow:0 18px 50px rgba(0,0,0,.45);background:#14181e}</style>"
           "</head><body><h1>ldesk screen</h1><p>MJPEG over HTTP · " +
           ip + ":" + std::to_string(g_port) +
           "</p><img src=\"/stream.mjpg\" alt=\"ldesk screen\"></body></html>";
}

void stream_client(int fd)
{
    ldesk::FrameShmReader reader;
    std::vector<uint8_t> pixels;
    std::vector<uint8_t> jpeg;
    int width = 0;
    int height = 0;
    int stride = 0;
    uint32_t format = 0;
    uint64_t sequence = 0;
    uint64_t last_sequence = 0;
    auto last_send = std::chrono::steady_clock::now() -
                     std::chrono::seconds(1);

    while (g_running)
    {
        if (!reader.ready() && !reader.open())
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
            continue;
        }
        reader.heartbeat();

        const bool fresh = reader.read(pixels, width, height, stride, format,
                                       sequence);
        const auto now = std::chrono::steady_clock::now();
        const bool due = std::chrono::duration_cast<std::chrono::milliseconds>(
                             now - last_send).count() >= 100;
        if ((!fresh || sequence == last_sequence) && !due)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            continue;
        }
        if (!fresh && pixels.empty())
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            continue;
        }
        if (format != ldesk::kCastFormatBgrx8888)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            continue;
        }

        if (!encode_jpeg(pixels.data(), width, height, stride, jpeg))
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            continue;
        }

        char header[160];
        const int n = snprintf(header, sizeof(header),
                               "--frame\r\nContent-Type: image/jpeg\r\n"
                               "Content-Length: %zu\r\n\r\n",
                               jpeg.size());
        if (n <= 0 || !send_all(fd, header, (size_t)n) ||
            !send_all(fd, jpeg.data(), jpeg.size()) ||
            !send_all(fd, "\r\n", 2))
        {
            break;
        }
        last_sequence = sequence;
        last_send = now;
    }
}

void handle_client(int fd)
{
    char request[4096] = {};
    size_t used = 0;
    while (used + 1 < sizeof(request))
    {
        const ssize_t n = recv(fd, request + used, sizeof(request) - used - 1, 0);
        if (n <= 0) break;
        used += (size_t)n;
        request[used] = '\0';
        if (strstr(request, "\r\n\r\n") != nullptr) break;
    }

    char method[8] = {};
    char path[512] = {};
    if (sscanf(request, "%7s %511s", method, path) != 2)
    {
        close(fd);
        return;
    }

    const std::string target(path);
    if (target == "/" || target == "/index.html")
    {
        const std::string html = page_html(local_ip());
        char header[160];
        const int n = snprintf(header, sizeof(header),
                               "HTTP/1.1 200 OK\r\nContent-Type: text/html; "
                               "charset=utf-8\r\nContent-Length: %zu\r\n"
                               "Cache-Control: no-store\r\n\r\n",
                               html.size());
        if (n > 0) send_all(fd, header, (size_t)n);
        send_all(fd, html.data(), html.size());
    }
    else if (target == "/stream.mjpg")
    {
        static const char header[] =
            "HTTP/1.1 200 OK\r\n"
            "Content-Type: multipart/x-mixed-replace; boundary=frame\r\n"
            "Cache-Control: no-store\r\n"
            "Connection: close\r\n\r\n";
        if (send_all(fd, header, sizeof(header) - 1))
        {
            stream_client(fd);
        }
    }
    else if (target == "/health")
    {
        static const char body[] = "ok\n";
        static const char header[] =
            "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\n"
            "Content-Length: 3\r\nConnection: close\r\n\r\n";
        send_all(fd, header, sizeof(header) - 1);
        send_all(fd, body, sizeof(body) - 1);
    }
    else
    {
        static const char header[] =
            "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n"
            "Connection: close\r\n\r\n";
        send_all(fd, header, sizeof(header) - 1);
    }
    close(fd);
}

} /* namespace */

int main(int argc, char **argv)
{
    for (int i = 1; i < argc; i++)
    {
        if (strcmp(argv[i], "--port") == 0 && i + 1 < argc)
        {
            g_port = atoi(argv[++i]);
        }
    }
    if (g_port <= 0 || g_port > 65535) g_port = 8099;

    ldesk::log_init("/etc/ldesk/zlog.conf", "zlog.conf");

    if (is_running(kPidFile))
    {
        LDESK_LOGI("ldesk-cast: already running");
        return 1;
    }

    struct sigaction action = {};
    action.sa_handler = on_term;
    sigemptyset(&action.sa_mask);
    sigaction(SIGTERM, &action, nullptr);
    sigaction(SIGINT, &action, nullptr);
    signal(SIGPIPE, SIG_IGN);

    g_listen_fd = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (g_listen_fd < 0)
    {
        LDESK_LOGE("ldesk-cast: socket failed: %s", strerror(errno));
        return 1;
    }
    int one = 1;
    setsockopt(g_listen_fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));

    sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons((uint16_t)g_port);
    if (bind(g_listen_fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) != 0)
    {
        LDESK_LOGE("ldesk-cast: bind %d failed: %s", g_port,
                strerror(errno));
        return 1;
    }
    if (listen(g_listen_fd, 8) != 0)
    {
        LDESK_LOGE("ldesk-cast: listen failed: %s", strerror(errno));
        return 1;
    }

    FILE *pid = fopen(kPidFile, "w");
    if (pid != nullptr)
    {
        fprintf(pid, "%ld\n", (long)getpid());
        fclose(pid);
    }

    LDESK_LOGI("ldesk-cast: http://%s:%d/", local_ip().c_str(), g_port);

    while (g_running)
    {
        sockaddr_in client = {};
        socklen_t len = sizeof(client);
        const int fd = accept(g_listen_fd, reinterpret_cast<sockaddr *>(&client),
                              &len);
        if (fd < 0)
        {
            if (errno == EINTR) continue;
            break;
        }
        setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
        std::thread(handle_client, fd).detach();
    }

    if (g_listen_fd >= 0) close(g_listen_fd);
    unlink(kPidFile);
    ldesk::log_deinit();
    return 0;
}
