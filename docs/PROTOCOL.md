# ldesk 控制面协议

> 版本:1 · 日期:2026-11-25
> 对应代码:`src/ipc/protocol.h`、`src/compositor/surface.h`

本文定义 Shell(`ldesk`)与每个 `ldesk-app-host` 之间的控制面。像素数据不在本协议里传输,只传 fd 和元数据。

## 1. 设计原则

- **定长、无隐式 padding**:所有结构尺寸由 `static_assert` 锁定。
- **消息有边界**:`SOCK_SEQPACKET` 保留消息边界,不需要流式拆包。
- **fd 独立传递**:`SCM_RIGHTS` 只用于 surface fd,不塞进 payload。
- **小端**:当前目标均为小端;跨端序需显式转换,不在 v1 范围。
- **版本显式**:协议版本与运行时 ABI 独立。
- **失败即关闭**:协议错误不尝试"猜",发 `Error` 后关闭连接。
- **单前台**:协议不提供窗口层级、焦点栈、多 surface 合成;一个连接一个应用。

## 2. 传输与分帧

| 项目 | 值 |
|---|---|
| 地址族 | `AF_UNIX` |
| 类型 | `SOCK_SEQPACKET` |
| 连接方式 | Shell `fork/exec` 时继承已连接的 socketpair,fd 号为 `3` |
| 环境变量 | `LDESK_CTRL_FD=3`、`LDESK_APP_ID=<id>`、`LDESK_APP_DIR=<dir>` |
| 单条消息 | `Header`(16B)+ payload(≤ 4096B) |
| 最大消息 | 4112B |

```text
┌────────────── Header (16B) ──────────────┬──────── payload ────────┐
│ type:u16 flags:u16 size:u32 seq:u32 rsv:u32 │  size 字节,定长结构 │
└───────────────────────────────────────────┴─────────────────────────┘
```

- `size` 是 payload 字节数,不含 Header;
- `seq` 由发送方递增;应答消息复用请求的 `seq`;
- `flags` 目前只有 `kFlagFd = 1<<0`;
- `reserved` 必须为 0,接收方应校验。

接收方必须检查:

1. `size` 与消息类型期望的 `sizeof(struct)` 完全一致;
2. `flags` 未定义位为 0;
3. `reserved == 0`;
4. 带 fd 的消息 fd 数量与 `flags` 一致。

任何一项失败 → `Error(BadMessage)` → 关闭。

## 3. fd 传递

`Surface` 消息通过 `sendmsg()` 的 `SCM_RIGHTS` 附带**恰好一个** fd:

- M4:`memfd_create("ldesk-surface", MFD_CLOEXEC)`;
- M6:可替换为 DMA-BUF fd,`Surface` 结构不变;
- 接收方 `mmap(PROT_READ|PROT_WRITE, MAP_SHARED)`,不得 `PROT_EXEC`;
- 接收方负责 `close()`;发送方在确认 `Ready` 后可关闭自己的副本;
- 多余 fd 一律关闭并报错。

socket fd 本身在 `exec` 时保留(清除 `FD_CLOEXEC`),其余 fd 默认 `CLOEXEC`。

## 4. 连接建立

```text
Shell                                      app-host
  │ socketpair(AF_UNIX, SOCK_SEQPACKET)         │
  │ fork()                                      │
  │ execve(ldesk-app-host, fd=3, app_id, dir)   │
  │────────────────────────────────────────────▶│
  │                                             │ 读取 env,校验 fd 3
  │◀──────────────── Hello ─────────────────────│
  │ 校验 protocol / runtime_abi / app_id / pid   │
  │──────────────── Welcome ────────────────────▶│
  │──────────────── Configure ──────────────────▶│
  │──────────────── Surface (memfd) ────────────▶│
  │                                             │ mmap + 校验布局
  │◀──────────────── Ready ─────────────────────│
  │──────────────── Resume ─────────────────────▶│
  │                                             │ dlopen + 建 UI
  │◀──────────────── Commit ────────────────────│
  │ 合成 + page flip                             │
  │──────────────── Release ────────────────────▶│
```

建立前 Shell 用 `SO_PEERCRED` 校验对端 uid 与子进程 pid,防止连接到非预期进程。

## 5. 握手

### Hello(app-host → Shell,80B)

| 字段 | 类型 | 说明 |
|---|---|---|
| `protocol` | u32 | 必须等于 `kProtocolVersion` |
| `runtime_abi` | u32 | 应用/宿主 ABI 主版本 |
| `pid` | u32 | app-host pid |
| `caps` | u32 | `RuntimeCaps` 位图 |
| `app_id[64]` | char | NUL 结尾,必须与启动参数一致 |

### Welcome(Shell → app-host,48B)

