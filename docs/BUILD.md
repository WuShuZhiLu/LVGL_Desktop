# ldesk 构建指南

ldesk 的显示依赖**显式指定,不做自动探测**:

- 编译时用 `LDESK_DISPLAY_BACKEND=drm|fbdev` 决定需要哪些依赖;
- 运行时用 `conf.display.backend = auto|drm|fbdev` 决定实际使用哪个后端;
- fbdev 后端无条件编译(它没有额外依赖),没有 libdrm 的设备也能构建。

## 环境要求

| 工具 | 安装方式(构建机,amd64) |
|---|---|
| aarch64 交叉编译器 | SDK 自带工具链,或系统 `gcc-aarch64-linux-gnu` |
| cmake >= 3.16 / ninja | `sudo apt install cmake ninja-build` |
| dpkg-deb | 仅解包 `libdrm-dev` deb 时需要(Debian/Ubuntu 自带) |
| meson | **不需要** |

## 推荐入口:./configure

`configure` 只是 cmake 的参数包装,所有关键选择都由开发者给出:

```bash
# framebuffer 设备,完全不需要 libdrm
./configure --backend=fbdev \
            --toolchain=cmake/sdk-aarch64.cmake \
            --sdk=$PWD/sdk \
            --build-dir=build-fb

# DRM 设备,libdrm 已经在某个 sysroot/解包目录里
./configure --backend=drm \
            --toolchain=cmake/sdk-aarch64.cmake \
            --libdrm-root=/path/to/sysroot \
            --build-dir=build-drm

# DRM 设备,只有 SDK 的 libdrm-dev deb(配置阶段解包)
./configure --backend=drm \
            --toolchain=cmake/sdk-aarch64.cmake \
            --sdk=$PWD/sdk \
            --libdrm-deb=$PWD/sdk/ubuntu22.04/packages/arm64/libdrm/libdrm-dev_2.4.114-1_arm64.deb \
            --build-dir=build-drm

# 只重新构建,不重新配置
./configure --build-dir=build-drm --build-only
```

`--sdk=<dir>` 会自动把 toolchain 默认为 `cmake/sdk-aarch64.cmake`;显式给 `--toolchain=` 时以显式值为准。

帮助:

```bash
./configure --help
```

## 直接调用 CMake

等价于上面的包装脚本:

```bash
cmake -B build -G Ninja \
      -DCMAKE_TOOLCHAIN_FILE=cmake/sdk-aarch64.cmake \
      -DCMAKE_BUILD_TYPE=Release \
      -DLDESK_DISPLAY_BACKEND=fbdev

cmake --build build -j$(nproc)
```

DRM 后端必须给出以下之一,否则配置报错:

```bash
-DLDESK_LIBDRM_ROOT=<dir>     # 已含 xf86drm.h 与 libdrm.a/libdrm.so
-DLDESK_LIBDRM_DEB=<file>     # libdrm-dev arm64 deb,配置阶段 dpkg-deb -x
```

`LDESK_LIBDRM_ROOT` 下应能找到:

```text
usr/include/xf86drm.h
usr/include/xf86drmMode.h
usr/include/libdrm/drm_fourcc.h
usr/lib/aarch64-linux-gnu/libdrm.a   (或 libdrm.so)
```

工具链默认可选:

- `cmake/sdk-aarch64.cmake`:SDK 自带 `aarch64-none-linux-gnu-gcc 10.3.1`,glibc 2.33 基线;
- `cmake/aarch64.cmake`:系统 `aarch64-linux-gnu-gcc`。

## 第三方库

以下源码随仓库放在 `third_party/`，静态链接，不需要板机安装额外运行库：

| 库 | 版本 | 用途 |
|---|---|---|
| zlib | 1.3.1 | PNG/FreeType 基础 |
| libpng | 1.6.44 | PNG 解码（服务层与 LVGL `S:` 路径共用） |
| libjpeg-turbo | 3.0.4 | JPEG（含 progressive）解码（服务层与 LVGL `S:` 路径共用） |
| freetype | 2.13.3 | 全量 CJK 字体回退 |

