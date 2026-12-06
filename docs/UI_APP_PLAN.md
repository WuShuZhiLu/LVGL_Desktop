# UI / i18n / 主题 / 应用重构计划

目标：把应用从占位 demo 变成可用的 HMI；桌面支持 i18n、深浅主题、壁纸切换；
应用生命周期按手机模型：返回退出，桌面/`−` 进后台，进程和状态保留。

## 分层

```text
services(纯数据,无 LVGL):
  conf / log / image / input_core / display / png
  sysinfo  : /proc /sys /getifaddrs,测试用 fixture
  settings : /var/lib/ldesk/settings.ini 运行时配置持久化
  i18n     : /opt/ldesk/lang/<locale>.ini 翻译,缺键回退 en_US
  theme    : dark/light 调色板(纯 uint32_t)

UI 层:
  ldesk_ui : 自写光标/滚轮/边缘手势/长按 + LVGL UI
  shell    : 桌面、dock、应用 supervisor
  app-host : 前台窗口、自写窗口 chrome、服务导出
Apps(HMI): settings / terminal / filemgr,走 app-sdk
```

## 已完成（基础）

- [x] settings / i18n / theme 服务与持久化
- [x] Shell 与 app-host 接入 i18n/theme/壁纸
- [x] CJK 子集字体（16px/28px），`LV_SYMBOL_*` 由 Montserrat 回退
- [x] 删除 hello，打包按白名单拷贝
- [x] 语言文件进包，仿真矩阵验证，单测/交叉编译/可复现打包
- [x] 交互方向确认：手势返回/桌面、鼠标右上角 `−`/`×`、dock 图标模式

## 进行中

- [x] 设置应用原型（800×480，两栏，中英 × 深浅，7 分类，动态网络/背光）
- [x] 设置应用实现:`apps/settings/settings.cpp` + `page_*.cpp`,本地字体/图标子集
- [x] 补充 i18n 键、扩展主题语义色（success/warning/danger）、重新生成字体子集
- [ ] `ldesk_sysinfo` fixture 测试与板机字段核对

## 文件管理（已实现）

原型：`prototype/filemgr/index.html`（静态可点击，无构建步骤）；生产实现：`apps/filemgr/filemgr.cpp`，字体在 `apps/filemgr/fonts/`。布局只按**物理尺寸**分两档，输入方式不参与布局：

- small（<6″，如 3.5″ 800×480）：手机布局。28px 正文、84px 行高、72px 头部目标；位置抽屉；预览占满整屏；FAB 新建。
- default（≥6″，如 800×600）：侧栏 + 表格式列表，行高 52px；预览是**居中弹窗**，不做右侧常驻栏。
- default 内按分辨率自适应：≥1000px 用 4 列列表（名称/修改时间/类型/大小），侧栏加宽、字号升档；竖屏时收窄页头动作，必要时隐藏计数/刷新。
- 复杂模式有前进/后退/上一层（真实 history 栈）。`−`/`×` 与设置一致：鼠标进入右上角才出现，工具栏向左让位；触摸隐藏，靠边缘/底部手势。
- 新建只有一个入口：手机 FAB / 桌面 `+`。打开后选择“新建文件夹 / 新建文件”。不再在更多菜单里重复“新建文件夹”。
- 更多菜单可把当前用户路径加入侧栏“收藏”，再次进入可一键打开；收藏可移除。侧栏/抽屉按“位置 / 系统 / 收藏”排列，收藏在底部；`/home` 和 `/` 固定在“位置 / 系统”，不混入收藏，也不提供收藏动作。生产应持久化收藏到设置。
- 新建文件不自动补后缀：输入什么名字就是什么名字；只有写了后缀才按后缀判断类型。无后缀是普通文件，预览显示“无法预览”。
- 普通模式只显示用户位置；默认只固定 `/home` 和系统根目录，不额外塞 XDG 快捷方式。可移动设备由 mount 发现，存在才显示；用户需要的目录自己加入收藏。不写死 `distro` 之类示例挂载点。
- Root 模式在抽屉/侧栏底部切换，开启后顶部出现 ROOT 标记。Root 模式是防误操作的 UI 保护，不是安全边界（进程仍以 root 运行）。
- 字号按 PPI 校验物理毫米；空间不足时减列、减信息，不缩字号。
- 已画出：列表、位置抽屉（默认只 /home、Root 开关）、新建菜单（文件夹/文件）、屏幕键盘/硬件键盘、居中预览（图片/文本/无法预览/上一个下一个）、Root 确认、深浅主题、中英。

实现状态：