| 字段 | 类型 | 说明 |
|---|---|---|
| `protocol` | u32 | Shell 协议版本 |
| `runtime_abi` | u32 | Shell 运行时 ABI |
| `session` | u32 | 本次连接唯一 id,后续消息必须匹配 |
| `caps` | u32 | Shell 接受的能力子集 |
| `runtime_version[32]` | char | 运行时版本字符串 |

不兼容时 Shell 发送 `Error(BadVersion)` 并关闭,不进入后续状态。

### 能力位

| 位 | 名称 | 含义 |
|---|---|---|
| 0 | `kCapDamage` | 支持 damage 矩形;否则按全屏 |
| 1 | `kCapRgb565` | 支持 RGB565 surface |
| 2 | `kCapDmaBuf` | 支持 DMA-BUF(预留) |
| 3 | `kCapResize` | 支持运行时 resize |
| 4 | `kCapSuspend` | 支持挂起/恢复 |

能力取双方交集;未协商的能力不得使用。

## 6. 消息参考

所有结构定义见 `src/ipc/protocol.h`。下表只列语义。

| 类型 | 值 | 方向 | payload | 尺寸 |
|---|---|---|---|---|
| `Hello` | 1 | host → shell | `Hello` | 80 |
| `Welcome` | 2 | shell → host | `Welcome` | 48 |
| `Configure` | 3 | shell → host | `Configure` | 36 |
| `Surface` | 4 | shell → host | `Surface` + fd | 40 |
| `Ready` | 5 | host → shell | `Ready` | 8 |
| `Commit` | 6 | host → shell | `Commit` | 144 |
| `Release` | 7 | shell → host | `Release` | 12 |
| `Input` | 8 | shell → host | `InputEvent` | 24 |
| `Suspend` | 9 | shell → host | `Suspend` | 8 |
| `Resume` | 10 | shell → host | `Resume` | 4 |
| `Terminate` | 11 | shell → host | `Terminate` | 8 |
| `Error` | 12 | 双向 | `Error` | 136 |
| `Ping` | 13 | 双向 | `Ping` | 4 |
| `Pong` | 14 | 双向 | `Ping` | 4 |

### Configure(36B)

| 字段 | 类型 | 说明 |
|---|---|---|
| `session` | u32 | 会话 id |
| `surface_width` | u32 | 物理 surface 宽 |
| `surface_height` | u32 | 物理 surface 高 |
| `content_width` | u32 | 应用逻辑宽 |
| `content_height` | u32 | 应用逻辑高 |
| `format` | u32 | `PixelFormat`:1=XRGB8888,2=ARGB8888,3=RGB565 |
| `stride` | u32 | 行字节数,0 表示按 64B 对齐计算 |
| `dpi` | u32 | 逻辑 DPI,0 表示未知 |
| `rotation` | u8 | 0/90/180/270,用户视角顺时针 |
| `rotate_mode` | u8 | `RotateMode`:0=None,1=Client,2=Compositor |
| `slots` | u8 | 1 或 2 |
| `reserved` | u8 | 0 |

尺寸关系:

- `rotate_mode=None`:`surface_* == content_*`;
- `rotate_mode=Compositor`:`surface_* == content_*`,Shell 扫描时旋转;
- `rotate_mode=Client`:90/270 时 `surface_width == content_height`、`surface_height == content_width`;0/180 时相等。

### Surface(40B)+ fd

| 字段 | 类型 | 说明 |
|---|---|---|
| `session` | u32 | 会话 id |
| `slots` | u32 | 槽数,与 Configure 一致 |
| `stride` | u32 | 实际行字节数 |
| `format` | u32 | 与 Configure 一致 |
| `slot_size` | u64 | `stride * surface_height` |
| `total_size` | u64 | `slot_size * slots` |
| `reserved` | u32 | 0 |
| `reserved2` | u32 | 0 |

校验规则(接收方必须执行):

- `slots ∈ {1,2}`,与 Configure 一致;
- `stride >= width * bpp`,且按 64B 对齐(发送方保证);
- `slot_size == stride * height`;
- `total_size == slot_size * slots`,无 64 位溢出;
- `total_size <= 256MB`(防御性上限);
- fd 为共享内存类对象,`fstat` 大小 ≥ `total_size`。

### Commit(144B)

| 字段 | 类型 | 说明 |
|---|---|---|
| `session` | u32 | 会话 id |
| `slot` | u32 | 本次写入的槽号,`< slots` |
| `frame` | u32 | 递增帧号 |
| `damage_count` | u32 | 0 = 全屏;1..8 = 有效矩形数 |
| `damage[8]` | `Rect[8]` | surface 像素坐标,未使用项忽略 |

`Rect = { int32 x, y, w, h }`。Shell 必须把矩形裁剪到 surface 范围内;非法/空矩形忽略。`damage_count=0` 表示整帧脏。

