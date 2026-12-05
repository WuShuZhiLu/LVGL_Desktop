/**
 * @file    sysinfo.cpp
 * @brief   Linux sysfs/procfs 能力探测;读不到就留空,不猜测
 */
#include <ldesk/sysinfo.h>
#include <ldesk/status.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <limits.h>
#include <string>
#include <sys/statvfs.h>
#include <sys/utsname.h>
#include <unistd.h>
#include <vector>

namespace
{

constexpr int kMaxCpu = LDESK_SYSINFO_MAX_CPU;
constexpr int kMaxNpu = LDESK_SYSINFO_MAX_NPU;
constexpr int kMaxTemp = LDESK_SYSINFO_MAX_TEMP;
constexpr int kMaxStorage = LDESK_SYSINFO_MAX_STORAGE;

struct CpuPrev
{
    unsigned long long total = 0;
    unsigned long long idle = 0;
    bool valid = false;
};

CpuPrev g_cpu_prev[kMaxCpu];

struct MountInfo
{
    std::string devno;
    std::string mount;
    std::string fs;
};

std::string trim(const std::string &s)
{
    size_t b = 0, e = s.size();
    while (b < e && std::isspace((unsigned char)s[b])) b++;
    while (e > b && std::isspace((unsigned char)s[e - 1])) e--;
    return s.substr(b, e - b);
}

bool read_text(const std::string &path, std::string &out, size_t max_len = 4096)
{
    FILE *f = fopen(path.c_str(), "rb");
    if (f == nullptr)
    {
        return false;
    }
    out.resize(max_len);
    const size_t got = fread(out.data(), 1, max_len, f);
    fclose(f);
    out.resize(got);
    return true;
}

bool read_int_file(const std::string &path, long long &out)
{
    FILE *f = fopen(path.c_str(), "r");
    if (f == nullptr)
    {
        return false;
    }
    long long value = 0;
    const int got = fscanf(f, "%lld", &value);
    fclose(f);
    if (got != 1)
    {
        return false;
    }
    out = value;
    return true;
}

bool read_float_file(const std::string &path, double &out)
{
    FILE *f = fopen(path.c_str(), "r");
    if (f == nullptr)
    {
        return false;
    }
    double value = 0.0;
    const int got = fscanf(f, "%lf", &value);
    fclose(f);
    if (got != 1)
    {
        return false;
    }
    out = value;
    return true;
}

void copy_str(char *dst, size_t size, const std::string &src)
{
    if (size == 0)
    {
        return;
    }
    std::snprintf(dst, size, "%s", src.c_str());
}

std::string parent_block(const std::string &name)
{
    if (name.compare(0, 4, "nvme") == 0 || name.compare(0, 6, "mmcblk") == 0)
    {
        const size_t p = name.rfind('p');
        if (p != std::string::npos && p + 1 < name.size() &&
            std::isdigit((unsigned char)name[p + 1]))
        {
            return name.substr(0, p);
        }
        return name;
    }
    size_t end = name.size();
    while (end > 0 && std::isdigit((unsigned char)name[end - 1]))
    {
        end--;
    }
    return end > 0 ? name.substr(0, end) : name;
}

std::string unescape_mount(const std::string &in)
{
    std::string out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size(); i++)
    {
        if (in[i] == '\\' && i + 3 < in.size() &&
            in[i + 1] >= '0' && in[i + 1] <= '7' &&
            in[i + 2] >= '0' && in[i + 2] <= '7' &&
            in[i + 3] >= '0' && in[i + 3] <= '7')
        {
            const int value = (in[i + 1] - '0') * 64 +
                              (in[i + 2] - '0') * 8 +
                              (in[i + 3] - '0');
            out.push_back((char)value);
            i += 3;
        }
        else
        {
            out.push_back(in[i]);
        }
    }
    return out;
}

