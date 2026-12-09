# ldesk

ldesk 是一个面向嵌入式 Linux 的**轻量级多进程桌面/应用平台**。

- **Shell**:独占 DRM/KMS、输入、合成、任务栏/启动器、应用生命周期与包管理。
- **app-host**:每个应用一个进程,自带 LVGL 实例,渲染到共享内存 surface。
- **单前台应用**:不做多窗口/浮动窗口;任务栏 + 启动器即可。
- **设备无关**:DRM/KMS + evdev,CPU 合成保底;分辨率、旋转、DPI 运行时协商。
- **加速现状**:DRM/KMS 双缓冲已用;RGA / DRM overlay / GPU 合成尚未接入,
  当前为 LVGL 软件渲染 + dumb buffer 直出(见 docs/UI_APP_PLAN.md)。
- **应用可升级**:manifest + `.so` + 版本目录 + 原子切换/回滚。

当前状态:**M4 已完成**。Settings 已按 800×480 原型落地;桌面和全部应用只分
small(<6″)/default(≥6″) 两种布局,default 随分辨率和横竖屏自适应,鼠标/键盘只控制
右上角悬停窗口按钮。Files 含位置/收藏/预览/新建/Root/历史;
图片编解码已换成 zlib + libpng + libjpeg-turbo(渐进式 JPEG),CJK 用本地子集 + FreeType 全量回退;MPP/RGA 和缩略图缓存列入后续计划
(见 `docs/UI_APP_PLAN.md`)。M3:应用运行时抽象、manifest/ABI 校验、配置 profile、surface/IPC 协议、DRM 双缓冲/page flip、集中 evdev 输入;显示后端支持 DRM/framebuffer,依赖显式配置。M4:`ldesk-app-host` + UDS IPC + memfd surface + `ProcessRuntime` + canvas 合成 + 触摸/鼠标/键盘转发 + damage + resize + 崩溃重启。下一步 M5:应用包、签名、原子升级/回滚、沙箱。实机测试见 `docs/HARDWARE_TEST.md`。

## 文档

- [架构设计](docs/ARCHITECTURE.md)
- [控制面协议](docs/PROTOCOL.md)
- [构建与部署](docs/BUILD.md)
- [实机验证](docs/HARDWARE_TEST.md)

## 目录

```text
src/
  core/         配置、日志
  display/      显示后端(DRM/KMS)
  compositor/   surface 格式与布局
  app/          应用注册表、运行时、生命周期
  ipc/          Shell ↔ app-host 协议
  shell/        任务栏、启动器
app-sdk/        应用 SDK(ABI 头文件)
apps/           应用(Settings / Terminal / Files / Images / Media)
conf/           默认配置、设备/面板 profile
docs/           设计文档
tests/          纯逻辑单元测试
```

## 快速构建

```bash
git clone --recursive <repo> ldesk
cd ldesk
cmake -B build-aarch64 -DCMAKE_TOOLCHAIN_FILE=cmake/aarch64.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build-aarch64 -j$(nproc)
```

依赖版本、sysroot、部署与故障排查见 [BUILD.md](docs/BUILD.md)。

## 应用 ABI

```c
#include <ldesk/app.h>

int  ldesk_app_main(lv_obj_t *parent);
void ldesk_app_deinit(void);   /* 可选,用于清理 timer/fd */
```

`manifest.json` 需声明 `runtime_abi`(当前为 1)与 `entry`。示例见 `apps/settings/`。
