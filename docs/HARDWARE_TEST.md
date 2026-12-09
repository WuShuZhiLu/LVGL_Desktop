# 实机验证(当前板)

只保留当前 RK3588S / DSI 480x800 需要做的几件事。

## 1. 打包并拷过去

宿主机:

```bash
./scripts/pack.sh
scp dist/ldesk-0.2.0-aarch64.tar <用户>@<板机>:~/
```

板机(普通用户即可,脚本自动 sudo):

```bash
tar -xf ~/ldesk-0.2.0-aarch64.tar -C ~/
cd ~/ldesk-0.2.0-aarch64
./install.sh
```

更新也是 `./install.sh`(整目录覆盖),卸载用 `./uninstall.sh`。

## 2. 确认配置

`/etc/ldesk/ldesk.ini`:

```ini
[display]
backend  = drm
device   = DSI-1
width    = 480
height   = 800
rotation = 90
```

如果这里写错,启动会直接报 connector 或 mode 不匹配,不会猜。

## 3. 启动

```bash
sudo systemctl stop getty@tty1
sudo ldesk /etc/ldesk/ldesk.ini
```

日志里应看到:

```text
app found: settings (Settings) v0.2.0 abi=1
app launched (process) pid=... 800x480 slots=2
input: capture thread SCHED_FIFO priority 10
drm: page flip verified (fb=...)
enter main loop
```

如果看到 `SCHED_FIFO unavailable ... using nice -10`，说明进程没有实时调度权限；
如果看到 `page flip did not switch` / `page flip was not confirmed`，说明已回退
`SetCrtc`，这两行都要一起发回。

## 4. 只测这几项

| 项 | 预期 |
|---|---|
| 任务栏/时钟 | 显示正常,时钟刷新 |
| Dock | 只显示应用图标,不显示名字;宽度约为屏宽 42% |
| 点启动器 → Settings | 全屏两栏设置出现 |
| 7 个分类 | 显示/主题/壁纸/语言/硬件/网络/关于;nm 后端才有网络 |
| 切主题/语言/壁纸 | 立即预览,退出设置后桌面生效并保留 |
| 杀 app-host | Shell 存活,日志显示重启 1/3 |
| 分辨率 | 逻辑 800x480,物理 480x800 已旋转,不是只显示一角 |
| 流畅度 | `LDESK_DRM_STATS=1` 时约 2 秒输出一次 `drm: stats`；`flip=1` 表示 page flip 生效 |
| 帧率回退 | 若日志出现 `page flip did not switch` 或 `page flip was not confirmed`，`flip` 会变成 0，此时走 SetCrtc 回退 |
| 竖屏/横屏 | 设置→显示→屏幕方向选 0°/180° 为竖屏，90°/270° 为横屏；应用后 ldesk 自动重启 |
| 竖屏桌面 | 居中大时钟/日期、居中应用行、约 62% 宽 dock |
| 竖屏应用 | 设置单列入口/卡片；文件管理、终端单列列表 |

## 5. Settings 专项

先把背光设备写进 `/etc/ldesk/ldesk.ini`:

```ini
[backlight]
device = /sys/class/backlight/<板机实际节点>
```

逐项核对:

- **显示**: 亮度滑杆写入 `brightness`;物理 480×800;屏幕方向可在 0/90/180/270° 间选择并保存到 `settings.ini`;返回桌面后自动重启应用。连接器 DSI-1;后端 DRM / KMS。
- **竖屏**: 选 0° 后逻辑为 480×800;Shell 显示居中大时钟/日期、居中应用行和 62% dock;设置、文件管理、终端均使用单列竖屏布局。
- **触摸手势**: 左/右边缘向内滑动跟手返回（详情页/弹窗逐层返回，根页面退出）；底部上滑回桌面；短拖回弹；边缘竖向拖动优先滚动列表。三个应用使用同一套手势。
- **鼠标**: 无鼠标时不显示 `−`/`×`;接入鼠标后移动到右上角才出现。
- **壁纸尺寸**: 任意比例壁纸按 cover 缩放并居中裁切,不能只取左上角。
- **硬件**: CPU 每核来自 `/proc/stat`;GPU 总占用/频率来自 devfreq;NPU 每核仅在
  `/sys/kernel/debug/rknpu/load` 可读时出现;温度只列 `/sys/class/thermal` 实际热区;
  不可用字段显示 `—`,不能出现编造值。