std::vector<MountInfo> read_mounts()
{
    std::vector<MountInfo> mounts;
    FILE *f = fopen("/proc/self/mountinfo", "r");
    if (f == nullptr)
    {
        return mounts;
    }
    char line[2048];
    while (fgets(line, sizeof(line), f) != nullptr)
    {
        std::vector<std::string> fields;
        char *save = nullptr;
        for (char *tok = strtok_r(line, " \n", &save); tok != nullptr;
             tok = strtok_r(nullptr, " \n", &save))
        {
            fields.emplace_back(tok);
        }
        if (fields.size() < 7)
        {
            continue;
        }
        const std::string &devno = fields[2];
        const std::string &mount = fields[4];
        size_t sep = 0;
        for (size_t i = 0; i + 1 < fields.size(); i++)
        {
            if (fields[i] == "-")
            {
                sep = i;
                break;
            }
        }
        if (sep == 0 || sep + 2 >= fields.size())
        {
            continue;
        }
        MountInfo info;
        info.devno = devno;
        info.mount = unescape_mount(mount);
        info.fs = fields[sep + 1];
        mounts.push_back(info);
    }
    fclose(f);
    return mounts;
}

std::string soc_from_compatible()
{
    std::string raw;
    if (!read_text("/proc/device-tree/compatible", raw, 2048))
    {
        return {};
    }
    size_t start = 0;
    while (start < raw.size())
    {
        size_t end = start;
        while (end < raw.size() && raw[end] != '\0') end++;
        const std::string item = raw.substr(start, end - start);
        if (item.compare(0, 9, "rockchip,") == 0)
        {
            std::string chip = item.substr(9);
            for (char &c : chip)
            {
                c = (char)std::toupper((unsigned char)c);
            }
            return chip;
        }
        start = end + 1;
    }
    return {};
}

std::string board_model()
{
    std::string raw;
    if (!read_text("/proc/device-tree/model", raw, 256))
    {
        return {};
    }
    const size_t nul = raw.find('\0');
    if (nul != std::string::npos) raw.resize(nul);
    return trim(raw);
}

std::string os_pretty_name()
{
    const char *paths[] = {"/etc/os-release", "/usr/lib/os-release"};
    for (const char *path : paths)
    {
        FILE *f = fopen(path, "r");
        if (f == nullptr) continue;
        char line[512];
        while (fgets(line, sizeof(line), f) != nullptr)
        {
            if (strncmp(line, "PRETTY_NAME=", 12) == 0)
            {
                std::string value = trim(line + 12);
                if (value.size() >= 2 && value.front() == '"' && value.back() == '"')
                {
                    value = value.substr(1, value.size() - 2);
                }
                fclose(f);
                return value;
            }
        }
        fclose(f);
    }
    return "Linux";
}

std::string thermal_label(const std::string &type)
{
    if (type == "soc-thermal" || type == "soc_thermal") return "SoC";
    if (type == "bigcore0-thermal" || type == "bigcore0_thermal") return "A76-0";
    if (type == "bigcore1-thermal" || type == "bigcore1_thermal") return "A76-1";
    if (type == "littlecore-thermal" || type == "littlecore_thermal") return "A55";
    if (type == "center-thermal" || type == "center_thermal") return "Center";
    if (type == "gpu-thermal" || type == "gpu_thermal") return "GPU";
    if (type == "npu-thermal" || type == "npu_thermal") return "NPU";
    return type.empty() ? "—" : type;
}

int thermal_rank(const std::string &name)
{
    if (name == "SoC") return 0;
    if (name == "A76-0") return 1;
    if (name == "A76-1") return 2;
    if (name == "A55") return 3;
    if (name == "Center") return 4;
    if (name == "GPU") return 5;
    if (name == "NPU") return 6;
    return 20;
}

struct TempEntry
{
    int rank;
    ldesk_temp_zone_t zone;
};

void read_temps(ldesk_sysinfo_t &out)
{
    DIR *dir = opendir("/sys/class/thermal");
    if (dir == nullptr) return;
    std::vector<TempEntry> entries;
    struct dirent *entry = nullptr;
    while ((entry = readdir(dir)) != nullptr)
    {
        const std::string name = entry->d_name;
        if (name.compare(0, 12, "thermal_zone") != 0) continue;
        const std::string base = "/sys/class/thermal/" + name;
        std::string type;
        if (!read_text(base + "/type", type, 64)) continue;
        type = trim(type);
        long long millideg = 0;
        if (!read_int_file(base + "/temp", millideg)) continue;

        ldesk_temp_zone_t zone = {};
        const std::string label = thermal_label(type);
        copy_str(zone.name, sizeof(zone.name), label);
        zone.temp_c = (int)(millideg / 1000);
        for (int i = 0; i < 8; i++)
        {
            char path[96];
            std::snprintf(path, sizeof(path), "%s/trip_point_%d_temp", base.c_str(), i);
            long long limit = 0;
            if (read_int_file(path, limit) && limit > 0)
            {
                zone.limit_c = (int)(limit / 1000);
                break;
            }
        }
        entries.push_back({thermal_rank(label), zone});
    }
    closedir(dir);
    std::sort(entries.begin(), entries.end(),
              [](const TempEntry &a, const TempEntry &b) {
                  if (a.rank != b.rank) return a.rank < b.rank;
                  return strcmp(a.zone.name, b.zone.name) < 0;
              });
    out.temp_count = std::min((int)entries.size(), kMaxTemp);
    for (int i = 0; i < out.temp_count; i++)
    {
        out.temps[i] = entries[i].zone;
    }
}