- libjpeg-turbo 通过 CMake `ExternalProject` 构建（其构建系统禁止 `add_subdirectory`）；
- 应用图标原图在 `resources/icons/<app>.png`，执行 `python3 scripts/gen_app_icons.py`
  生成 `apps/<app>/resources/icons/<边长>.png` 多档尺寸（48~256），桌面按图块尺寸选档；
- 全量 CJK 字体在 `resources/fonts/NotoSansSC-Regular.ttf`，安装到
  `/opt/ldesk/fonts/`；缺失时 UI 仍用本地子集字体；
- 运行时库搜索由系统动态加载器负责：`install.sh` 写入
  `/etc/ld.so.conf.d/ldesk.conf`（内容为 `/opt/ldesk/lib`）并执行 `ldconfig`。
  查找顺序是 `/opt/ldesk/lib` → 系统路径，哪个存在用哪个；都找不到才报错。
- 输入后端固定为 libinput；包内带 `libinput + libmtdev + libwacom + libgudev`
  到 `/opt/ldesk/lib`。没有 evdev 回退；`libudev/libevdev/glib` 使用系统库。
  libinput 1.20 的设备 quirks 随包安装到 `/usr/share/libinput`（该版本硬编码
  此目录；缺文件时会报 `failed to find data files`）。
- `[input] touch = auto` 时由 libinput 枚举触摸设备，也可写显式 `/dev/input/...`。
- libinput 只做设备和触点归一化；跟手返回/回桌面由 ldesk 的 swipe controller 完成。
- `LV_DEF_REFR_PERIOD = 16`，输入读取和渲染按 ~60Hz 调度。
- 所有加速器都是显式 `on|off`，按板子能力配置，不做 auto 探测：
  - `on`：必须调用成功；库/驱动/自检失败则 `ldesk` 启动失败退出，不回退 CPU。
  - `off`：只用 CPU。
- RGA：`on` 时运行时 dlopen 系统 `librga.so.2`（板机自带），用 RGA 做
  90/180/270 旋转和大块拷贝；启动时做非方形图案自检。板机可用
  `ldesk --check-rga` 单独验证。
- `dma_buf`：`on` 时使用 `/dev/dma_heap/system` 同时分配 LVGL 绘制缓冲和
  扫描缓冲，扫描缓冲通过 `drmPrimeFDToHandle` 挂到 DRM。RGA 旋转/拷贝走
  fd → fd，不再经过 CPU 拷贝；CPU 兜底路径会做 `DMA_BUF_IOCTL_SYNC`。
  分配/prime 失败会启动报错退出，需要 DRM 后端。
- `mpp`：编译期使用 SDK 的 `rockchip/rk_mpi.h` 等头文件，运行时
  `dlopen("librockchip_mpp.so.0")`，同样由系统加载器按
  `/opt/ldesk/lib` → 系统路径查找。`on` 时启动会探测 JPEG 解码上下文，
  失败直接报错退出。JPEG 图像走 MPP（baseline），progressive JPEG 仍走
  libjpeg-turbo。
- 视频不自己写 raw MPP 解复用/解码；优先用板机的 Rockchip ffmpeg
  （`h264_rkmpp` / `hevc_rkmpp`）。`feature/media-apps` 的播放器已经用
  ffmpeg CLI，后续在播放器里按 `ffmpeg -decoders` 的结果选择 rkmpp 解码器。
- `dma2d` / `drm_plane` / `gpu` 后端尚未实现；写成 `on` 会直接报错退出，
  CPU-only 板子保持 `off` 即可。

## 构建产物

- `build/ldesk` —— Shell 主程序(aarch64 ELF)
- `build/ldesk-app-host` —— 应用宿主进程,需部署到板机 `/usr/local/bin/`
- `build/apps/hello/` —— 示例应用(`libhello.so` + `manifest.json`)
- `build/test_conf` / `test_input` / `test_settings` —— 纯逻辑单元测试(交叉构建时不能在构建机直接运行)

## 运行时后端选择

`conf/ldesk.ini` 必须显式写死显示参数,没有 `auto` 语义:

