/**
 * @file    protocol.h
 * @brief   Shell 与 ldesk-app-host 之间的控制面协议
 * @note    传输:AF_UNIX + SOCK_SEQPACKET,消息 = Header + 定长 payload;
 *          fd(memfd/DMA-BUF)通过 SCM_RIGHTS 随消息传递,不放进 payload。
 *          所有字段小端、定长、无隐式 padding;改动需递增 kProtocolVersion。
 * @version 0.3.0
 * @date    2026-11-25
 */
#ifndef LDESK_IPC_PROTOCOL_H
#define LDESK_IPC_PROTOCOL_H

#include <ldesk/compositor/surface.h>

#include <cstddef>
#include <cstdint>

namespace ldesk
{
namespace ipc
{

inline constexpr uint32_t kProtocolVersion = 1; ///< 控制面协议版本
inline constexpr uint32_t kMaxPayload = 4096;   ///< 单条消息 payload 上限
inline constexpr uint32_t kMaxDamageRects = 8;  ///< 单帧最大 damage 矩形数
inline constexpr uint32_t kMaxSlots = 2;        ///< surface 最多双缓冲
inline constexpr size_t kAppIdMax = 64;         ///< 应用 id 字段长度(含 '\0')
inline constexpr size_t kRuntimeVersionMax = 32;///< 运行时版本字段长度
inline constexpr size_t kErrorMessageMax = 128; ///< 错误消息字段长度

/**
 * @brief 消息类型
 */
enum class MsgType : uint16_t
{
    Hello     = 1,  ///< app-host → shell:声明版本/ABI/能力
    Welcome   = 2,  ///< shell → app-host:分配 session,确认能力
    Configure = 3,  ///< shell → app-host:内容尺寸/格式/旋转/槽数(启动与 resize 共用)
    Surface   = 4,  ///< shell → app-host:附带 memfd,描述槽布局
    Ready     = 5,  ///< app-host → shell:surface 已映射,可以显示
    Commit    = 6,  ///< app-host → shell:一帧写入完成 + damage
    Release   = 7,  ///< shell → app-host:槽已消费,可复用
    Input     = 8,  ///< shell → app-host:归一化输入事件
    Suspend   = 9,  ///< shell → app-host:进入后台/停止渲染
    Resume    = 10, ///< shell → app-host:恢复前台渲染
    Terminate = 11, ///< shell → app-host:正常退出
    Error     = 12, ///< 双向:协议或运行时错误
    Ping      = 13, ///< 双向:保活/延迟测量
    Pong      = 14, ///< 双向:Ping 应答
};

/**
 * @brief Header 标志位
 */
enum HeaderFlags : uint16_t
{
    kFlagFd = 1U << 0, ///< 消息附带一个 fd(SCM_RIGHTS)
};

/**
 * @brief 运行时能力位
 */
enum RuntimeCaps : uint32_t
{
    kCapDamage = 1U << 0,  ///< 支持 damage 矩形(否则按全屏处理)
    kCapRgb565 = 1U << 1,  ///< 支持 RGB565 surface
    kCapDmaBuf = 1U << 2,  ///< 支持 DMA-BUF surface(预留)
    kCapResize = 1U << 3,  ///< 支持运行时 resize
    kCapSuspend = 1U << 4, ///< 支持挂起/恢复
};

/**
 * @brief 错误码
 */
enum class ErrorCode : int32_t
{
    BadVersion         = 1,
    BadMessage         = 2,
    BadState           = 3,
    UnsupportedFormat  = 4,
    SurfaceFailed      = 5,
    Timeout            = 6,
    Internal           = 7,
};

/**
 * @brief Suspend 原因
 */
enum class SuspendReason : uint32_t
{
    Background     = 1, ///< 应用切到后台
    MemoryPressure = 2, ///< 内存压力,Shell 要求释放缓存
    DisplayOff     = 3, ///< 屏幕关闭
};

/**
 * @brief Terminate 原因
 */
enum class TerminateReason : uint32_t
{
    UserRequest = 0,
    Shutdown    = 1,
    Crash       = 2,
    Upgrade     = 3,
};

/**
 * @brief 消息头,所有消息共用
 */
struct Header
{
    uint16_t type;     ///< MsgType
    uint16_t flags;    ///< HeaderFlags
    uint32_t size;     ///< payload 字节数(不含 Header)
    uint32_t seq;      ///< 发送方递增序号,用于匹配应答
    uint32_t reserved; ///< 必须为 0
};

/**
 * @brief 握手:app-host 声明自身信息
 */
struct Hello
{
    uint32_t protocol;    ///< kProtocolVersion
    uint32_t runtime_abi; ///< 应用/宿主运行时 ABI 主版本
    uint32_t pid;         ///< app-host pid,便于 Shell 关联与日志
    uint32_t caps;        ///< RuntimeCaps 位图
    char app_id[kAppIdMax]; ///< 应用 id,Shell 校验与启动参数一致
};

/**
 * @brief 握手应答:Shell 分配 session 并给出最终能力
 */
struct Welcome
{
    uint32_t protocol;
    uint32_t runtime_abi;
    uint32_t session; ///< 本次连接唯一 id
    uint32_t caps;    ///< Shell 接受的能力子集
    char runtime_version[kRuntimeVersionMax]; ///< 运行时版本字符串
};

/**
 * @brief 配置 surface 与逻辑内容区(启动时发送,resize 时重发)
 */
struct Configure
{
    uint32_t session;
    uint32_t surface_width;  ///< 物理 surface 宽
    uint32_t surface_height; ///< 物理 surface 高
    uint32_t content_width;  ///< 应用逻辑宽(旋转前)
    uint32_t content_height; ///< 应用逻辑高(旋转前)
    uint32_t format;         ///< PixelFormat 数值
    uint32_t stride;         ///< 行字节数,0 表示由 app-host 按对齐规则计算
    uint32_t dpi;            ///< 逻辑 DPI,0 表示未知
    uint8_t rotation;        ///< 0/90/180/270,用户视角顺时针
    uint8_t rotate_mode;     ///< RotateMode 数值
    uint8_t slots;           ///< 1 或 2
    uint8_t reserved;        ///< 必须为 0
};

/**
 * @brief surface 内存描述;fd 通过 SCM_RIGHTS 附带
 */
struct Surface
{
    uint32_t session;
    uint32_t slots;
    uint32_t stride;
    uint32_t format;
    uint64_t slot_size;  ///< 单槽字节数
    uint64_t total_size; ///< mmap 总长度
    uint32_t reserved;
    uint32_t reserved2;
};

/**
 * @brief surface 已映射完成
 */
struct Ready
{
    uint32_t session;
    uint32_t caps;
};

/**
 * @brief 脏矩形
 */
struct Rect
{
    int32_t x;
    int32_t y;
    int32_t w;
    int32_t h;
};

/**
 * @brief 提交一帧
 */
struct Commit
{
    uint32_t session;
    uint32_t slot;         ///< 本次写入的槽号
    uint32_t frame;        ///< 递增帧号
    uint32_t damage_count; ///< 0 表示全屏;否则为有效矩形数
    Rect damage[kMaxDamageRects];
};

/**
 * @brief 释放槽,app-host 收到后才能复用该槽
 */
struct Release
{
    uint32_t session;
    uint32_t slot;
    uint32_t frame;
};

/**
 * @brief 输入事件类型
 */
enum class InputKind : uint16_t
{
    PointerMotion = 1,
    PointerButton = 2,
    PointerAxis   = 3,
    Key           = 4,
    Touch         = 5,
    Focus         = 6,
};

/**
 * @brief 归一化输入事件
 * @note  x/y 已转换为应用逻辑坐标;code 为 evdev key/btn 码或触摸 slot;
 *        value 为轴增量/滚轮步数;Focus 的 code 1=获得焦点,0=失去焦点
 */
struct InputEvent
{
    uint16_t kind;    ///< InputKind
    uint16_t code;
    int32_t x;
    int32_t y;
    int32_t value;
    uint32_t time_ms;
    uint8_t pressed;
    uint8_t reserved[3];
};

/**
 * @brief 挂起应用
 */
struct Suspend
{
    uint32_t session;
    uint32_t reason; ///< SuspendReason
};

/**
 * @brief 恢复应用
 */
struct Resume
{
    uint32_t session;
};

/**
 * @brief 请求退出
 */
struct Terminate
{
    uint32_t session;
    uint32_t reason; ///< TerminateReason
};

/**
 * @brief 错误通知
 */
struct Error
{
    uint32_t session;
    int32_t code; ///< ErrorCode
    char message[kErrorMessageMax];
};

/**
 * @brief Ping/Pong 载荷
 */
struct Ping
{
    uint32_t cookie;
};

/* 布局锁定:协议结构一旦发布,尺寸与字段顺序不可变 */
static_assert(sizeof(Header) == 16, "Header must be 16 bytes");
static_assert(sizeof(Hello) == 80, "Hello must be 80 bytes");
static_assert(sizeof(Welcome) == 48, "Welcome must be 48 bytes");
static_assert(sizeof(Configure) == 36, "Configure must be 36 bytes");
static_assert(sizeof(Surface) == 40, "Surface must be 40 bytes");
static_assert(sizeof(Ready) == 8, "Ready must be 8 bytes");
static_assert(sizeof(Rect) == 16, "Rect must be 16 bytes");
static_assert(sizeof(Commit) == 144, "Commit must be 144 bytes");
static_assert(sizeof(Release) == 12, "Release must be 12 bytes");
static_assert(sizeof(InputEvent) == 24, "InputEvent must be 24 bytes");
static_assert(sizeof(Suspend) == 8, "Suspend must be 8 bytes");
static_assert(sizeof(Resume) == 4, "Resume must be 4 bytes");
static_assert(sizeof(Terminate) == 8, "Terminate must be 8 bytes");
static_assert(sizeof(Error) == 136, "Error must be 136 bytes");
static_assert(sizeof(Ping) == 4, "Ping must be 4 bytes");

inline constexpr size_t kMaxMessageSize = sizeof(Header) + kMaxPayload;

} /* namespace ipc */
} /* namespace ldesk */

#endif /* LDESK_IPC_PROTOCOL_H */