void read_cpu(ldesk_sysinfo_t &out)
{
    FILE *f = fopen("/proc/stat", "r");
    if (f == nullptr) return;
    char line[512];
    int count = 0;
    while (fgets(line, sizeof(line), f) != nullptr && count < kMaxCpu)
    {
        if (strncmp(line, "cpu", 3) != 0 || !std::isdigit((unsigned char)line[3])) continue;
        unsigned long long values[8] = {};
        const int got = sscanf(line, "cpu%*d %llu %llu %llu %llu %llu %llu %llu %llu",
                               &values[0], &values[1], &values[2], &values[3],
                               &values[4], &values[5], &values[6], &values[7]);
        if (got < 4) continue;
        unsigned long long total = 0;
        for (int i = 0; i < got; i++) total += values[i];
        const unsigned long long idle = values[3] + (got > 4 ? values[4] : 0);
        float usage = 0.0f;
        if (g_cpu_prev[count].valid && total > g_cpu_prev[count].total)
        {
            const unsigned long long dt = total - g_cpu_prev[count].total;
            const unsigned long long di = idle - g_cpu_prev[count].idle;
            if (dt > 0)
            {
                usage = (float)((dt - di) * 100.0 / (double)dt);
            }
        }
        g_cpu_prev[count].total = total;
        g_cpu_prev[count].idle = idle;
        g_cpu_prev[count].valid = true;
        out.cpu_usage[count] = usage > 100.0f ? 100.0f : usage;

        char path[128];
        long long value = 0;
        std::snprintf(path, sizeof(path), "/sys/devices/system/cpu/cpu%d/online", count);
        out.cpu_online[count] = (read_int_file(path, value) && value == 0) ? 0 : 1;
        std::snprintf(path, sizeof(path),
                      "/sys/devices/system/cpu/cpu%d/cpufreq/scaling_cur_freq", count);
        if (!read_int_file(path, value))
        {
            std::snprintf(path, sizeof(path),
                          "/sys/devices/system/cpu/cpu%d/cpufreq/cpuinfo_cur_freq", count);
        }
        out.cpu_freq_mhz[count] = (read_int_file(path, value) && value > 0)
                                      ? (unsigned)(value / 1000)
                                      : 0;
        count++;
    }
    fclose(f);
    out.cpu_count = count;
    float sum = 0.0f;
    for (int i = 0; i < count; i++) sum += out.cpu_usage[i];
    out.cpu_total = count > 0 ? sum / count : 0.0f;
}

void read_memory(ldesk_sysinfo_t &out)
{
    FILE *f = fopen("/proc/meminfo", "r");
    if (f == nullptr) return;
    char key[64];
    unsigned long long value = 0;
    char unit[16];
    unsigned long long swap_free = 0;
    while (fscanf(f, "%63s %llu %15s", key, &value, unit) == 3)
    {
        if (strcmp(key, "MemTotal:") == 0) out.mem_total_kb = value;
        else if (strcmp(key, "MemAvailable:") == 0) out.mem_available_kb = value;
        else if (strcmp(key, "Cached:") == 0) out.mem_cached_kb = value;
        else if (strcmp(key, "SwapTotal:") == 0) out.swap_total_kb = value;
        else if (strcmp(key, "SwapFree:") == 0) swap_free = value;
    }
    fclose(f);
    out.swap_used_kb = out.swap_total_kb > swap_free ? out.swap_total_kb - swap_free : 0;
}