### Release(12B)

| 字段 | 类型 | 说明 |
|---|---|---|
| `session` | u32 | 会话 id |
| `slot` | u32 | 已消费的槽号 |
| `frame` | u32 | 对应的帧号 |

每个 `Commit` 必须对应一个 `Release`(即使 Shell 丢弃该帧)。应用在收到 `Release` 前不得改写该槽。

### InputEvent(24B)

| 字段 | 类型 | 说明 |
|---|---|---|
| `kind` | u16 | `InputKind` |
| `code` | u16 | 按键/按钮码、触摸 slot |
| `x`, `y` | i32 | 应用逻辑坐标 |
| `value` | i32 | 轴增量、修饰键掩码、触摸 tracking id |
| `time_ms` | u32 | 单调时钟毫秒 |
| `pressed` | u8 | 0/1 |
| `reserved[3]` | u8 | 0 |

`kind` 语义:

| kind | 值 | code | value |
|---|---|---|---|
| `PointerMotion` | 1 | 0 | 0 |
| `PointerButton` | 2 | evdev `BTN_*` | 0 |
| `PointerAxis` | 3 | `REL_X/REL_Y/REL_WHEEL` | 增量 |
| `Key` | 4 | evdev keycode | 修饰键掩码(bit0 Shift,1 Ctrl,2 Alt,3 Meta) |
| `Touch` | 5 | slot | tracking id |
| `Focus` | 6 | 1=in,0=out | 0 |

触摸按下与移动都发 `pressed=1`,抬起发 `pressed=0`。坐标超出内容区时 Shell 不转发。

### Suspend / Resume / Terminate

```c
struct Suspend  { uint32_t session; uint32_t reason; };  /* reason: 1=后台,2=内存压力,3=息屏 */
struct Resume   { uint32_t session; };
struct Terminate{ uint32_t session; uint32_t reason; };  /* 0=用户,1=关机,2=崩溃,3=升级 */
```

### Error(136B)

```c
struct Error {
    uint32_t session;
    int32_t  code;                 /* ErrorCode */
    char     message[128];         /* NUL 结尾,可截断 */
};
```

| code | 名称 | 场景 |
|---|---|---|
| 1 | `BadVersion` | 协议/ABI 不兼容 |
| 2 | `BadMessage` | 尺寸、字段、fd 非法 |
| 3 | `BadState` | 当前状态不允许该消息 |
| 4 | `UnsupportedFormat` | 格式不支持 |
| 5 | `SurfaceFailed` | mmap/fd 失败 |
| 6 | `Timeout` | 对端超时 |
| 7 | `Internal` | 其他 |

## 7. Surface 与帧模型

### 布局

```text
total_size = slot_size * slots
slot_size  = stride * surface_height
slot n 起始偏移 = n * slot_size
像素 (x,y) 偏移 = y * stride + x * bpp
```

格式:

| 格式 | bpp | 内存字节序(小端) |
|---|---|---|
| XRGB8888 | 4 | B,G,R,X;alpha 忽略 |
| ARGB8888 | 4 | B,G,R,A;alpha 预乘 |
| RGB565 | 2 | 低字节在前 |

### 槽规则

- `slots=1`:应用写唯一槽 → `Commit` → 等 `Release` → 才能写下一帧。
- `slots=2`:应用在已释放的槽中选一个写;另一个可能正在被扫描。
- 应用不得写未释放的槽;Shell 不得在 `Commit` 前读取。
- 首帧前两个槽都视为已释放。

### 推荐渲染循环(app-host)

```text
wait:
  slot = 取一个已释放槽
  lv_timer_handler() 渲染到该槽
  send Commit(slot, damage)
  if 单槽: 等 Release
```

Shell 侧:

```text
on Commit:
  记录 pending = {slot, frame, damage}
  if 当前无帧在扫描:
      合成 pending → page flip
on page flip done:
      send Release(pending.slot)
```

## 8. Resize

屏幕模式变化、任务栏高度变化、软键盘弹出都走同一流程:

```text
Shell                                      app-host
  │──── Configure(新尺寸/格式/旋转) ──────────▶│
  │──── Surface(新 memfd) ────────────────────▶│
  │                                             │ 分配/映射新缓冲
  │◀──────────────── Ready ─────────────────────│
  │  切换显示到新 surface,关闭旧 fd              │
  │──── Resume ────────────────────────────────▶│
  │◀──────────────── Commit ────────────────────│
```

- 新 `Ready` 之前,Shell 继续显示旧 surface;
- 新 `Ready` 之后,旧 surface 的 `Commit` 丢弃但必须 `Release`;
- 应用收到 `Configure` 后应停止向旧槽提交新帧;
- 帧号跨 resize 继续递增;
- 应用必须在 `LV_EVENT_RESOLUTION_CHANGED` 中重排布局。

