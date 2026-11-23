# ldesk 构建指南

ldesk 采用**源码集成依赖**:LVGL 与 libdrm 均为 git 子模块(钉 tag),随主项目一起交叉编译并静态链接。构建机只需要 ARM64 交叉工具链,不依赖任何 arm64 系统包,**不需要修改 apt 源**。

## 环境要求

| 工具 | 安装方式(构建机,amd64) |
|---|---|
| aarch64 交叉编译器 | `sudo apt install gcc-aarch64-linux-gnu g++-aarch64-linux-gnu` |
| cmake >= 3.16 / ninja | `sudo apt install cmake ninja-build` |
| meson >= 0.59(libdrm 构建) | `pip3 install --user meson`(注意 `~/.local/bin` 在 PATH 中) |

## 获取代码

```bash
git clone --recursive <仓库地址> ldesk
cd ldesk
# 若已克隆但忘了 --recursive:
git submodule update --init
```

子模块版本:

- `third_party/lvgl` — tag `v9.2.2`
- `third_party/libdrm` — tag `libdrm-2.4.134`
- `third_party/zlog` — tag `1.2.20`(日志库,静态链接)

## 构建交叉编译

```bash
cmake -B build-aarch64 -DCMAKE_TOOLCHAIN_FILE=cmake/aarch64.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build-aarch64 -j$(nproc)
```

产物:

- `build-aarch64/ldesk` —— aarch64 ELF,**动态链接**(插件 dlopen 模型的前提,LVGL/libdrm/zlog/cJSON 静态链入)
- `build-aarch64/apps/hello/` —— 示例插件应用(`libhello.so` + `manifest.json`)

### 目标机 sysroot(重要)

宿主交叉工具链的 glibc 比较新(其符号版本 `GLIBC_2.33/2.34` 在旧系统板上无法运行)。**使用板机 sysroot 链接**后,产物符号版本与板子一致,且 dlopen 插件可用:

```bash
# 从板机同步一次(板机需有 gcc/libc6-dev):
mkdir -p sysroot/lib sysroot/usr/lib sysroot/usr/include
rsync -aL <板机>:/usr/include/            sysroot/usr/include/
rsync -aL <板机>:/usr/lib/aarch64-linux-gnu/ sysroot/usr/lib/aarch64-linux-gnu/
rsync -aL <板机>:/lib/aarch64-linux-gnu/   sysroot/lib/aarch64-linux-gnu/

# 构建时指定:
cmake -B build-aarch64 -DCMAKE_TOOLCHAIN_FILE=cmake/aarch64.cmake \
      -DLDESK_SYSROOT=$PWD/sysroot -DCMAKE_BUILD_TYPE=Release
```

验证:构建后 `aarch64-linux-gnu-readelf --dyn-syms build-aarch64/ldesk | grep -o GLIBC_[0-9.]* | sort -Vu`,最大版本应 ≤ 板机 glibc 版本。

首次构建会执行:

1. 编译 LVGL9(纯 CMake);
2. meson 交叉编译 libdrm(仅 core,禁用 intel/amdgpu 等驱动后端,产物 `libdrm.a`);
3. 编译 ldesk 并链接。

## 部署到 RK3588S

```bash
scp build-aarch64/ldesk <板子>:/usr/local/bin/
ssh <板子> mkdir -p /etc/ldesk /opt/ldesk/apps
scp conf/ldesk.conf <板子>:/etc/ldesk/ldesk.conf
scp conf/zlog.conf <板子>:/etc/ldesk/zlog.conf
scp -r build-aarch64/apps/hello <板子>:/opt/ldesk/apps/
```

板上运行前确认 DRM 未被占用(停止 X/console 桌面):

```bash
sudo systemctl stop getty@tty1   # 视 BSP 而定
sudo ldesk /etc/ldesk/ldesk.conf  # 显示 M1 测试画面
```

## 运行单元测试

配置解析测试为纯逻辑、无图形依赖,可在构建机直接验证:

```bash
g++ -std=c++17 -Isrc tests/test_conf.cpp src/core/conf.cpp -o /tmp/test_conf && /tmp/test_conf
```

## 常见问题

- **板上报 `GLIBC_x.xx not found`**:构建与部署机 glibc 版本不一致。ldesk 已全静态链接,正常不会出现;若出现,确认部署的是新构建产物。
- **`meson not found`**:CMake 配置报错说明 `~/.local/bin` 不在 PATH,`export PATH="$HOME/.local/bin:$PATH"` 后重试。
- **子模块目录为空**:忘了 `--recursive` 克隆或未执行 `git submodule update --init`。
- **板上报 backend init failed**:多为 DRM 被其他程序占用(查看 `/dev/dri/card0` 是否被 X/Wayland 持有),或 connector 名称与 `ldesk.conf` 中 `connector` 不一致(用 `modetest -c` 查看实际名称)。

## 历史决策记录

早期方案曾依赖 `libdrm-dev:arm64` 系统包,需要修改 apt 源添加 ports 仓库(archive 镜像 404,arm64 包在独立 ports 仓库),换构建机成本高,已废弃。现行方案零系统 arm64 依赖。
