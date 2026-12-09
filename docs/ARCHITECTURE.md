# ldesk 架构设计

> 版本:0.3(draft) · 日期:2026-11-25
> 状态:M3 进行中。本文描述目标架构与当前落地边界,未完成部分明确标注里程碑。

## 1. 定位

ldesk 是一个**可移植的轻量级多进程嵌入式桌面/应用平台**,不是某块开发板的演示程序。

它由两部分组成:

- **Shell**:拥有显示、输入、合成、任务栏/启动器、应用生命周期和包管理;
- **app-host**:每个应用一个进程,自带 LVGL 实例,渲染到共享 surface。

核心目标:

| 目标 | 含义 |
|---|---|
| 设备无关 | 只依赖 Linux DRM/KMS + evdev;CPU 路径永远可用 |
| 分辨率无关 | 模式、旋转、DPI、像素格式运行时协商,不写死 480x800 |
| 崩溃隔离 | 应用段错误/死循环不拖垮 Shell,可被回收重启 |
| 安全边界 | 应用默认拿不到 DRM、输入设备、任意文件系统 |
| 独立升级 | 应用按包安装、原子升级、可回滚,不重刷系统 |
| 低占用 | 双核 A7 / 512MB 仍可运行;启动快 |
| 开放 | LVGL、DRM/KMS、evdev、memfd、DMA-BUF 等开源组件 |

### 非目标

- **不做多窗口/浮动窗口/窗口管理器**。只有一个前台应用 + 任务栏/启动器。
- **不以完整 Wayland/Weston 为核心**。未来可作为可选后端,但不是构建前提。
- **不绑定具体板卡**。当前只在 RK3588S / DSI 480x800 上验证,其他设备等真机适配时再补。
- **不要求 GPU/EGL**。有则用,没有走 CPU。
- **不做通用 Linux 桌面应用兼容**。应用通过 ldesk SDK(LVGL)构建。
- **M3 不做应用商店/网络分发**。包管理先解决本地安装、升级、回滚。

## 2. 总体结构

```text
┌──────────────────────────── ldesk Shell (单进程) ────────────────────────────┐
│                                                                              │
│  display backend        input backend        compositor        shell UI      │
│  DRM/KMS, page flip     evdev/libinput       CPU/plane/RGA     LVGL 任务栏    │
│        │                     │                    ▲                │         │
│        └──────────────┬──────┴────────────────────┘                │         │
│                       │                                            │         │
│                 app registry ── package manager ── session/lifecycle          │
│                       │                                            │         │
└───────────────────────┼────────────────────────────────────────────┼─────────┘
                        │ control: AF_UNIX SOCK_SEQPACKET + SCM_RIGHTS│
                        │ pixels : memfd (M4) → DMA-BUF (M6)         │
        ┌───────────────┴────────────────┐              ┌────────────┴─────────┐
        │ ldesk-app-host (app A)         │              │ ldesk-app-host (B)   │
        │  LVGL 9 + libA.so              │              │  LVGL 9 + libB.so    │
        │  render → shared surface       │              │  (后台挂起)           │
        └────────────────────────────────┘              └──────────────────────┘
```

两条数据通路严格分开:

- **控制面**:定长消息、Unix domain `SOCK_SEQPACKET`、`SCM_RIGHTS` 传 fd。见 [PROTOCOL.md](PROTOCOL.md)。
- **像素面**:`memfd` 共享内存(M4),后续可换 DMA-BUF(M6)。不走 NNG/WebSocket/TCP。

Shell 的 LVGL 只负责自己的 UI(任务栏、启动器、通知);应用 UI 在 app-host 里,由 Shell 合成。两者不共享 LVGL 全局状态。

## 3. 进程模型

### 3.1 进程与权限

| 进程 | 数量 | 职责 | 特权 |
|---|---|---|---|
| `ldesk` | 1 | DRM/KMS、输入、合成、Shell UI、应用/包管理 | 可访问 `/dev/dri/*`、`/dev/input/*` |
| `ldesk-app-host` | 每应用 1 个 | 加载 `.so`、跑 LVGL、渲染 surface、上报 damage | 只有控制 socket + surface fd,默认无设备节点 |
| `ldesk-pkg`(M5) | 按需 | 安装/升级/回滚/签名校验 | 受策略约束,可独立于 Shell 运行 |