## 9. 输入与坐标

- 坐标统一为**应用逻辑坐标**(content rect),原点左上;
- `Client` 旋转模式下由 Shell 做逆变换;
- 坐标越界、非前台、启动未完成时不转发;
- 键盘事件只发给前台应用;切后台前发 `Focus(out)`;
- Shell UI(任务栏/启动器)消费的事件不转发。

旋转逆变换(物理 `px,py` → 逻辑 `lx,ly`,surface 宽 `W`,高 `H`):

| rotation | 变换 |
|---|---|
| 0 | `lx=px, ly=py` |
| 90 | `lx=py, ly=W-1-px` |
| 180 | `lx=W-1-px, ly=H-1-py` |
| 270 | `lx=H-1-py, ly=px` |

(90/270 时 `W/H` 为物理 surface 宽高,逻辑宽高互换。)

## 10. 生命周期与状态机

app-host 状态:

```text
CONNECTED ──Hello/Welcome──▶ HANDSHAKE
HANDSHAKE ──Configure+Surface──▶ MAPPING
MAPPING ──Ready──▶ IDLE
IDLE ──Resume──▶ RUNNING
RUNNING ──Suspend──▶ IDLE
RUNNING/IDLE ──Terminate──▶ STOPPING
任意状态 ──Error/EOF──▶ CLOSED
```

规则:

- `Hello` 之前只接受 `Error`/`Ping`;
- `Welcome` 之前不接受 `Configure`;
- `Ready` 之前不接受 `Commit`/`Input`(Input 可丢弃);
- `Suspend` 后停止渲染,但保持 surface 映射;
- `Terminate` 后不再发送 `Commit`;
- Shell 关闭 socket 时 app-host 必须退出,不得成为孤儿继续渲染。

## 11. 超时与崩溃

| 场景 | 超时 | 处理 |
|---|---|---|
| 握手 `Hello` | 5s | 杀进程 |
| `Surface` 后 `Ready` | 5s | 杀进程 |
| `Terminate` 优雅退出 | 1s | `SIGTERM` |
| `SIGTERM` 后 | 1s | `SIGKILL` |
| 空闲 Ping | 5s 间隔,3 次无 `Pong` | 判定无响应并杀进程 |
| 应用启动(`ldesk_app_main`) | 10s | 判定失败并杀进程 |

崩溃检测:

- Shell 侧 `poll()` 收到 `POLLHUP/POLLERR` 或 `read()==0` → 进程退出;
- `SIGCHLD` 回收,记录退出码/信号;
- 释放该应用所有槽与 fd;
- 若崩溃时在前台,Shell 回退到启动器/空桌面;
- 重启策略:默认不自动重启;可配置一次/指数退避,避免崩溃循环。

## 12. 版本兼容

- `kProtocolVersion` 变更:结构、字段语义、状态机不兼容时递增;
- 接收方发现版本不同 → `Error(BadVersion)` → 关闭;
- 新增可选能力用 `caps` 位,不新增消息类型;
- 新增消息类型必须递增协议版本(v1 不接受未知类型);
- `runtime_abi` 管应用 `.so` 与 app-host 的兼容,与协议版本独立;
- 结构尺寸变化必须同时改 `static_assert` 与本文档。

## 13. 安全校验清单

Shell 侧:

- [ ] `SO_PEERCRED` uid/pid 匹配
- [ ] `Hello.app_id` 与启动参数一致
- [ ] `protocol`/`runtime_abi` 匹配
- [ ] `Configure` 尺寸在设备上限内(建议 ≤ 16384)
- [ ] `Commit.slot < slots`,`frame` 单调
- [ ] damage 裁剪到 surface
- [ ] 每个 `Commit` 只 `Release` 一次
- [ ] 收到 fd 后校验类型/大小,失败立即关闭

app-host 侧:

- [ ] 只信任 `LDESK_CTRL_FD`,不打开其他 socket
- [ ] `Surface` 的 `total_size` 与 `fstat` 一致
- [ ] `mmap` 不带 `PROT_EXEC`
- [ ] 不把 surface 内容当代码/路径
- [ ] 退出时关闭所有 fd

## 14. 未来扩展

- **DMA-BUF**:`Surface` 增加格式修饰符(module/offset),通过 `DMA_BUF_IOCTL` 获取布局;协议版本递增。
- **多 surface/多窗口**:当前明确不支持;若未来引入,需要 z-order、焦点栈、输入抓取,协议会大改。
- **共享内存池**:多应用复用同一 memfd,减少 fd 数量;M6 评估。
- **压缩/差分帧**:仅在有带宽瓶颈时考虑;不作为默认路径。
