# 架构重构计划(确认版)

目标:**Shell 是主体,LVGL 只负责 UI 绘制;共享能力解耦成服务层,服务层不依赖 LVGL。**

## 分层

```text
Apps(HMI): settings / terminal / filemgr / imageviewer / mediaplayer
  └─ app-sdk
Shell: AppManager / ProcessRuntime / UI Framework(LVGL glue)
Services(纯 C/C++,无 LVGL): conf / log / image / input-core / display
HAL: DRM/KMS, evdev, ALSA, memfd
```

## 待办

### P0 数据结构与边界
- [ ] `core/types.h`:`RawImage{w,h,bpp,data}`、`DisplayInfo`、`InputEvent`
- [ ] 服务层禁止出现 `lv_*` 类型和 `#include <lvgl.h>`

### P1 图片服务
- [ ] `ldesk_image` API 改为 `ldesk_image_decode(path, RawImage*)`(返回纯数据)
- [ ] PNG/JPG 解码已统一为 libpng/libjpeg-turbo(LVGL `S:` 路径走内置适配),缓存由服务层管理
- [ ] UI 层新增 `Image` 包装:RawImage → `lv_image_dsc_t`
- [ ] Shell 图标/壁纸走 UI 包装,不再直接拿 descriptor

### P2 输入分层
- [x] `ldesk_input_core`:`input_event` + `libinput_backend`,纯服务,无 LVGL
- [ ] `ldesk_ui`:`input_router`(LVGL indev)+ Theme + Widgets
- [ ] Shell/app-host 分别链接对应库

### P3 显示与截图解耦
- [ ] `ldesk_display` 只保留后端接口/DRM/fbdev/factory
- [ ] PNG writer 独立服务 `ldesk_png`(已完成)
- [ ] 截图逻辑移出显示后端,作为独立服务调用

### P4 应用统一为 HMI app
- [ ] 四个现有应用保持 manifest 驱动,无特殊代码分支
- [ ] dock 固定位/优先级只看 manifest 字段
- [x] imageviewer/mediaplayer 已按同一 manifest + `.so` pattern 添加

### P5 自测
- [ ] `ldesk_sim` 主机仿真:改 UI 先本地出 PNG 自查
- [ ] 每次改动后:仿真截图 + 交叉编译 + 单元测试 + 打包

## 当前状态
P0/P1/P2 进行中。