### 3.2 应用状态

```text
                  spawn + handshake
   [Stopped] ───────────────────────▶ [Starting]
       ▲                                  │ Ready
       │                                  ▼
       │                            [Background] ◀──┐
       │                                  │ Resume  │ Suspend
       │                                  ▼         │
       │                             [Foreground] ──┘
       │                                  │
       └──────── Terminate / Crash ◀──────┘
```

- 同一时刻只有一个 **Foreground** 应用,拥有输入焦点和可见 surface。
- 后台应用默认 **Suspend**:停止渲染循环,保留内存和状态;恢复时重绘。
- 低内存设备可配置为 **Kill**:切后台即退出进程,恢复时冷启动。策略在 M5 按设备 profile 落地。
- 应用崩溃由 Shell 的 `SIGCHLD`/socket EOF 发现,只影响该应用;是否自动重启由策略决定(默认不无限重启)。

### 3.3 为什么是"每应用一进程"

- **隔离**:野指针、死循环、LVGL 全局状态污染只影响自身。
- **安全**:不把 DRM/input fd 交给应用,应用无法窥探其他应用输入或直接扫屏。
- **升级**:运行中的旧进程持有旧文件,新版本落盘后下次启动生效。
- **代价**:每进程一份 LVGL 代码/堆;因此只允许一个前台应用,后台按策略挂起或杀掉。

### 3.4 进程内运行时(M3 兼容)

M3 保留 `InProcessRuntime`:`dlopen` + 共享 Shell 的 LVGL。它只用于:

- 开发调试;
- 没有 app-host 的极简构建;
- 迁移期验证应用 ABI。

它**没有崩溃隔离**,不能作为第三方应用的最终运行方式。`AppManager` 通过 `IAppRuntime` 抽象,后续接入 `ProcessRuntime` 时 Shell 接口不变。

## 4. 模块边界

### 4.1 目录

```text
src/
  core/         配置、日志、版本
  display/      显示后端接口 + DRM/KMS 实现
  input/        evdev/libinput 归一化(M3)
  compositor/   surface 描述、damage、合成(M4)
  accel/        CPU/RGA/DMA2D/DRM plane/GPU 后端(M6)
  app/          应用注册表、运行时抽象、生命周期
  ipc/          控制面协议、socket、fd 传递(M4)
  runtime/      ldesk-app-host 与 LVGL surface/input 适配(M4)
  shell/        任务栏、启动器、AppView
app-sdk/        应用 SDK 头文件与 CMake 包
apps/           示例/内置应用
conf/           默认配置、设备 profile、面板 profile
docs/           架构、协议、打包、设备、移植文档
tests/          纯逻辑单元测试
```

依赖方向:

```text
app-sdk  ◀── apps
   ▲
   │ (ABI)
shell ──▶ app ──▶ ipc ──▶ compositor
  │        │
  └────────┴──▶ display / input / accel
runtime(app-host) ──▶ ipc + compositor + app-sdk
```

规则:

- `app-sdk` 不依赖 ldesk 内部头文件,只依赖 LVGL;
- `apps/` 只能包含 `app-sdk` 与 LVGL;
- `ipc/` 不依赖 Shell 具体实现;
- 加速器通过接口注入,应用永远看不到。

### 4.2 当前落地状态

| 模块 | 状态 |
|---|---|
| `core/conf` | 已有;支持 include、auto、设备/面板 profile |
| `display/drm` | 已有;双 dumb buffer + page flip,失败回退 `SetCrtc`;需要显式 libdrm |
| `display/fbdev` | 已有:`/dev/fb0` + pan 双缓冲/单缓冲,无 libdrm 依赖 |
| `app/` | 已有注册表 + `IAppRuntime` + `InProcessRuntime` |
| `ipc/protocol` | 仅设计稿(见 PROTOCOL.md),代码未实现,属 M4 |
| `compositor/surface` | 已有格式/stride/槽布局计算 |
| `input/` | 已有:evdev 后端 + 归一化事件队列 + LVGL indev;旋转由 LVGL 处理 |
| `compositor/surface` | 已有格式/stride/槽布局计算 |
| `runtime/` | M4:ldesk-app-host |

## 5. 显示与合成

### 5.1 显示后端

