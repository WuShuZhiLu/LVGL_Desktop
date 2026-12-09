# 性能优化与硬件加速

分支：`feature/perf-hwaccel`，从 `origin/develop` 拉出。
第一个提交：`7e4946d perf: cut input latency and app transition cost`。

## 1. 当前基线

- LVGL 9.2.2 软件渲染，`LV_COLOR_DEPTH=32`，`LV_DRAW_SW_DRAW_UNIT_CNT=3`。
- DRM 双 dumb buffer + `drmModePageFlip`；失败回退 `SetCrtc`。
- 旋转在 CPU 上做：`src/display/drm/drm_backend.cpp` 的 `rotate32_tiled()`。
- 每帧把 LVGL 脏区写入 back buffer；第一块脏区前把上一帧脏区从 front 同步到 back。
- 硬件光标走 DRM cursor plane；overlay plane 默认关闭（RK3588S 这块屏上不可靠）。
- 应用是独立 app-host，前台应用直接拿 DRM master；没有独立合成器。
- 已有统计：`LDESK_DRM_STATS=1` 每 120 帧输出
  `fps / frame / flush / present / flip`。

已从 `feature/media-apps` 挑出的优化：

- libinput 设备跨应用切换保持打开，恢复时丢弃积压事件；
- 指针读取 4 ms，跟手手势 timer 8 ms，重复位移不再重复 invalidation；
- `lv_timer_handler()` 返回 0 时不再额外睡 5 ms；
- 去掉 app 入场动画的全屏 `transform_scale`（会强制离屏层，约 5 倍一帧成本）；
- app 切换后延迟 30 ms 再重建桌面图标/dock；
- app 恢复时只归零 root，不重播入场动画。

### 已接入的可选 RGA

- `src/display/drm/rga_blitter.cpp` 通过 `dlopen("librga.so.2")` 调用
  `imrotate_t/imcopy_t`；由系统加载器按 `/opt/ldesk/lib` → 系统路径查找，
  不产生硬链接依赖。
- 用于 90/180/270 旋转，以及面积 ≥ 16K 像素的脏区拷贝；小区域仍走 CPU。
- 启动时用 128x128 图案做旋转/拷贝自检，并自动尝试 90/270 两种方向映射；
  自检失败、库缺失或单次失败都会回退 CPU。
- 配置：所有加速器统一 `on|off`，不做 auto。`on` 是硬要求：对应后端
  缺失或自检失败时 `ldesk` 直接启动失败，不回退 CPU；`off` 走 CPU。
  `dma2d/drm_plane/gpu` 尚未实现，写成 `on` 会报错。
- 板机自带 `librga.so.2`，包内不再重复打包。
- 日志：`rga: loaded (... self-test passed ...)`、`drm: RGA rotation/copy enabled`。
- `LDESK_DRM_STATS=1` 的统计行新增 `rga=` 计数，用来确认真的走了 RGA。
- `[accel] dma_buf=on` 时 LVGL 绘制缓冲和扫描缓冲都改用
  `/dev/dma_heap/system` + DRM prime；RGA 走 fd → fd，真正不再经过 CPU
  拷贝。CPU 兜底会做 `DMA_BUF_IOCTL_SYNC`。

这些解决了旋转/大块拷贝的 CPU 成本，但**没有改变 LVGL 渲染和 app-host 合成路径**。

## 2. 先测量，不猜

板机跑以下场景，每个场景至少 5 秒：

1. 桌面静止；
2. 文件管理列表滚动；
3. 文件管理左右跟手滑动；
4. 设置页上下滚动；
5. 终端连续输出；
6. 冷启动文件管理；
7. 文件管理 ↔ 设置切换。

命令：

```sh
sudo LDESK_DRM_STATS=1 LDESK_IMAGE_STATS=1 /usr/local/bin/ldesk
# zlog 写入 /var/log/ldesk.log（1MB x 3），stderr 同时可见
```

同时采集：

```sh
top -H -p $(pidof ldesk)
# 或
perf stat -p $(pidof ldesk) sleep 10
```

需要记录：

| 指标 | 说明 |
|---|---|
| `fps` | 实际提交帧率 |
| `frame` | 相邻 present 间隔 |
| `flush` | LVGL flush 写入 + CPU 旋转/拷贝 |
| `present` | page flip / SetCrtc 提交时间 |
| CPU | 总占用、各线程占用、频率/温度 |
| 场景 | 哪个页面、是否动画、是否触摸 |
| `image:` | `LDESK_IMAGE_STATS=1` 时记录 JPEG/PNG 解码耗时和 backend（cpu/mpp） |
| 屏幕 FPS | `LDESK_SHOW_FPS=1` 时右上角 LVGL FPS/CPU 叠加 |

判断：

- `flush` 占比高 → 先做 RGA/DRM plane 的旋转与拷贝；
- `frame` 高但 `flush/present` 低 → LVGL 渲染或布局是瓶颈；
- `present` 高 → page flip/DSI 提交节流，查驱动与刷新率；
- 输入到画面延迟高 → 输入线程/事件队列/绘制线程调度；
- 切换慢 → app-host 启动、DRM/input 重开、桌面重建。

