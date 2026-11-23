# SPDX-License-Identifier: MIT
# @file    aarch64.cmake
# @brief   aarch64 交叉编译工具链文件
# @note    用法: cmake -DCMAKE_TOOLCHAIN_FILE=cmake/aarch64.cmake ..
# @version 0.1.0
# @date    2026-11-23

set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR aarch64)

set(CMAKE_C_COMPILER   aarch64-linux-gnu-gcc)
set(CMAKE_CXX_COMPILER aarch64-linux-gnu-g++)

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