`IBackend` 负责打开设备、选择模式、创建 framebuffer、提供 flush。两个实现:

- **DRM/KMS**(`src/display/drm/`):需要显式提供 libdrm;支持 page flip、connector/mode 自动选择;
- **Framebuffer**(`src/display/fbdev/`):只依赖 `/dev/fb*`,无 libdrm 设备使用;支持 `FBIOPAN_DISPLAY` 双缓冲,否则单缓冲。

选择方式分两层:

- **编译时**:`LDESK_DISPLAY_BACKEND=drm|fbdev` 决定构建哪个依赖链;fbdev 总是编译;
- **运行时**:`conf.display.backend = auto|drm|fbdev` 决定实际使用哪个后端,`auto` 先 DRM 后 fbdev。

DRM 的模式选择顺序:

1. 配置显式指定 `width` + `height` 且存在匹配 mode → 用该 mode;
2. 否则用 connector 的 `DRM_MODE_TYPE_PREFERRED`;
3. 否则用第一个可用 mode;
4. connector 名称为 `auto`/空 → 选第一个已连接 connector。

旋转、DPI 不写死:旋转来自配置(用户视角顺时针),DPI 优先配置,其次 EDID 物理尺寸,最后回退默认值。

### 5.2 内容区

```text
screen
┌───────────────────────────────┐
│                               │
│        content rect           │  ← 应用逻辑坐标原点
│   (screen - taskbar - inset)  │
│                               │
├───────────────────────────────┤
│ taskbar / launcher            │  ← Shell 独占
└───────────────────────────────┘
```

- 应用只看到 `content rect`,不知道屏幕总尺寸。
- 任务栏高度按 `ui.scale` 与 DPI 计算,不写死像素。
- 未来通知/状态栏作为 inset,通过 `Configure` 反映到内容区。

### 5.3 合成加速阶梯

按运行时能力从高到低选择,失败自动降级:

| 级别 | 路径 | 条件 | 说明 |
|---|---|---|---|
| L3 | GPU/EGL | 驱动成熟且显式启用 | 不作为核心依赖 |
| L2 | RGA / DMA2D | 平台探测成功 | blit/缩放/旋转/格式转换 |
| L1 | DRM plane | 格式/旋转/缩放 plane 支持 | 全屏应用可零拷贝扫描输出 |
| L0 | CPU | 永远可用 | memcpy/软件缩放/旋转 |

原则:

- CPU 基线必须正确、可测;
- 加速器只优化,不改变语义;
- 加速器探测失败只记日志并降级,不阻止启动;
- 应用不感知底层路径。

### 5.4 帧与缓冲

Shell 显示后端:

- 双 dumb buffer + `drmModePageFlip` + page flip 事件;整帧写完才提交,避免撕裂。
- 每帧第一个分块写入前等待上一帧 flip 完成,确保 back buffer 不被扫描。
- 驱动不支持 page flip(`EINVAL`/`ENOSYS` 等)时自动回退 `drmModeSetCrtc` 阻塞提交。

应用 surface(M4):

- 1 或 2 个槽,由 `Configure.slots` 协商;
- 应用写后台槽 → `Commit(slot, damage)` → Shell 合成/扫描 → `Release(slot)`;
- 槽未 `Release` 前应用不得复用;
- damage 为空按全屏处理;Shell 可忽略 damage 做全屏合成(CPU 保底)。

### 5.5 帧率与调度

- 以 DRM page flip 完成为节奏,不盲目 60fps;
- 应用无更新时不提交,Shell 不重复合成;
- 低端设备目标 30fps(480x800 CPU 合成),高端 60fps;
- 后台应用不产生帧。

## 6. 分辨率、旋转、DPI

### 6.1 运行时协商

Shell 在启动和每次模式变化时计算:

```text
screen_w, screen_h  ← DRM mode
content_w, content_h ← screen - taskbar/inset
rotation             ← 配置/设备方向
```

然后发送 `Configure`:

- `content_*`:应用逻辑尺寸;
- `surface_*`:实际像素缓冲尺寸;
- `format/stride/slots/dpi/rotation/rotate_mode`。

app-host 收到后调用 `lv_display_set_resolution()`;LVGL 触发 `LV_EVENT_RESOLUTION_CHANGED`,应用应重新布局。

