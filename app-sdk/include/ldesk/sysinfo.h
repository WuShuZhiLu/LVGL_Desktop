/**
 * @file    sysinfo.h
 * @brief   只读系统能力快照:CPU/GPU/NPU、热区、内存、存储、OS/SoC
 * @note    所有字段都是"能读到才有值";valid 为 0 时 UI 显示 —。
 *          不假设核心数、热区数、存储设备数或 SoC 型号。
 */
#ifndef LDESK_SYSINFO_H
#define LDESK_SYSINFO_H

#include <stdint.h>
#include <ldesk/status.h>

#ifdef __cplusplus
extern "C" {
#endif

#define LDESK_SYSINFO_MAX_CPU     16
#define LDESK_SYSINFO_MAX_NPU      4
#define LDESK_SYSINFO_MAX_TEMP    16
#define LDESK_SYSINFO_MAX_STORAGE  8

typedef struct ldesk_temp_zone
{
    char name[32];
    int  temp_c;
    int  limit_c;   /* 0 = unknown */
} ldesk_temp_zone_t;

typedef struct ldesk_storage
{
    char     kind[8];       /* NVMe / SD / eMMC / USB / SATA / Disk */
    char     name[64];      /* model, or device name */
    char     dev[64];       /* /dev/nvme0n1p2 */
    char     mount[128];    /* empty = unmounted */
    char     fs[16];
    uint64_t total_bytes;
    uint64_t used_bytes;
    int      used_valid;    /* 0 = statvfs unavailable */
    int      removable;
} ldesk_storage_t;

typedef struct ldesk_sysinfo
{
    /* CPU: /proc/stat deltas + cpufreq */
    int      cpu_count;
    float    cpu_usage[LDESK_SYSINFO_MAX_CPU];
    int      cpu_online[LDESK_SYSINFO_MAX_CPU];
    unsigned cpu_freq_mhz[LDESK_SYSINFO_MAX_CPU];
    float    cpu_total;

    /* GPU: total only unless a driver exposes per-core (not standard) */
    int      gpu_valid;
    float    gpu_usage;
    unsigned gpu_freq_mhz;
    char     gpu_name[64];

    /* NPU: rknpu debugfs may expose per-core */
    int      npu_valid;
    int      npu_per_core;
    int      npu_cores;
    float    npu_usage[LDESK_SYSINFO_MAX_NPU];
    float    npu_total;
    unsigned npu_freq_mhz;
    char     npu_name[64];

    /* Thermal zones: only actual /sys/class/thermal entries */
    int      temp_count;
    ldesk_temp_zone_t temps[LDESK_SYSINFO_MAX_TEMP];

    /* Memory: /proc/meminfo, values in kB */
    uint64_t mem_total_kb;
    uint64_t mem_available_kb;
    uint64_t mem_cached_kb;
    uint64_t swap_total_kb;
    uint64_t swap_used_kb;

    /* Block devices: /sys/class/block + mountinfo + statvfs */
    int      storage_count;
    ldesk_storage_t storage[LDESK_SYSINFO_MAX_STORAGE];

    /* Platform */
    char     soc[64];
    char     board[64];
    char     os[128];
    char     kernel[64];
    char     arch[32];
    unsigned long uptime_s;
} ldesk_sysinfo_t;

/**
 * @brief 读取一份快照;LDESK_OK 表示已填充,读不到的字段保持 0/空
 * @note  第一次调用 CPU 使用率为 0(没有前一次采样);之后按调用间隔计算
 */
ldesk_status_t ldesk_sysinfo_read(ldesk_sysinfo_t *out);

#ifdef __cplusplus
}
#endif

#endif /* LDESK_SYSINFO_H */