void read_gpu(ldesk_sysinfo_t &out)
{
    DIR *dir = opendir("/sys/class/devfreq");
    if (dir == nullptr) return;
    struct dirent *entry = nullptr;
    while ((entry = readdir(dir)) != nullptr)
    {
        std::string name = entry->d_name;
        std::string lower = name;
        for (char &c : lower) c = (char)std::tolower((unsigned char)c);
        if (lower.find("gpu") == std::string::npos &&
            lower.find("mali") == std::string::npos)
        {
            continue;
        }
        const std::string base = "/sys/class/devfreq/" + name;
        long long freq = 0;
        if (read_int_file(base + "/cur_freq", freq) && freq > 0)
        {
            out.gpu_freq_mhz = (unsigned)(freq / 1000000);
        }
        const char *usage_files[] = {
            "/device/gpu_busy_percentage", "/gpu_busy_percentage",
            "/device/utilisation", "/utilisation", "/load",
        };
        for (const char *suffix : usage_files)
        {
            double value = 0.0;
            if (read_float_file(base + suffix, value))
            {
                if (value > 100.0 && value <= 1000.0)
                {
                    value /= 10.0;
                }
                if (value < 0.0) value = 0.0;
                if (value > 100.0) value = 100.0;
                out.gpu_usage = (float)value;
                out.gpu_valid = 1;
                break;
            }
        }
        break;
    }
    closedir(dir);
}

void read_npu(ldesk_sysinfo_t &out)
{
    std::string text;
    if (read_text("/sys/kernel/debug/rknpu/load", text, 512))
    {
        copy_str(out.npu_name, sizeof(out.npu_name), "RKNPU");
        const char *p = text.c_str();
        int count = 0;
        float sum = 0.0f;
        while ((p = strstr(p, "Core")) != nullptr && count < kMaxNpu)
        {
            int core = 0;
            float value = 0.0f;
            if (sscanf(p, "Core%d: %f", &core, &value) == 2)
            {
                out.npu_usage[count] = value;
                sum += value;
                count++;
            }
            p += 4;
        }
        if (count > 0)
        {
            out.npu_cores = count;
            out.npu_per_core = 1;
            out.npu_total = sum / count;
            out.npu_valid = 1;
        }
    }
    DIR *dir = opendir("/sys/class/devfreq");
    if (dir != nullptr)
    {
        struct dirent *entry = nullptr;
        while ((entry = readdir(dir)) != nullptr)
        {
            std::string name = entry->d_name;
            for (char &c : name) c = (char)std::tolower((unsigned char)c);
            if (name.find("rknpu") == std::string::npos &&
                name.find("npu") == std::string::npos)
            {
                continue;
            }
            long long freq = 0;
            if (read_int_file("/sys/class/devfreq/" + std::string(entry->d_name) + "/cur_freq", freq) &&
                freq > 0)
            {
                out.npu_freq_mhz = (unsigned)(freq / 1000000);
            }
            break;
        }
        closedir(dir);
    }
}

bool has_partition_flag(const std::string &base)
{
    FILE *f = fopen((base + "/partition").c_str(), "r");
    if (f == nullptr) return false;
    fclose(f);
    return true;
}

std::string read_trimmed(const std::string &path)
{
    std::string value;
    if (!read_text(path, value, 256)) return {};
    const size_t nul = value.find('\0');
    if (nul != std::string::npos) value.resize(nul);
    return trim(value);
}

