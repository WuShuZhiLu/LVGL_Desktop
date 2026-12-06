# SPDX-License-Identifier: MIT
# @file    sdk-aarch64.cmake
# @brief   LubanCat SDK 交叉工具链(Arm GNU 10.3-2021.07)
# @note    用法: ./configure --sdk=<dir> --toolchain=cmake/sdk-aarch64.cmake
#          或: cmake -B build -DCMAKE_TOOLCHAIN_FILE=cmake/sdk-aarch64.cmake \
#                     -DLDESK_SDK=<dir> -DCMAKE_BUILD_TYPE=Release
# @version 0.2.0
# @date    2026-11-23

set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR aarch64)

# SDK 根目录必须由 configure --sdk=<dir> 或 -DLDESK_SDK=<dir> 显式给出。
# 环境变量作为 try_compile 子进程的后备(子进程不继承 cache 变量,但继承环境)。
if(NOT LDESK_SDK)
    set(LDESK_SDK "$ENV{LDESK_SDK}")
endif()
if(NOT LDESK_SDK)
    message(FATAL_ERROR
        "LDESK_SDK not set. Pass --sdk=<dir> to ./configure, "
        "or -DLDESK_SDK=<dir> to cmake.")
endif()
get_filename_component(LDESK_SDK "${LDESK_SDK}" ABSOLUTE)

set(SDK_TC "${LDESK_SDK}/prebuilts/gcc/linux-x86/aarch64/gcc-arm-10.3-2021.07-x86_64-aarch64-none-linux-gnu")
if(NOT EXISTS "${SDK_TC}/bin/aarch64-none-linux-gnu-gcc")
    message(FATAL_ERROR "SDK toolchain not found: ${SDK_TC}")
endif()

set(CMAKE_C_COMPILER   "${SDK_TC}/bin/aarch64-none-linux-gnu-gcc")
set(CMAKE_CXX_COMPILER "${SDK_TC}/bin/aarch64-none-linux-gnu-g++")

# 可选:目标机 sysroot(不设则用工具链自带 glibc 2.33 基线)
if(LDESK_SYSROOT)
    set(CMAKE_SYSROOT "${LDESK_SYSROOT}")
endif()

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