### 6.2 旋转归属

两种模式,握手时协商:

| 模式 | surface 尺寸 | 谁旋转 | 适用 |
|---|---|---|---|
| `Client` | 物理方向(90/270 时宽高互换) | app-host 在 flush 时旋转 | M4 默认;无需 plane 旋转 |
| `Compositor` | 逻辑方向 | Shell 合成/扫描时旋转 | 有 plane/GPU 旋转时更省 |
| `None` | 与内容一致 | 不旋转 | 横屏/竖屏一致 |

`Client` 模式下 Shell UI 的坐标由 LVGL 自动变换;M4 转发给 app-host 时,Shell 需按协议做物理→逻辑逆变换(见 [PROTOCOL.md](PROTOCOL.md))。

### 6.3 应用约束

- 使用 flex/grid/percent,不写死像素;
- 响应 `LV_EVENT_RESOLUTION_CHANGED`;
- manifest 可声明 `min_width`/`min_height`;低于该尺寸时 Shell 拒绝启动并提示;
- 不假设 DPI;需要物理尺寸时读 `lv_display_get_dpi()`。

### 6.4 DPI 与缩放

- `dpi = auto`:优先 EDID;无 EDID 时回退默认值;
- 无 EDID 面板(常见 DSI)在 panel profile 中显式给 DPI;
- `ui.scale` 是用户缩放偏好,与 DPI 独立;
- 应用使用 LVGL 的 `lv_dpx()`/主题字号,不直接乘物理像素。

## 7. 输入

- Shell 独占 `/dev/input/*`,通过 evdev 读取(不引入 libevdev);
- 输入后端输出**屏幕物理坐标**,LVGL 会按 display rotation 自动变换 indev 坐标;
- 应用永远拿不到原始输入 fd,只能收到归一化 `InputEvent`;
- 路由顺序:Shell UI(任务栏/启动器/通知)→ 前台应用;
- 坐标从物理屏幕变换到应用逻辑坐标(含旋转);
- 触摸按 slot 跟踪,支持多指;
- 键盘焦点只给前台应用;切后台发送 `Focus(out)`;
- 软键盘(M5)由 Shell 提供,作为内容区 inset,不占用应用 surface。

安全含义:

- 应用无法监听其他应用按键;
- 应用无法读取触摸屏原始数据;
- 系统级快捷键由 Shell 处理,不转发。

## 8. 应用运行时

### 8.1 应用模型

保留现有 `manifest.json` + `.so`:

```json
{
  "schema_version": 1,
  "id": "hello",
  "name": "Hello",
  "version": "0.1.0",
  "runtime_abi": 1,
  "entry": "libhello.so",
  "permissions": [],
  "min_width": 240,
  "min_height": 240
}
```

ABI v1:

```c
int  ldesk_app_main(lv_obj_t *parent);
void ldesk_app_deinit(void);   /* 可选,但强烈建议实现 */
```

- `ldesk_app_main` 在 app-host 内执行,`parent` 是逻辑内容区根容器;
- 应用必须自行删除创建的 LVGL timer/fd;未实现 `deinit` 时宿主只能回收容器与模块句柄;
- 应用不得调用 `exit()`/`abort()`,不得假设自己是进程唯一实例;
- 应用崩溃由 app-host 边界兜底。

### 8.2 ABI 版本

- `runtime_abi` 是**主版本**,只有不兼容变更才递增;
- Shell 只加载 `runtime_abi == 当前 ABI` 的应用;不兼容应用可安装但不启动(M5);
- 协议另有 `protocol` 版本,两者独立:运行时 ABI 管应用,协议版本管 Shell↔app-host。

### 8.3 生命周期

1. Shell 校验 manifest/ABI/权限;
2. `fork` + `exec` app-host,传入控制 fd、应用目录、id;
3. 握手(`Hello`/`Welcome`);
4. `Configure` + `Surface`(memfd);
5. app-host `dlopen` 应用、建 LVGL display、`ldesk_app_main`;
6. `Ready` 后 Shell 显示;
7. 切后台:`Suspend`;切前台:`Resume`;
8. 退出:`Terminate` → 超时 `SIGTERM` → 超时 `SIGKILL`;
9. 回收:`ldesk_app_deinit`、删容器、`dlclose`、关 fd。