```ini
[display]
backend  = drm          ; 只能是 drm 或 fbdev
device   = DSI-1        ; drm=connector 名;fbdev=/dev/fb0 节点
width    = 480          ; 必须与 DRM mode 完全一致,不匹配直接报错
height   = 800
rotation = 0            ; 用户视角顺时针:0/90/180/270
```

- DRM:`device` 填 connector 名(用 `modetest -c` 查),`width/height` 必须在 mode 列表中存在,否则启动失败并打印可用 mode;
- fbdev:`device` 填 `/dev/fbX`,`width/height` 必须和实际 framebuffer 一致,否则失败;
- **DPI 不是配置项**:有 EDID 从 EDID 算,没有就用 LVGL 默认值;UI 尺寸用 `[ui] scale` 控制。

其他板子的完整示例在 `conf/boards/`,复制覆盖 `conf/ldesk.ini` 即可。

配置解析是**严格模式**:未知 section/key、非法值、缺少必填项都会让 `ldesk` 直接报错退出,不再静默使用默认值。

编译时没有对应后端时,运行时选择会打印 `xxx backend not compiled in` 并退出。

## 打分发包

```bash
./scripts/pack.sh
```

生成:

```text
dist/ldesk-0.2.0-aarch64.tar
dist/ldesk-0.2.0-aarch64.tar.sha256
```

用**普通 tar,不依赖 gzip**。包内是自包含布局:

```text
ldesk-0.2.0-aarch64/
  install.sh / clean.sh / uninstall.sh   # 板机本地执行
  common.sh
  deploy.ini                             # 板机路径与策略
  files/
    bin/ldesk, bin/ldesk-app-host, bin/ldesk-cast   # cast 为调试页投屏服务
    apps/settings/libsettings.so, apps/terminal/, apps/filemgr/   # 安装到 /opt/ldesk/apps
    opt/ldesk/lang/*.ini
    opt/ldesk/wallpapers/*     # 原图 + hero/theme/thumb 派生图;原图必须是 baseline JPEG
    conf/ldesk.ini, zlog.conf, boards/, profiles/, panels/
  docs/  README.md
```

用普通用户 scp 到板机即可,脚本在板机本地用 sudo 提权访问 `/etc`、`/usr/local/bin`、`/opt`:

```bash
scp dist/ldesk-0.2.0-aarch64.tar <板机用户>@<BOARD_IP>:~/
# 在板机上:
tar -xf ~/ldesk-0.2.0-aarch64.tar -C ~/
cd ~/ldesk-0.2.0-aarch64
./install.sh          # 只安装包内新内容
./clean.sh            # 只清理旧版本安装、新版本已不再提供的路径;升级先 clean 再 install
./uninstall.sh        # 卸载
```

脚本检测到非 root 时会自动 `sudo` 重新执行;若板机没有 sudo,需手动切 root 后运行。

## 应用运行时

```ini
[apps]
dir     = /opt/ldesk/apps
runtime = process    ; inprocess | process
restart = none       ; none | restart(app-host 异常退出后最多重启 3 次)
```

`process` 模式下 Shell 会 `fork/exec` `ldesk-app-host`。默认路径 `/usr/local/bin/ldesk-app-host`,可用环境变量 `LDESK_APP_HOST` 覆盖:

```bash
LDESK_APP_HOST=/opt/ldesk/bin/ldesk-app-host ldesk /etc/ldesk/ldesk.ini
```

M4 已支持渲染、生命周期、输入转发(触摸/鼠标/键盘)、damage、resize 与有限崩溃重启。实机测试步骤见 [HARDWARE_TEST.md](HARDWARE_TEST.md)。

## 目标机 sysroot

宿主交叉工具链的 glibc 可能比板机新,导致 `GLIBC_x.xx not found`。用板机 sysroot 链接:

