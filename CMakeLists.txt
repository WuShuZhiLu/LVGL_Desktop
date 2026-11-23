# SPDX-License-Identifier: MIT
# @file    CMakeLists.txt
# @brief   ldesk 顶层构建脚本
# @note    交叉编译: cmake -B build-aarch64 -DCMAKE_TOOLCHAIN_FILE=cmake/aarch64.cmake \
#                           -DCMAKE_BUILD_TYPE=Release
#          依赖均为源码集成,见 docs/BUILD.md
# @version 0.1.0
# @date    2026-11-23

cmake_minimum_required(VERSION 3.16)
project(ldesk VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(LDESK_BUILD_TESTS "build unit tests" ON)

include(GNUInstallDirs)  # 供 zlog 子目录使用 CMAKE_INSTALL_INCLUDEDIR 等变量

find_package(Threads REQUIRED)

# ---- 依赖: LVGL9 (git submodule, 钉 v9.2.2) ----
set(LV_CONF_PATH "${CMAKE_CURRENT_SOURCE_DIR}/conf/lv_conf.h" CACHE STRING "" FORCE)
set(LV_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(LV_BUILD_DEMOS OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/lvgl)

# ---- 依赖: zlog (git submodule, 钉 1.2.20, 静态目标 zlog_s) ----
add_subdirectory(third_party/zlog/src zlog-build)

# ---- 依赖: cJSON (git submodule, 钉 v1.7.18, manifest 解析) ----
add_library(cjson STATIC third_party/cjson/cJSON.c)
target_include_directories(cjson PUBLIC third_party/cjson)

# ---- 依赖: libdrm (git submodule, 钉 libdrm-2.4.134, meson 交叉编译为静态库) ----
find_program(MESON_EXECUTABLE meson)
if(NOT MESON_EXECUTABLE)
    message(FATAL_ERROR "meson not found, see docs/BUILD.md")
endif()

set(LIBDRM_INSTALL_DIR "${CMAKE_BINARY_DIR}/libdrm-install")
string(TOLOWER "${CMAKE_BUILD_TYPE}" LIBDRM_BUILDTYPE)
if(LIBDRM_BUILDTYPE STREQUAL "")
    set(LIBDRM_BUILDTYPE debug)
endif()

# 生成 meson 交叉配置文件(编译器跟随 CMAKE 工具链设置)
file(WRITE "${CMAKE_BINARY_DIR}/libdrm-cross.txt"
"[binaries]
c = '${CMAKE_C_COMPILER}'
cpp = '${CMAKE_CXX_COMPILER}'

[host_machine]
system = 'linux'
cpu_family = 'aarch64'
cpu = 'aarch64'
endian = 'little'
")

include(ExternalProject)
ExternalProject_Add(libdrm
    SOURCE_DIR        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/libdrm"
    BINARY_DIR        "${CMAKE_BINARY_DIR}/libdrm-build"
    CONFIGURE_COMMAND ${MESON_EXECUTABLE} setup <BINARY_DIR> <SOURCE_DIR>
                      --cross-file "${CMAKE_BINARY_DIR}/libdrm-cross.txt"
                      --default-library=static
                      --buildtype ${LIBDRM_BUILDTYPE}
                      --prefix "${LIBDRM_INSTALL_DIR}"
                      -Dintel=disabled -Dradeon=disabled -Damdgpu=disabled
                      -Dnouveau=disabled -Dvmwgfx=disabled
                      -Dtests=false -Dman-pages=disabled
    BUILD_COMMAND     ninja -C <BINARY_DIR>
    INSTALL_COMMAND   ninja -C <BINARY_DIR> install
)

# ---- 后端开关 ----
set(LDESK_HAS_DRM 1)

# ---- ldesk 主程序 ----
add_executable(ldesk
    src/main.cpp
    src/core/conf.cpp
    src/core/log.cpp
    src/core/app_mgr.cpp
    src/shell/shell.cpp
    src/backend/drm/drm_backend.cpp
)
target_include_directories(ldesk PRIVATE
    src
    src/backend
    src/backend/drm
    ${LIBDRM_INSTALL_DIR}/include
    ${LIBDRM_INSTALL_DIR}/include/libdrm
    ${CMAKE_CURRENT_BINARY_DIR}
)
target_compile_definitions(ldesk PRIVATE
    LDESK_HAS_DRM=${LDESK_HAS_DRM}
    LDESK_VERSION="${PROJECT_VERSION}"
)
target_link_libraries(ldesk PRIVATE lvgl::lvgl zlog_s cjson Threads::Threads)
add_dependencies(ldesk libdrm)
target_link_libraries(ldesk PRIVATE "${LIBDRM_INSTALL_DIR}/lib/libdrm.a")
# 导出符号供插件 dlopen 解析;动态链接是插件模型的前提
target_link_options(ldesk PRIVATE -rdynamic)

# ---- 单元测试(仅 conf 解析,不依赖图形) ----
if(LDESK_BUILD_TESTS)
    add_executable(test_conf
        tests/test_conf.cpp
        src/core/conf.cpp
    )
    target_include_directories(test_conf PRIVATE src)
    enable_testing()
    add_test(NAME conf COMMAND test_conf)
endif()

# ---- 插件应用(MODULE,LVGL 符号由宿主导出) ----
add_library(hello MODULE apps/hello/hello.c)
target_include_directories(hello PRIVATE third_party/lvgl)
target_compile_definitions(hello PRIVATE LV_CONF_PATH=${LV_CONF_PATH})
set_target_properties(hello PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/apps/hello"
    OUTPUT_NAME hello
)
add_custom_command(TARGET hello POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/apps/hello/manifest.json"
            "${CMAKE_BINARY_DIR}/apps/hello/manifest.json"
)