- **内存/Swap**: 一张卡合并 RAM+Swap;Swap 关闭时应显示“Swap 未启用”。
- **存储**: 默认只显示挂载在 `/` 的 rootfs;“全部存储”打开完整块设备列表;
  容量来自 statvfs,未挂载设备显示 `—`。
- **网络**: `backend=nm` 才能看到;扫描/连接/断开/忘记;`忘记` 必须二次确认;
  连接密码只能通过 stdin 传给 `nmcli --ask`,不得出现在 argv 或日志:
  `ps -ef | grep nmcli` 和 `journalctl` 里都不应出现密码。
- **关于**: OS/内核/架构/SoC/板型/内存来自 os-release、uname、设备树、meminfo;
  读不到时显示 `—`。SoC 不能硬编码 RK3588S。

## 6. 文件管理专项

3.5″ 触摸应自动是手机布局：头部 72px 目标、行高 84px、正文 28px，位置在抽屉里，
预览占满整屏，右下角 FAB 新建。接上鼠标/键盘后仍保持紧凑布局，但右上角可出现
`−`/`×`。

- **位置**: 默认只有 `/home` 和系统根；“位置 / 系统 / 收藏”顺序固定。
  不自动塞 Documents/Pictures/Downloads 快捷方式；`/media`、`/run/media`
  下的 U 盘/SD 卡插入后才出现在“设备”。
- **收藏**: 在用户路径打开“更多 → 收藏当前路径”，应出现在抽屉最底部；
  再进一次可取消。`/home` 和 `/` 不能收藏，也不能混进收藏区。重启应用后收藏仍在
  `/var/lib/ldesk/settings.ini`。
- **新建**: FAB 或 `+` 只有一个新建入口，里面是“新建文件夹 / 新建文件”。
  输入 `abc` 得到 `abc`，输入 `a.txt` 得到 `a.txt`；不自动补后缀。
  无后缀文件预览显示“无法预览”，`.txt` 可显示文本。
- **预览**: 图片按 cover 居中裁切；文本大段可滚动；`<`/`>` 切换同目录文件；
  Esc 关闭；Enter 目前只提示无法外部打开（还没有按类型启动应用的 open-with）。
- **操作**: 重命名、删除需二次确认；删除后列表与预览同步；刷新不丢当前位置。
- **Root**: 抽屉底部开启需确认，顶部出现 ROOT；关闭后若当前不在用户目录，
  应回到 `/home`，不留下 root 路径的 history。
- **输入后端**: 日志应出现 `input: libinput loaded (bundled ...)`
  或 `input: libinput loaded (system libinput.so.10)`，以及
  `input: libinput ready`。失败时看上一条 `dlopen/dlerror` 或 `no usable devices`。
- **加速器配置**: `[accel]` 里所有项都是 `on|off`；`on` 必须成功，失败会
  以 ERROR 退出，不会静默降级。CPU-only 板子全部写 `off`。
- **DMA-BUF**: `dma_buf=on` 时日志应出现 `drm: buffers=dma-buf`；绘制和扫描
  缓冲都用 dma-buf，RGA 走 fd → fd。`/dev/dma_heap/system` 缺失或 prime 失败
  会以 ERROR 退出。可用 `LDESK_DRM_STATS=1` 对比 `dma_buf=on/off` 的 `flush`
  和 CPU。
- **RGA YUV**: `rga=on` + `mpp=on` 时 MPP 帧应走 RGA NV12/NV21/I420 → BGRA；
  `rga=off` 才走 CPU 转换。