### 8.4 UI 线程与耗时操作

UI 线程只做界面构建与刷新,不执行耗时操作:

- 子进程(`nmcli` 等)、大图解码、系统信息采集、等待外部服务就绪,
  一律放后台线程;
- 页面先进入并给出占位,数据到齐后再刷新,不让用户原地等待;
- 统一使用 `app-sdk/include/ldesk/async_task.h`:`async_run(work, apply)`,
  `work` 在工作线程只产出纯数据,不访问 LVGL 对象与 UI 状态;
  `apply` 在 UI 线程更新界面;
- 用户已离开的页面不强制跳回,结果只更新数据;
- 应用退出时调用 `async_cancel_all()`,未应用的结果直接丢弃。

## 9. 安全与隔离

### 9.1 隔离等级

| 等级 | 措施 | 目标 |
|---|---|---|
| L0 | 单进程 `dlopen` | 仅开发/可信内置应用 |
| L1 | 独立进程,不传 DRM/input fd | 崩溃隔离,基础边界 |
| L2 | mount namespace、只读根、私有 /tmp、seccomp、无网络、降权、rlimit | 第三方应用默认 |
| L3 | 每应用独立 uid + cgroup 限额 | 高安全场景 |

M4 达到 L1;M5 达到 L2;L3 按产品需要启用。

### 9.2 权限模型

- manifest `permissions` 声明,默认全部拒绝;
- `display`/`input` 是隐式能力,只能通过 Shell 代理使用;
- 已知权限:`network`、`filesystem.read:<path>`、`filesystem.write:<path>`、`audio`、`camera`、`system.info`、`power`;
- 未知权限在安装时拒绝(或显式 `--allow-unknown`),避免"声明了但没实现"的假安全感;
- 运行时由沙箱实际限制,不只看 manifest。

### 9.3 包与数据

- 应用目录只读;可写数据在 `/var/lib/ldesk/apps/<id>/`;
- 包必须签名(M5);未签名包仅开发模式可装;
- 升级不修改旧版本目录,通过符号链接切换;
- 应用之间不能读彼此数据目录(L2 用 mount namespace 隐藏)。

### 9.4 不承诺的部分

- 不防御内核漏洞;
- 不防御拥有 root 的本地攻击者;
- CPU 侧信道不在当前威胁模型内;
- L2 之前的应用仍可消耗 CPU/内存,需要 cgroup/rlimit 配合。

## 10. 包管理与升级(M5 再展开)

当前只有 tar 交付包,应用级包管理尚未实现。目标形态:

```text
/opt/ldesk/apps/<id>/
  versions/<version>/manifest.json, lib/*.so, resources/
  current  -> versions/<version>
  previous -> versions/<old>
/var/lib/ldesk/apps/<id>/        # 持久数据,升级不覆盖
```

- 解包到 staging → 校验 → `rename` 成版本目录 → 原子替换 `current`;
- 旧版本保留,支持回滚;
- 运行中的实例持有旧 inode,升级后重启生效;
- 安装前检查 `runtime_abi` 与架构;不兼容可安装但禁止启动;
- 健康检查失败自动回滚(M5)。

## 11. 启动流程

```text
init/systemd
   │
   ▼
ldesk
   ├─ 读配置 + include 设备/面板 profile
   ├─ 打开 DRM,选 connector/mode,建双缓冲
   ├─ 打开 evdev/libinput
   ├─ 初始化 LVGL(Shell 实例)
   ├─ 扫描 /opt/ldesk/apps
   ├─ 建任务栏/启动器
   ├─ autostart 应用 → spawn app-host → 握手 → Configure/Surface → Ready
   └─ 主循环:输入路由 / Commit 合成 / page flip / SIGCHLD
```

启动预算(设计目标,待 M6 实测):

| 阶段 | RK3588S | 双核 A7 |
|---|---|---|
| Shell 首帧 | < 1.5s | < 3s |
| 首个应用可见 | < 2.5s | < 6s |
| 冷启动应用 | < 800ms | < 2s |

## 12. 资源预算

设计目标(非实测值):