```bash
mkdir -p sysroot/lib sysroot/usr/lib sysroot/usr/include
rsync -aL <板机>:/usr/include/              sysroot/usr/include/
rsync -aL <板机>:/usr/lib/aarch64-linux-gnu/ sysroot/usr/lib/aarch64-linux-gnu/
rsync -aL <板机>:/lib/aarch64-linux-gnu/     sysroot/lib/aarch64-linux-gnu/

./configure --backend=drm \
            --toolchain=cmake/aarch64.cmake \
            --sysroot=$PWD/sysroot \
            --libdrm-root=$PWD/sysroot
```

验证 glibc 符号:

```bash
aarch64-linux-gnu-readelf --dyn-syms build/ldesk \
  | grep -o 'GLIBC_[0-9.]*' | sort -Vu
```

## 获取代码

```bash
git clone --recursive <仓库地址> ldesk
cd ldesk
# 若已克隆但忘了 --recursive:
git submodule update --init
```

子模块:

- `third_party/lvgl` — tag `v9.2.2`
- `third_party/zlog` — tag `1.2.20`(日志库,静态链接)
- `third_party/cjson` — tag `v1.7.18`(manifest 解析,静态链接)
- `third_party/inih` — `r56`(标准 INI 解析,BSD-3-Clause,源码集成,静态链接)

libdrm 不是子模块,按上面的 `--libdrm-root` / `--libdrm-deb` 显式提供。

## 部署

只用 tar 包,不要散拷文件。见 [打分发包](#打分发包) 与 `docs/HARDWARE_TEST.md`。

板上启动前确认显示设备未被占用:

```bash
sudo systemctl stop getty@tty1   # 视 BSP 而定
sudo ldesk /etc/ldesk/ldesk.ini
```

## 运行单元测试

纯逻辑测试可在构建机直接运行:

```bash
g++ -std=c++17 -Isrc -Iinclude -Ithird_party/inih \
    third_party/inih/ini.c tests/test_conf.cpp src/core/conf.cpp -o /tmp/test_conf && /tmp/test_conf
g++ -std=c++17 -Isrc -Iinclude tests/test_input.cpp src/input/input_event.cpp -o /tmp/test_input && /tmp/test_input
```

## 构建应用

应用只依赖 `app-sdk/include/ldesk/app.h` 与 LVGL 头文件,不链接 LVGL(符号由宿主导出):

```cmake
add_library(myapp MODULE apps/myapp/myapp.c)
target_include_directories(myapp PRIVATE third_party/lvgl app-sdk/include)
target_compile_definitions(myapp PRIVATE LV_CONF_PATH=${LV_CONF_PATH})
set_target_properties(myapp PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/apps/myapp"
    OUTPUT_NAME myapp)
```

`manifest.json` 的 `runtime_abi` 必须等于宿主 ABI(当前 1),`entry` 指向生成的 `.so`。

## 常见问题

- **DRM backend needs explicit libdrm**:按编译时配置给出 `--libdrm-root` 或 `--libdrm-deb`,或改用 `--backend=fbdev`。
- **xf86drm.h not found under ...**:`--libdrm-root` 路径不对,应指向包含 `usr/include/xf86drm.h` 的 sysroot/解包根目录。
- **板上报 `GLIBC_x.xx not found`**:工具链 glibc 比板机新,按上文用板机 sysroot 重新构建。
- **子模块目录为空**:忘了 `--recursive` 克隆或未执行 `git submodule update --init`。
- **backend init failed**:DRM 被 X/Wayland/getty 占用,或 connector 名称不匹配(`modetest -c`);fbdev 则检查 `/dev/fb0` 权限。
- **应用没有出现在启动器**:看日志中的 `app found`/`skipped`;常见原因是 `runtime_abi` 不一致、`entry` 路径不存在、manifest 非法。

## 历史决策记录

- 早期依赖 `libdrm-dev:arm64` 系统包,需要修改 apt 源添加 ports 仓库,已废弃。
- 曾尝试 meson 从源码编译 libdrm,构建机需额外装 meson,已废弃。
- 曾尝试自动扫描 SDK/sysroot 猜 libdrm 位置,对已有明确配置的开发者反而不可控,已改为显式参数。
- 现行方案:编译时显式给后端和 libdrm 来源;运行时配置选择实际后端;fbdev 保底。