- [x] 只按物理尺寸分 small(<6″)/default(≥6″)；default 随分辨率自适应，输入方式不选布局
- [x] 浏览、位置、系统根、收藏、可移动设备；收藏持久化到 `filemgr.favorites`
- [x] 新建文件夹 / 新建文件，名称不清洗、不自动补后缀
- [x] 图片与文本预览、上一个/下一个、Esc/Enter、无法预览提示
- [x] 重命名、删除、刷新、真实前进/后退 history
- [x] Root 模式确认与顶部标记，关闭后回到用户目录
- [x] 中英/深浅主题；鼠标右上角 `−`/`×`；边缘返回、底部上滑回桌面
- [ ] 复制 / 移动 / 搜索
- [ ] 缩略图缓存
- [x] 全量 CJK：本地子集主字体 + FreeType / Noto Sans SC 回退
- [ ] 实机触摸 / 鼠标 / 键盘核对

## 生命周期与输入（先于系统栏/最近任务）

- [ ] Shell 从阻塞 `waitpid` 改为 supervisor
- [ ] Shell ↔ app-host 控制通道：`background` / `resume` / `exit`
- [ ] 后台释放 DRM master/input，进程保留；恢复重绘或 `suspend/resume`
- [ ] 板机 spike：DRM master 切走再切回，验证原地恢复
- [ ] 自写光标与 hover，顶部右侧 `−`/`×`
- [ ] 滚轮事件接入列表/详情滚动
- [ ] 边缘手势：左右返回，底部上滑回桌面
- [ ] 屏幕键盘公共组件（目前设置密码页先用 LVGL keyboard）
- [ ] Dock 响应式尺寸、运行圆点、长按 `×`、超宽横向滚动

## 渲染与加速（后续计划）

当前 Shell/app-host 使用 DRM dumb buffer + LVGL 软件渲染;`[accel]` 配置项已解析但
尚未接入。后续独立排期：

1. GBM/DMA-BUF surface,避免每帧 CPU 拷贝;
2. RGA 做图片缩放/旋转/合成(壁纸、缩略图、damage 块);
3. DRM overlay plane 承载光标/状态条等小面积更新;
4. 以 800×480 滚动/壁纸切换为基准做 trace,再决定 GPU 是否值得引入。

在此之前不要宣称硬件加速生效。

## 应用转场

- [x] 应用启动前保留 Shell 最后一帧,不再先提交一块黑色 dumb buffer;
- [x] app-host 用当前壁纸做底,应用内容 200ms fade + 轻微 scale 进入;
- [x] 关闭应用先 150ms fade 到壁纸,Shell 恢复上一帧桌面;
- [x] 桌面启动时壁纸 220ms fade-in;
- [ ] 真正的合成器 cross-fade(截取 Shell/app 最后一帧,共享缓冲)留给 supervisor/GBM 阶段。

## 图片编解码

已换成 **zlib + libpng + libjpeg-turbo**，源码在 `third_party/`，静态链接：

- 覆盖 baseline/progressive JPEG、常见 PNG；
- `ldesk_image_decode/cover/scale` 返回统一 `ldesk_status_t`；LVGL `S:` 路径解码同样走
  libpng/libjpeg-turbo（`LV_USE_LIBPNG`/`LV_USE_LIBJPEG_TURBO`）；
- 尚未读取 EXIF Orientation；缩放/裁切仍在 CPU 上做；
- 目前没有缩略图缓存，壁纸页/多次重建会重复解码。

后续按优先级排期：

1. **P1：EXIF Orientation + 缩略图缓存**
   - 按 `path + mtime + 目标尺寸` 缓存；
   - 限制内存/磁盘上限。
2. **P2：接 Rockchip MPP + RGA**
   - MPP 硬解 JPEG，RGA 做 cover 缩放/裁切/旋转，输出 DMA-BUF；
   - 与 GBM/DMA-BUF surface 一起做零拷贝；
   - 保留 CPU 路径作为回退。
3. **P3：缩略图缓存**
   - 按 `path + mtime + 目标尺寸` 缓存，落盘到 `/var/lib/ldesk/cache/wallpapers/`；
   - 限制内存/磁盘上限，启动时后台生成；
   - 壁纸切换不重复解码原图。
4. **P4（可选）**：WebP/AVIF/HEIC 支持，按实际用户素材决定。

验收用例：1×1、竖图/横图/方图、progressive/baseline、EXIF 1–8、带 alpha PNG、
8K 大图；都必须 cover 到 800×480，不能只取左上角，不能黑屏；记录首次解码耗时
和峰值内存。

## 设置页信息架构