| 项目 | 目标 |
|---|---|
| Shell RSS | ≤ 25MB(不含应用) |
| app-host 基线 | ≤ 8MB + LVGL 堆(2–8MB) |
| 480x800 XRGB8888 双槽 | ≈ 3.0MB |
| 1024x600 双槽 | ≈ 4.9MB |
| 1920x1080 双槽 | ≈ 16.6MB |
| 前台应用数 | 1 |
| 后台策略 | 挂起;低内存时杀进程 |

在 512MB 设备上,1080p 双缓冲 + 多个 app-host 会紧张,因此:

- 默认单前台;
- 后台挂起或杀掉;
- 低端设备优先 RGB565/单槽;
- 大分辨率设备才启用双槽 + damage。

## 13. 失败模式与降级

| 故障 | 行为 |
|---|---|
| 无可用 connector/mode | 输出诊断(已连接列表)并尝试 fbdev,都失败则退出 |
| 无 libdrm | DRM 后端不编译;用 `--backend=fbdev` 构建即可 |
| DRM 被占用 | 报错并提示停止 X/Wayland/getty;auto 模式尝试 fbdev |
| 无 page flip | 退化为双缓冲阻塞提交 |
| 无 memfd | M4 直接失败并报内核要求;后续可加 /dev/shm 回退 |
| 无加速器 | CPU 合成,日志记录降级 |
| 应用崩溃 | 回收进程,Shell 继续;按策略重启 |
| 应用无响应 | 超时 `SIGTERM`/`SIGKILL`;不阻塞 Shell |
| 升级失败 | 保留 `current`,不切换;可回滚 |
| 内存不足 | 先杀后台,再提示前台;不 OOM 整个系统 |
| 包 ABI 不兼容 | 禁止启动,保留安装以便系统升级后使用 |

### 13.1 状态码

公共 API 统一使用 `app-sdk/include/ldesk/status.h` 的 `ldesk_status_t`:

- `LDESK_OK = 0` 表示成功;
- 错误码是稳定的正数:`LDESK_ERR_ARGUMENT / IO / DECODE / UNSUPPORTED /
  NOMEM / BUSY / TIMEOUT / PERMISSION / STATE / INTERNAL`;
- 只报告成功/失败的 API 直接返回 `ldesk_status_t`;
- 返回数值的 API(如背光百分比)成功时返回数值,失败时返回负数,并在头文件
  注释里说明;
- 应用层根据状态码映射本地化文案,不再把裸 errno 或内部数字直接显示给用户;
- `ldesk_status_name()` 只用于日志,不用于 UI 文案。

已接入:图片解码/cover、设置写入、背光写入/应用、sysinfo 读取。新增公共
API 必须复用这套枚举,不再定义 1/2/3 这类局部错误码。

## 14. 里程碑

### M3 基础设施(进行中)

- [x] `IAppRuntime` 抽象 + `InProcessRuntime`
- [x] 应用注册表拆分,manifest 增加 version/runtime_abi/permissions
- [x] 配置 include、`auto` 语义、设备/面板 profile
- [x] surface 布局与 IPC 协议结构
- [x] DRM 双缓冲 + page flip(失败回退 `SetCrtc`,待板上验证)
- [x] 集中 evdev 输入模块(触摸/鼠标/键盘,LVGL indev 接入)

验收:单进程模式在 480x800 与 1080p 上无撕裂、无写死分辨率;应用 ABI 校验生效。

### M4 多进程运行时(原型已完成)

- [x] `ldesk-app-host` + 控制 socket + `SCM_RIGHTS`
- [x] memfd surface、Commit/Release、CPU 合成(LVGL canvas)
- [x] `ProcessRuntime`,`hello` 可通过 `[apps] runtime = process` 迁移
- [x] 崩溃回收基础(`SIGCHLD` 等待 + Terminate 超时)
- [x] 输入转发与坐标变换(app-host 内 LVGL pointer indev)
- [x] 内容区尺寸/DPI 通过 `Configure` 下发(旋转暂为 0)
- [x] 键盘事件转发到 app-host(共用 evdev→LVGL 映射)
- [x] 精确 damage(LVGL flush 区域合并)
- [x] resize 完整流程(Suspend → Configure/Surface → Ready → Resume)
- [x] app-host 崩溃检测与有限重启策略(`restart = restart`,最多 3 次)
- [ ] M5 包管理/沙箱

验收:应用段错误后 Shell 存活;前台切换无花屏;480x800 双核 A7 可交互。