## 3. 加速阶梯

### P0 观测

- 增加 UI 侧统计：`lv_timer_handler()` 总耗时、渲染耗时、输入 poll 耗时。
- 保留 `LDESK_DRM_STATS` 作为板机基线。
- 不改变行为，先拿到一张可复现的 trace。

### P1 CPU / LVGL

- 继续清理全屏 transform/opacity 图层；优先用位移和局部 invalidation。
- 检查滚动时是否整行/整页重绘，减少 `LV_OBJ_FLAG_SCROLL_ELASTIC` 等无效刷新。
- 壁纸、图标、缩略图缓存；避免每帧解码/缩放。
- 评估 `LV_DRAW_SW_DRAW_UNIT_CNT`（3 → 4/6）和线程亲和性。
- aarch64 编译加 `-mcpu=cortex-a76.cortex-a55` / `-mtune`，评估 LTO。
- 这些不依赖板机专用库，先做。

### P2 DMA-BUF / DRM / RGA

- [x] 绘制/扫描缓冲 DMA-BUF：dma-heap + `drmPrimeFDToHandle` + RGA fd → fd。
- [x] RGA YUV420 → BGRA，替换 MPP 输出后的 CPU 转换。
- [ ] 视频：优先接板机 ffmpeg 的 `h264_rkmpp` / `hevc_rkmpp`，不在本项目里重复写解复用/解码。

- [x] 用 RGA 替代 `rotate32_tiled()` 的 90/180/270 旋转和大块脏区拷贝；不可用时回退 CPU。
- [ ] 评估 primary plane rotation 属性；能零拷贝旋转就不走 RGA。
- [ ] 用 DRM stats 对比 `rga=on/off` 的 `flush` 与 CPU 占用。
- 壁纸/静态背景考虑 DRM background plane；状态栏/光标继续用 overlay/cursor plane。
- 应用 surface 从 memfd 迁到 DMA-BUF 后，RGA/plane 才能真零拷贝。

### P3 合成器

- 目前 app-host 直接拿 DRM master，切换要重新 handoff。
- 中期把 DRM master 留在 Shell/supervisor，应用只提交 DMA-BUF surface + damage；
  Shell 做 damage 合成和 page flip。
- 这是切换速度和多窗口的根本解，但改动大，必须排在 P2 之后。

### MPP JPEG（已接入）

- `src/image/mpp_jpeg.cpp`：编译期用 SDK MPP 头文件，运行时 dlopen
  `librockchip_mpp.so.0`。
- `mpp=on` 时 `ldesk_image_decode()` 的 JPEG 路径走 MPP，输出 BGRA；
  PNG 仍走 CPU。
- 启动 `mpp_probe()` 创建/销毁 JPEG 解码器；失败直接 ERROR 退出。
- MPP 帧输出支持 NV12/NV21/I420；`rga=on` 时用 RGA `imcvtcolor` 直接
  转 BGRA，只有 `rga=off` 才走 CPU 转换。
- baseline JPEG 走 MPP；progressive JPEG 仍走 libjpeg-turbo（硬件不支持），
  会记录 WARN。
- 视频层优先用板机 Rockchip ffmpeg（`h264_rkmpp`/`hevc_rkmpp`）；
  `feature/media-apps` 的播放器已经调用 ffmpeg CLI，下一步只做解码器选择和
  RGA 输出，不重复实现解复用。

### P4 GPU / MPP

- GPU/EGL 只在 P1–P3 后仍有明确瓶颈时引入，不作为核心依赖。
- 媒体应用用 MPP 硬解，RGA 做 cover 缩放/裁切，再交给 surface。
- 先保证 CPU 路径语义一致、可回退。

## 4. 验收

- 桌面/列表滚动：目标 60fps；最低不低于 30fps。
- 跟手滑动：单帧 `flush` 明显低于 16ms，手指到画面无明显延迟。
- 应用切换：不重建 DRM/input，桌面不闪；目标 < 150ms 可见。
- 冷启动：文件管理 < 800ms（设计目标，待实测）。
- 加速开关：`rga=on/off`、`drm_plane=on/off` 语义明确；`rga=on` 初始化失败
  直接退出，不静默回退。
- 每个优化提交都必须带一组前后 `LDESK_DRM_STATS` 数据。

## 5. 下一步

1. 板机跑第 2 节场景，分别用 `rga=on` 和 `rga=off` 各采一组
   `/var/log/ldesk.log`，同时记录 `top -H` / `perf stat`。
2. 看 `rga=` 是否增长、`flush` 是否下降；如果 `flush` 没降，说明瓶颈在 LVGL
   render，不在旋转/拷贝。
3. 如果 `flush` 已低但 `frame` 高，进入 P1：局部刷新、绘制线程、编译选项。
4. 如果 `present` 高，查 page flip/DSI 提交，不要先上 GPU。