| 分类 | 内容 | 数据/交互 |
| --- | --- | --- |
| 显示 | 亮度、逻辑/物理分辨率、旋转、连接器、后端 | 亮度 sysfs；其余只读 |
| 主题 | 深色/浅色大预览 | 立即预览，持久化 |
| 壁纸 | 当前大预览 + 缩略图 | 立即预览，返回桌面生效 |
| 语言 | 中文 / English 原生名称 | 立即切换文案和字体 |
| 硬件 | CPU/GPU/NPU、温度、内存、存储 | 1s 刷新，离开停表 |
| 网络 | 接口/IP/MAC/SSID/信号/网关/DNS | `nmcli`；可扫描/连接/断开/忘记 |
| 关于 | ldesk 版本/ABI/构建/内核/uptime/配置路径 | 只读 |

网络项按 `[network] backend` 动态出现；亮度行按 `[backlight] device` 动态出现。
读不到的数据显示“—”，不编造。设置应用自己的版本在侧栏 ⓘ；关于页的版本是
ldesk 系统版本，两者独立。

## 设置阶段

1. 原型：7 页、假数据、中英 × 深浅，确认布局与交互。
   已产出 `prototype/settings/`（打开 `index.html`，控件在右侧），待确认。
2. 框架 + 显示/主题/壁纸/语言/关于。
3. 硬件页 + `ldesk_sysinfo`。
4. 网络页只读，再实现管理。
5. 后台 supervisor 单独 spike，不阻塞设置。

## 终端设计

复用 Settings 的视觉语言,但不做侧栏/多页面。字号和触控目标按物理尺寸切换:

- small(<6″):header 84、tabs 60、输入行 64、键盘 200；标题 28、等宽 20。
- default(≥6″) 800×600:header 56、tabs 40、输入行 52、键盘 210；正文 16、等宽 14；
  左侧 220px 会话栏 + 右侧终端卡片。
- default 宽屏(≥1000px，如 1280×800):header 64、tabs 44、输入行 56；标题 28、等宽 20；
  会话栏 260px。default 竖屏窄宽度会话栏缩到 180px。
- 顶部:品牌 mark + “终端” + 当前 tab 的 cwd/运行状态 pill + `ⓘ`；
  鼠标存在时右上角悬停出现 `−`/`×`，键盘/触摸不改变布局。
- 多页签栏:最多 4 个 tab,活动 tab 用 accent-soft,`+` 新建,标签内 `×` 关闭。
- 一个全宽终端卡片:等宽输出 + 底部输入行；输入行为 `$` + 单行 textarea +
  `键盘` + `运行`；无物理键盘时点输入行自动弹出 LVGL 屏幕键盘。
- 输出区只放命令和输出，不放版本号；应用版本在头部 `ⓘ` 弹窗，ldesk 系统版本
  在设置→关于。
- 关闭/返回沿用边缘滑动与底部上滑手势。

执行模型是**行式命令**:`/bin/sh -c`,stdout/stderr 通过非阻塞 pipe 在 LVGL timer
里流式追加;每个 tab 独立 cwd/输出;内置 `cd`、`clear`、`exit`;输入重定向到
`/dev/null`,因此不适合 vim/top 这类全屏交互程序。后续需要 PTY + 终端转义解析
再升级为完整终端。

## 其他应用

- [x] filemgr：真实目录浏览 + 图片/文本预览 + 文件操作 + 收藏/Root/历史
- [x] terminal：行式 shell、多页签、输入/输出区、屏幕键盘、应用版本入口
  （PTY/全屏 curses 后续）
- [x] 各应用头部 `ⓘ`：显示应用名 + 应用版本；不混用 ldesk 版本
- [ ] 应用图标统一重绘（当前 PNG 为占位）

## 已知限制

- UI 字体仍是按语言文件生成的子集；FreeType 用包内 `NotoSansSC-Regular.ttf`
  兜底任意 CJK。字体文件约 11 MB，已计入包体积。
- 某些极少数非 CJK 字符或 Emoji 仍可能缺字；后续可加符号字体回退。
- 后台 DRM 恢复未在板机验证。
- 网络管理依赖板机 NetworkManager/nmcli；背光依赖具体 sysfs。
- 文件管理已实现浏览、新建、重命名、删除、预览、收藏、Root 和 history；
  复制/移动/搜索、缩略图缓存尚未实现；`复制路径` 写入
  `$XDG_RUNTIME_DIR/ldesk-clipboard`（无该变量时 `/tmp/ldesk-clipboard`），
  尚未接入系统级剪贴板。
- `−`/`×` 目前都请求关闭应用；真正的后台/恢复要等 lifecycle 控制通道。
- Settings 已按原型拆成 LVGL 多文件实现；原型仍保留为视觉参考。

- 输入后端固定 libinput（包内 `/opt/ldesk/lib`），无 evdev 回退；`touch = auto`
  由 libinput 枚举。边缘返回/底部回桌面由文件管理内置的跟手 swipe controller 完成。