void read_storage(ldesk_sysinfo_t &out)
{
    const std::vector<MountInfo> mounts = read_mounts();
    DIR *dir = opendir("/sys/class/block");
    if (dir == nullptr) return;

    struct Device
    {
        ldesk_storage_t info;
        int mount_rank;
    };
    std::vector<Device> devices;

    struct dirent *entry = nullptr;
    while ((entry = readdir(dir)) != nullptr)
    {
        const std::string name = entry->d_name;
        if (name == "." || name == "..") continue;
        if (name.compare(0, 4, "loop") == 0 || name.compare(0, 3, "ram") == 0 ||
            name.compare(0, 4, "zram") == 0 || name.compare(0, 2, "fd") == 0 ||
            name.compare(0, 2, "sr") == 0)
        {
            continue;
        }
        const std::string base = "/sys/class/block/" + name;
        std::string devno;
        if (!read_text(base + "/dev", devno, 32)) continue;
        devno = trim(devno);

        const MountInfo *mount = nullptr;
        for (const MountInfo &m : mounts)
        {
            if (m.devno == devno)
            {
                mount = &m;
                break;
            }
        }
        if (mount == nullptr && !has_partition_flag(base))
        {
            continue;
        }

        long long sectors = 0;
        read_int_file(base + "/size", sectors);
        if (sectors <= 0) continue;

        const std::string parent = parent_block(name);
        const std::string parent_base = "/sys/class/block/" + parent;
        std::string model = read_trimmed(parent_base + "/device/model");
        if (model.empty()) model = read_trimmed(parent_base + "/device/name");
        if (model.empty()) model = name;

        long long removable = 0;
        read_int_file(parent_base + "/removable", removable);

        std::string kind = "Disk";
        if (name.compare(0, 4, "nvme") == 0)
        {
            kind = "NVMe";
        }
        else if (name.compare(0, 6, "mmcblk") == 0)
        {
            kind = removable ? "SD" : "eMMC";
        }
        else if (name.compare(0, 2, "sd") == 0)
        {
            char resolved[PATH_MAX] = {};
            const std::string device_link = parent_base + "/device";
            if (realpath(device_link.c_str(), resolved) != nullptr &&
                strstr(resolved, "usb") != nullptr)
            {
                kind = "USB";
            }
            else
            {
                kind = "SATA";
            }
        }

        Device device = {};
        copy_str(device.info.kind, sizeof(device.info.kind), kind);
        copy_str(device.info.name, sizeof(device.info.name), model);
        copy_str(device.info.dev, sizeof(device.info.dev), "/dev/" + name);
        device.info.total_bytes = (uint64_t)sectors * 512ULL;
        device.info.removable = removable ? 1 : 0;
        device.mount_rank = mount == nullptr ? 3 : (mount->mount == "/" ? 0 : 1);
        if (mount != nullptr)
        {
            copy_str(device.info.mount, sizeof(device.info.mount), mount->mount);
            copy_str(device.info.fs, sizeof(device.info.fs), mount->fs);
            struct statvfs vfs = {};
            if (statvfs(mount->mount.c_str(), &vfs) == 0 && vfs.f_blocks > 0)
            {
                device.info.total_bytes = (uint64_t)vfs.f_blocks * vfs.f_frsize;
                const uint64_t free_bytes = (uint64_t)vfs.f_bfree * vfs.f_frsize;
                device.info.used_bytes = device.info.total_bytes > free_bytes
                                             ? device.info.total_bytes - free_bytes
                                             : 0;
                device.info.used_valid = 1;
            }
        }
        devices.push_back(device);
    }
    closedir(dir);

    std::sort(devices.begin(), devices.end(),
              [](const Device &a, const Device &b) {
                  if (a.mount_rank != b.mount_rank) return a.mount_rank < b.mount_rank;
                  const int kind = strcmp(a.info.kind, b.info.kind);
                  if (kind != 0) return kind < 0;
                  return strcmp(a.info.dev, b.info.dev) < 0;
              });

    out.storage_count = std::min((int)devices.size(), kMaxStorage);
    for (int i = 0; i < out.storage_count; i++)
    {
        out.storage[i] = devices[i].info;
    }
}

void read_platform(ldesk_sysinfo_t &out)
{
    const std::string soc = soc_from_compatible();
    copy_str(out.soc, sizeof(out.soc), soc.empty() ? "—" : soc);
    const std::string board = board_model();
    copy_str(out.board, sizeof(out.board), board.empty() ? "—" : board);
    copy_str(out.os, sizeof(out.os), os_pretty_name());

    struct utsname uts = {};
    if (uname(&uts) == 0)
    {
        copy_str(out.kernel, sizeof(out.kernel), uts.release);
        copy_str(out.arch, sizeof(out.arch), uts.machine);
    }
    else
    {
        copy_str(out.kernel, sizeof(out.kernel), "—");
        copy_str(out.arch, sizeof(out.arch), "—");
    }

    std::string uptime;
    if (read_text("/proc/uptime", uptime, 128))
    {
        out.uptime_s = (unsigned long)strtod(uptime.c_str(), nullptr);
    }
}

} /* namespace */

extern "C" ldesk_status_t ldesk_sysinfo_read(ldesk_sysinfo_t *out)
{
    if (out == nullptr) return LDESK_ERR_ARGUMENT;
    std::memset(out, 0, sizeof(*out));
    read_cpu(*out);
    read_memory(*out);
    read_gpu(*out);
    read_npu(*out);
    read_temps(*out);
    read_storage(*out);
    read_platform(*out);
    return LDESK_OK;
}