- **图片耗时**: `LDESK_IMAGE_STATS=1` 时日志出现 `image: mpp ...ms` 或
  `image: cpu ...ms`，用于对比 MPP/CPU 解码。
- **FPS 叠加**: `LDESK_SHOW_FPS=1` 时屏幕右上角显示 LVGL FPS/CPU；
  `LDESK_DRM_STATS=1` 则每 120 帧输出实际 page flip FPS。
- **显示模式**: 启动日志会列出 connector 的全部 modes，并输出
  `drm: selected mode 480x800@...Hz`。如果 60Hz 存在就会被选中。
- **鼠标图层**: 用 `modetest -p` 查看 plane 的 `type` 属性；`Cursor` 是硬件
  光标层，`Overlay` 可尝试 `LDESK_HW_CURSOR=overlay`。没有 Cursor 层时
  ldesk 会回退 LVGL 软件光标。
- **MPP 单测**: 先单独跑
  `ldesk --check-mpp`；通过返回 0，失败返回 1 并打印 `mpp:` 的 ERROR 原因。
- **视频硬解**: 板机确认
  `ffmpeg -hide_banner -decoders | grep -E 'h264_rkmpp|hevc_rkmpp'`；
  播放器后续按结果选择 rkmpp，不自己写解复用。
- **MPP**: `mpp=on` 时启动应出现 `mpp: loaded (...)` 和
  `mpp: JPEG decoder probe passed`；缺库/无 `/dev/mpp_service` 会直接退出。
- **RGA 单测**: 先单独跑
  `ldesk --check-rga`；通过返回 0，失败返回 1 并打印 `rga:` 的 ERROR 原因。
- **RGA**: `[accel] rga=on` 时日志应出现
  `rga: loaded (... self-test passed ...)` 和 `drm: RGA rotation/copy enabled`。
  如果出现 `rga: self-test failed`、`rga: not available` 或
  `RGA required by config but initialization failed`，`ldesk` 会直接退出，
  不会回退 CPU。`LDESK_DRM_STATS=1` 的 `rga=` 计数应随大块滚动/旋转增长。
- **libinput quirks**: 安装后 `/usr/share/libinput` 应有 39 个 `*.quirks`；
  启动日志不应再出现 `failed to find data files`。
- **触摸抬起**: 松手不应打印 `Invalid event type LIBINPUT_EVENT_TOUCH_UP`，
  也不应出现 `input raw ... x=0 y=0 pressed=0`；否则说明触摸抬起坐标缓存没有生效。
- **应用崩溃**: `ldesk-app-host` 会打印 `fatal signal ...`、`fault address`、
  `pc: 模块+0x偏移` 和 backtrace；把这些行一起发回，可在构建机用
  `addr2line -e build/apps/<app>/lib<app>.so 0x偏移` 定位。
- **手势**: Files / Settings / Terminal 都是同一套跟手手势：左/右边缘向内滑返回，底部上滑回桌面，短拖回弹；边缘起手的竖向拖动只滚动，不触发返回。Settings 先关弹窗/详情，Terminal 先关 About/键盘。
- **中英/深浅**: 切换语言和主题后进入文件管理，不应有截断、空白方块或错位。

## 6.1 应用版本

- 设置：侧栏标题旁的 `ⓘ` 显示“设置 v0.2.0”；设置→关于页显示 ldesk 系统版本。
  两者可以不同，不要混用。
- 终端 / 文件管理：头部 `ⓘ` 显示各自的应用名和版本。
- 终端输出区不应出现 `ldesk terminal 0.1.0` 之类的启动版本行。

## 7. 失败时

- 只显示一小块:说明 mode 不是 480x800。用 `modetest -c` 查 connector 名和 mode,确认 `device/width/height` 完全一致。
- 触摸不对:先在 800×480 逻辑坐标下校准,再调 `[input] touch_swap_xy / touch_invert_x / touch_invert_y`。
- 应用不启动:看日志里 `runtime_abi` 和 `entry`。

把日志和 `modetest -c` 输出发我即可。