### M5 应用平台

- `.ldeskpkg` 格式、签名、安装/卸载
- 原子升级、回滚、健康检查
- L2 沙箱(bubblewrap/minijail/seccomp)
- 权限执行与数据目录隔离
- `ldesk-pkg` CLI

验收:升级中断不损坏当前版本;回滚可用;应用无法访问 DRM/input/其他应用数据。

### M6 多设备与加速

- [x] RGA 旋转/大块拷贝（可选，启动自检，失败回退 CPU）
- [x] MPP JPEG 硬解（可选，启动探测，失败退出）
- [ ] 视频：优先 ffmpeg rkmpp 硬解（播放器在 feature/media-apps）
- [ ] DMA2D、DRM plane、可选 GPU 后端
- RK3588S / DSI 480x800 验证
- 480x800、800x480、1024x600、1920x1080 矩阵
- 启动、内存、帧率调优

验收:同一应用包跨设备运行;加速开启/关闭结果一致;CPU 路径可保底。

## 15. 与开源项目的关系

| 项目 | 借鉴 | 不采用 |
|---|---|---|
| MiniGUI-Processes | server/client、共享内存、compositing schema、客户端崩溃隔离 | 自有 GUI 栈、GPLv3/商业双许可 |
| Qt Application Manager | manifest、应用生命周期、包管理、容器化 | Qt/QML/Wayland 重量级依赖 |
| wlroots / tinywl | DRM/input/surface/focus 的组织方式 | 完整 Wayland 协议与生态 |
| Xynth / Nano-X | 极小 client/server、UDS、每客户端 surface | 老旧 API 与维护状态 |
| DirectFB | 多应用 surface/资源管理、权限模型 | 内核模块与旧架构 |
| Cage / Mir / Ubuntu Frame | kiosk 单应用、安全与更新模型 | 必须 EGL/Wayland |

ldesk 的差异点:**LVGL + 轻量自研 compositor + app-host + 应用包 + 低端可跑**,不背 Wayland 桌面栈。

## 16. 决策记录(ADR)

| 编号 | 决策 | 理由 |
|---|---|---|
| ADR-001 | 多进程 app-host,而非单进程多应用 | 崩溃隔离、安全边界、独立升级 |
| ADR-002 | 不以 Wayland/Weston 为核心 | 目标设备太重;单前台不需要完整协议 |
| ADR-003 | UDS `SOCK_SEQPACKET` + `SCM_RIGHTS` | 消息边界清晰、fd 传递标准、无网络栈开销 |
| ADR-004 | 先 memfd,后 DMA-BUF | memfd 内核要求低、实现简单;DMA-BUF 按需启用 |
| ADR-005 | 单前台,不做窗口管理器 | 需求明确;大幅降低合成器复杂度 |
| ADR-006 | `runtime_abi` 与 `protocol` 独立版本 | 应用、Shell、协议可分别升级 |
| ADR-007 | CPU 合成保底,加速可选 | 覆盖无 GPU/RGA 的低端设备 |
| ADR-008 | 版本目录 + `current` 符号链接 | 原子切换、保留回滚、运行中旧 inode 安全 |
| ADR-009 | 每 app-host 一个 LVGL 实例 | 避免全局状态共享;隔离优先于内存 |
| ADR-010 | 保留 `InProcessRuntime` | 开发调试与极简构建;不作为第三方运行方式 |
| ADR-011 | 配置用 include 组合 profile | 板级/面板差异不进入代码分支 |
| ADR-012 | 不把 NNG/WebSocket 用于像素传输 | 延迟、拷贝、依赖都不合适;仅可作控制面/调试 |
| ADR-013 | 显示后端显式配置 + fbdev 保底 | 开发者清楚设备能力;不做自动探测,simplicity 优先 |
| ADR-014 | UI 线程不执行耗时操作 | 子进程、解码、系统信息采集放后台,界面不卡死;LVGL 非线程安全,结果回 UI 线程应用 |

## 17. 相关文档

- [PROTOCOL.md](PROTOCOL.md):控制面消息、surface、输入、生命周期
- [BUILD.md](BUILD.md):构建、参数、打包
- [HARDWARE_TEST.md](HARDWARE_TEST.md):当前板实机验证
