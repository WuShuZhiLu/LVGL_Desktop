# SPDX-License-Identifier: MIT
# @file    CMakeLists.txt
# @brief   ldesk 顶层构建脚本
# @note    交叉编译: cmake -B build-aarch64 -DCMAKE_TOOLCHAIN_FILE=cmake/aarch64.cmake \
#                           -DCMAKE_BUILD_TYPE=Release
#          依赖均为源码集成,见 docs/BUILD.md
# @version 0.1.0
# @date    2026-11-23

cmake_minimum_required(VERSION 3.16)
project(ldesk VERSION 0.2.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# ---- 构建信息(版本/时间/机器/git) ----
string(TIMESTAMP LDESK_BUILD_DATE "%Y-%m-%d %H:%M:%S")
execute_process(COMMAND hostname OUTPUT_VARIABLE LDESK_BUILD_HOST
                OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
execute_process(COMMAND whoami OUTPUT_VARIABLE LDESK_BUILD_USER
                OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
execute_process(COMMAND git rev-parse --abbrev-ref HEAD
                WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
                OUTPUT_VARIABLE LDESK_GIT_BRANCH
                OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
execute_process(COMMAND git rev-parse --short HEAD
                WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
                OUTPUT_VARIABLE LDESK_GIT_COMMIT
                OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
execute_process(COMMAND git status --porcelain --untracked-files=no
                WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
                OUTPUT_VARIABLE LDESK_GIT_STATUS
                OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(LDESK_GIT_STATUS STREQUAL "")
    set(LDESK_GIT_DIRTY "clean")
else()
    set(LDESK_GIT_DIRTY "dirty")
endif()
if(LDESK_BUILD_HOST STREQUAL "")
    set(LDESK_BUILD_HOST "unknown")
endif()
if(LDESK_BUILD_USER STREQUAL "")
    set(LDESK_BUILD_USER "unknown")
endif()
if(LDESK_GIT_BRANCH STREQUAL "")
    set(LDESK_GIT_BRANCH "unknown")
endif()
if(LDESK_GIT_COMMIT STREQUAL "")
    set(LDESK_GIT_COMMIT "unknown")
endif()
configure_file("${CMAKE_CURRENT_SOURCE_DIR}/cmake/build_info.h.in"
               "${CMAKE_CURRENT_BINARY_DIR}/ldesk_build_info.h" @ONLY)

option(LDESK_BUILD_TESTS "build unit tests" ON)
option(LDESK_BUILD_SIM "build native LVGL shell simulator" OFF)

include(GNUInstallDirs)  # 供 zlog 子目录使用 CMAKE_INSTALL_INCLUDEDIR 等变量

find_package(Threads REQUIRED)

# ---- 依赖: LVGL9 (git submodule, 钉 v9.2.2) ----
set(LV_CONF_PATH "${CMAKE_CURRENT_SOURCE_DIR}/conf/lv_conf.h" CACHE STRING "" FORCE)
set(LV_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(LV_BUILD_DEMOS OFF CACHE BOOL "" FORCE)
# LVGL's CMake options are named LV_CONF_BUILD_DISABLE_*; the LV_BUILD_* values
# above are lv_conf macros and do not control target generation.
set(LV_CONF_BUILD_DISABLE_EXAMPLES ON CACHE BOOL "" FORCE)
set(LV_CONF_BUILD_DISABLE_DEMOS ON CACHE BOOL "" FORCE)
set(FT_DISABLE_ZLIB TRUE CACHE BOOL "" FORCE)
set(FT_DISABLE_BZIP2 TRUE CACHE BOOL "" FORCE)
set(FT_DISABLE_PNG TRUE CACHE BOOL "" FORCE)
set(FT_DISABLE_HARFBUZZ TRUE CACHE BOOL "" FORCE)
set(FT_DISABLE_BROTLI TRUE CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/freetype EXCLUDE_FROM_ALL)
add_subdirectory(third_party/lvgl)
target_link_libraries(lvgl PUBLIC freetype)

# ---- 依赖: zlog (git submodule, 钉 1.2.20, 静态目标 zlog_s) ----
# zlog 的 CMake 把此变量直接拼进链接参数(其布尔语义未被使用,历史为空);
# 老式分离 libpthread 的工具链(如 SDK gcc10/glibc2.33)下需显式指定
set(CMAKE_THREAD_PREFER_PTHREAD "-lpthread")
add_subdirectory(third_party/zlog/src zlog-build)

# ---- 依赖: inih (BSD-3-Clause,标准 INI 解析) ----
add_library(inih STATIC third_party/inih/ini.c)
target_include_directories(inih PUBLIC third_party/inih)

# ---- 依赖: cJSON (git submodule, 钉 v1.7.18, manifest 解析) ----
add_library(cjson STATIC third_party/cjson/cJSON.c)
target_include_directories(cjson PUBLIC third_party/cjson)

# ---- 显示后端:显式配置,不做自动探测/猜测 ----
#   -DLDESK_DISPLAY_BACKEND=drm   需要 -DLDESK_LIBDRM_ROOT=<sysroot/解包目录>
#                                 或 -DLDESK_LIBDRM_DEB=<libdrm-dev arm64 deb>
#   -DLDESK_DISPLAY_BACKEND=fbdev 不需要 libdrm
# fbdev 后端总是编译,运行时可用 conf.display.backend 切换
set(LDESK_DISPLAY_BACKEND "drm" CACHE STRING "display dependency to build for: drm|fbdev")
set_property(CACHE LDESK_DISPLAY_BACKEND PROPERTY STRINGS drm fbdev)
set(LDESK_LIBDRM_ROOT "" CACHE PATH "directory containing xf86drm.h and libdrm.a")
set(LDESK_LIBDRM_DEB "" CACHE FILEPATH "libdrm-dev arm64 .deb (alternative to LIBDRM_ROOT)")
set(LDESK_HAS_FBDEV 1)

set(LIBDRM_INCLUDE_DIRS "")
set(LIBDRM_LIBRARY "")
set(LDESK_HAS_DRM 0)

if(LDESK_DISPLAY_BACKEND STREQUAL "drm")
    if(LDESK_LIBDRM_ROOT)
        get_filename_component(LIBDRM_ROOT "${LDESK_LIBDRM_ROOT}" ABSOLUTE)
        if(EXISTS "${LIBDRM_ROOT}/usr/include/xf86drm.h")
            set(LIBDRM_INC "${LIBDRM_ROOT}/usr/include")
        elseif(EXISTS "${LIBDRM_ROOT}/include/xf86drm.h")
            set(LIBDRM_INC "${LIBDRM_ROOT}/include")
        else()
            message(FATAL_ERROR "xf86drm.h not found under ${LIBDRM_ROOT}")
        endif()

        foreach(libdir IN ITEMS
                "${LIBDRM_ROOT}/usr/lib/aarch64-linux-gnu"
                "${LIBDRM_ROOT}/lib/aarch64-linux-gnu"
                "${LIBDRM_ROOT}/usr/lib64" "${LIBDRM_ROOT}/usr/lib" "${LIBDRM_ROOT}/lib")
            if(EXISTS "${libdir}/libdrm.a")
                set(LIBDRM_LIBRARY "${libdir}/libdrm.a")
                break()
            elseif(EXISTS "${libdir}/libdrm.so")
                set(LIBDRM_LIBRARY "${libdir}/libdrm.so")
                break()
            endif()
        endforeach()
        if(NOT LIBDRM_LIBRARY)
            message(FATAL_ERROR "libdrm.a or libdrm.so not found under ${LIBDRM_ROOT}")
        endif()
        set(LIBDRM_INCLUDE_DIRS "${LIBDRM_INC}" "${LIBDRM_INC}/libdrm")
    elseif(LDESK_LIBDRM_DEB)
        find_program(DPKG_DEB_EXECUTABLE dpkg-deb)
        if(NOT DPKG_DEB_EXECUTABLE)
            message(FATAL_ERROR "dpkg-deb not found, required to extract ${LDESK_LIBDRM_DEB}")
        endif()
        if(NOT EXISTS "${LDESK_LIBDRM_DEB}")
            message(FATAL_ERROR "libdrm deb not found: ${LDESK_LIBDRM_DEB}")
        endif()
        set(LIBDRM_EXTRACT_ROOT "${CMAKE_BINARY_DIR}/libdrm-sdk-root")
        file(MAKE_DIRECTORY "${LIBDRM_EXTRACT_ROOT}")
        execute_process(
            COMMAND "${DPKG_DEB_EXECUTABLE}" -x "${LDESK_LIBDRM_DEB}" "${LIBDRM_EXTRACT_ROOT}"
            RESULT_VARIABLE LIBDRM_EXTRACT_RESULT)
        if(NOT LIBDRM_EXTRACT_RESULT EQUAL 0)
            message(FATAL_ERROR "failed to extract ${LDESK_LIBDRM_DEB}")
        endif()
        set(LIBDRM_INCLUDE_DIRS
            "${LIBDRM_EXTRACT_ROOT}/usr/include"
            "${LIBDRM_EXTRACT_ROOT}/usr/include/libdrm")
        set(LIBDRM_LIBRARY "${LIBDRM_EXTRACT_ROOT}/usr/lib/aarch64-linux-gnu/libdrm.a")
        if(NOT EXISTS "${LIBDRM_LIBRARY}")
            message(FATAL_ERROR "libdrm.a not found inside ${LDESK_LIBDRM_DEB}")
        endif()
    else()
        message(FATAL_ERROR
            "DRM backend needs explicit libdrm: "
            "pass -DLDESK_LIBDRM_ROOT=<dir> or -DLDESK_LIBDRM_DEB=<file>, "
            "or use -DLDESK_DISPLAY_BACKEND=fbdev")
    endif()
    set(LDESK_HAS_DRM 1)
elseif(LDESK_DISPLAY_BACKEND STREQUAL "fbdev")
    message(STATUS "display: framebuffer backend, no libdrm required")
else()
    message(FATAL_ERROR "invalid LDESK_DISPLAY_BACKEND=${LDESK_DISPLAY_BACKEND}")
endif()
message(STATUS "display backends: drm=${LDESK_HAS_DRM}, fbdev=${LDESK_HAS_FBDEV}")

# ---- 可选加速: Rockchip RGA (dlopen, 不产生硬链接依赖) ----
set(LDESK_RGA_ROOT "" CACHE PATH "RGA sysroot containing usr/include/rga/im2d.h")
set(LDESK_HAS_RGA 0)
set(RGA_INCLUDE_DIR "")
if(LDESK_HAS_DRM)
    if(NOT LDESK_RGA_ROOT AND LDESK_SDK)
        if(EXISTS "${LDESK_SDK}/ubuntu22.04/binary/usr/include/rga/im2d.h")
            set(LDESK_RGA_ROOT "${LDESK_SDK}/ubuntu22.04/binary")
        elseif(EXISTS "${LDESK_SDK}/ubuntu20.04/binary/usr/include/rga/im2d.h")
            set(LDESK_RGA_ROOT "${LDESK_SDK}/ubuntu20.04/binary")
        endif()
    endif()
    if(LDESK_RGA_ROOT)
        if(EXISTS "${LDESK_RGA_ROOT}/usr/include/rga/im2d.h")
            set(RGA_INCLUDE_DIR "${LDESK_RGA_ROOT}/usr/include/rga")
        elseif(EXISTS "${LDESK_RGA_ROOT}/include/rga/im2d.h")
            set(RGA_INCLUDE_DIR "${LDESK_RGA_ROOT}/include/rga")
        endif()
    endif()
    if(RGA_INCLUDE_DIR)
        set(LDESK_HAS_RGA 1)
        message(STATUS "accel: RGA headers ${RGA_INCLUDE_DIR} (runtime dlopen)")
    else()
        message(STATUS "accel: RGA headers not found, CPU path only")
    endif()
endif()

# ---- 可选加速: Rockchip MPP (编译期头文件,运行时 dlopen 系统库) ----
set(LDESK_MPP_ROOT "" CACHE PATH "MPP sysroot containing usr/include/rockchip/rk_mpi.h")
set(LDESK_HAS_MPP 0)
set(MPP_INCLUDE_DIR "")
if(NOT LDESK_MPP_ROOT AND LDESK_SDK)
    if(EXISTS "${LDESK_SDK}/ubuntu22.04/binary/usr/include/rockchip/rk_mpi.h")
        set(LDESK_MPP_ROOT "${LDESK_SDK}/ubuntu22.04/binary")
    elseif(EXISTS "${LDESK_SDK}/ubuntu20.04/binary/usr/include/rockchip/rk_mpi.h")
        set(LDESK_MPP_ROOT "${LDESK_SDK}/ubuntu20.04/binary")
    endif()
endif()
if(LDESK_MPP_ROOT)
    if(EXISTS "${LDESK_MPP_ROOT}/usr/include/rockchip/rk_mpi.h")
        set(MPP_INCLUDE_DIR "${LDESK_MPP_ROOT}/usr/include/rockchip")
    elseif(EXISTS "${LDESK_MPP_ROOT}/include/rockchip/rk_mpi.h")
        set(MPP_INCLUDE_DIR "${LDESK_MPP_ROOT}/include/rockchip")
    endif()
endif()
if(MPP_INCLUDE_DIR)
    set(LDESK_HAS_MPP 1)
    message(STATUS "accel: MPP headers ${MPP_INCLUDE_DIR} (runtime dlopen)")
else()
    message(STATUS "accel: MPP headers not found, CPU image decode only")
endif()

# ---- 日志库 ----
add_library(ldesk_log STATIC src/core/log.cpp src/core/status.cpp src/core/crash.cpp)
target_include_directories(ldesk_log PUBLIC include app-sdk/include third_party/zlog/src)
target_link_libraries(ldesk_log PUBLIC zlog_s)

# ---- PNG 写入器 ----
add_library(ldesk_png STATIC src/util/png_writer.cpp)
target_include_directories(ldesk_png PUBLIC include)

# ---- 运行时设置 / 多语言 / 主题(纯数据) ----
add_library(ldesk_settings STATIC src/core/settings.cpp)
target_include_directories(ldesk_settings PUBLIC app-sdk/include)

add_library(ldesk_i18n STATIC src/core/i18n.cpp)
target_include_directories(ldesk_i18n PUBLIC app-sdk/include)

add_library(ldesk_theme STATIC src/core/theme.cpp)
target_include_directories(ldesk_theme PUBLIC app-sdk/include)
target_link_libraries(ldesk_theme PUBLIC ldesk_settings)

add_library(ldesk_backlight STATIC src/core/backlight.cpp)
target_include_directories(ldesk_backlight PUBLIC app-sdk/include)
target_link_libraries(ldesk_backlight PUBLIC ldesk_settings)

add_library(ldesk_sysinfo STATIC src/core/sysinfo.cpp)
target_include_directories(ldesk_sysinfo PUBLIC app-sdk/include)

# ---- 可选 2D 加速库(不依赖 LVGL/DRM,可被显示与图片层共用) ----
add_library(ldesk_accel STATIC src/display/drm/rga_blitter.cpp)
target_include_directories(ldesk_accel PUBLIC include third_party/zlog/src)
target_link_libraries(ldesk_accel PUBLIC ldesk_log)
target_compile_definitions(ldesk_accel PRIVATE LDESK_HAS_RGA=${LDESK_HAS_RGA})
if(RGA_INCLUDE_DIR)
    target_include_directories(ldesk_accel PRIVATE "${RGA_INCLUDE_DIR}")
endif()

# ---- 显示后端库(Shell 与 app-host 共用) ----
add_library(ldesk_display STATIC
    src/display/factory.cpp
    src/cast/frame_shm.cpp
)
if(LDESK_HAS_DRM)
    target_sources(ldesk_display PRIVATE src/display/drm/drm_backend.cpp)
endif()
if(LDESK_HAS_FBDEV)
    target_sources(ldesk_display PRIVATE src/display/fbdev/fbdev_backend.cpp)
endif()
if(LDESK_BUILD_SIM)
    target_sources(ldesk_display PRIVATE src/display/sim/sim_display_backend.cpp)
endif()
target_include_directories(ldesk_display PUBLIC
    include
    third_party/zlog/src
    ${LIBDRM_INCLUDE_DIRS}
    ${CMAKE_CURRENT_BINARY_DIR}
)
target_compile_definitions(ldesk_display PUBLIC
    LDESK_HAS_DRM=${LDESK_HAS_DRM}
    LDESK_HAS_FBDEV=${LDESK_HAS_FBDEV}
    LDESK_HAS_SIM=$<BOOL:${LDESK_BUILD_SIM}>
)
target_link_libraries(ldesk_display PUBLIC lvgl::lvgl ldesk_log ldesk_accel rt)
if(LDESK_HAS_DRM)
    target_link_libraries(ldesk_display PUBLIC "${LIBDRM_LIBRARY}")
endif()

# ---- 输入服务(纯数据,无 LVGL) ----
add_library(ldesk_input_core STATIC
    src/input/input_event.cpp
    src/input/libinput_backend.cpp
)
target_include_directories(ldesk_input_core PUBLIC
    include third_party/zlog/src third_party/libinput/include)
target_link_libraries(ldesk_input_core PUBLIC ldesk_log)

# ---- UI 层(LVGL glue:输入 indev + 图片包装) ----
add_library(ldesk_ui STATIC
    src/input/input_router.cpp
    src/input/key_map.cpp
    src/ui/image_view.cpp
    src/ui/font.cpp
    src/font/ldesk_font_cjk.c
    src/font/ldesk_font_cjk_28.c
)
target_include_directories(ldesk_ui PUBLIC include app-sdk/include)
target_link_libraries(ldesk_ui PUBLIC lvgl::lvgl ldesk_input_core ldesk_image ldesk_i18n)

# ---- ldesk 主程序 ----
add_executable(ldesk
    src/main.cpp
    src/core/conf.cpp
    src/app/app_info.cpp
    src/app/app_registry.cpp
    src/app/inprocess_runtime.cpp
    src/app/app_manager.cpp
    src/app/process_runtime.cpp
    src/shell/shell.cpp
)
target_include_directories(ldesk PRIVATE
    include
    app-sdk/include
)
# 同样 whole-archive:支持 inprocess runtime 下插件 dlopen 解析 LVGL 符号
target_link_libraries(ldesk PRIVATE
    -Wl,--whole-archive lvgl::lvgl -Wl,--no-whole-archive
    zlog_s cjson inih ldesk_log
    ldesk_display ldesk_ui ldesk_input_core
    -Wl,--whole-archive ldesk_image ldesk_backlight ldesk_sysinfo -Wl,--no-whole-archive
    ldesk_settings ldesk_i18n ldesk_theme
    Threads::Threads ${CMAKE_DL_LIBS}
)
# 导出符号供插件 dlopen 解析
target_link_options(ldesk PRIVATE -rdynamic)

# ---- 图片解码(zlib/libpng/libjpeg-turbo,LVGL "S:" 路径解码与服务层共用) ----
set(ZLIB_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/zlib EXCLUDE_FROM_ALL)

list(PREPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
set(PNG_SHARED OFF CACHE BOOL "" FORCE)
set(PNG_STATIC ON CACHE BOOL "" FORCE)
set(PNG_TESTS OFF CACHE BOOL "" FORCE)
set(PNG_TOOLS OFF CACHE BOOL "" FORCE)
set(PNG_EXECUTABLES OFF CACHE BOOL "" FORCE)
set(SKIP_INSTALL_ALL ON CACHE BOOL "" FORCE)
add_subdirectory(third_party/libpng EXCLUDE_FROM_ALL)

include(ExternalProject)
set(LJT_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/libjpeg-turbo")
set(LJT_BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/third_party/libjpeg-turbo")
set(LJT_CMAKE_ARGS
    -DCMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE}
    -DENABLE_SHARED=OFF
    -DENABLE_STATIC=ON
    -DWITH_TURBOJPEG=OFF
    -DWITH_TOOLS=OFF
    -DWITH_TESTS=OFF
    -DWITH_SIMD=OFF
    -DWITH_JAVA=OFF
    -DWITH_FUZZ=OFF
    -DCMAKE_INSTALL_PREFIX=${LJT_BINARY_DIR}/install
)
if(CMAKE_TOOLCHAIN_FILE)
    get_filename_component(LJT_TOOLCHAIN "${CMAKE_TOOLCHAIN_FILE}" ABSOLUTE)
    get_filename_component(LJT_SDK "${LDESK_SDK}" ABSOLUTE)
    list(APPEND LJT_CMAKE_ARGS
         -DCMAKE_TOOLCHAIN_FILE=${LJT_TOOLCHAIN}
         -DCMAKE_SYSTEM_NAME=Linux
         -DCMAKE_SYSTEM_PROCESSOR=aarch64
         -DLDESK_SDK=${LJT_SDK})
endif()
ExternalProject_Add(ldesk_jpeg_turbo
    SOURCE_DIR "${LJT_SOURCE_DIR}"
    BINARY_DIR "${LJT_BINARY_DIR}"
    CMAKE_ARGS ${LJT_CMAKE_ARGS}
    INSTALL_COMMAND ""
    BUILD_BYPRODUCTS "${LJT_BINARY_DIR}/libjpeg.a"
    UPDATE_COMMAND ""
)
add_library(jpeg-static STATIC IMPORTED GLOBAL)
set_target_properties(jpeg-static PROPERTIES
    IMPORTED_LOCATION "${LJT_BINARY_DIR}/libjpeg.a"
    INTERFACE_INCLUDE_DIRECTORIES "${LJT_SOURCE_DIR};${LJT_BINARY_DIR}")
add_library(ldesk_image STATIC
    src/image/image_loader.cpp
    src/image/mpp_jpeg.cpp
)
add_dependencies(ldesk_image ldesk_jpeg_turbo)
target_include_directories(ldesk_image PUBLIC
    include
    app-sdk/include
    third_party/zlog/src
    third_party/libpng
    third_party/libjpeg-turbo
    ${LJT_BINARY_DIR}
)
if(MPP_INCLUDE_DIR)
    target_include_directories(ldesk_image PRIVATE "${MPP_INCLUDE_DIR}")
endif()
target_compile_definitions(ldesk_image PRIVATE LDESK_HAS_MPP=${LDESK_HAS_MPP})
target_include_directories(ldesk_image SYSTEM PUBLIC
    third_party/lvgl
    conf
    ${CMAKE_CURRENT_BINARY_DIR}/third_party/lvgl
    ${CMAKE_CURRENT_BINARY_DIR}/third_party/libpng
)
target_link_libraries(ldesk_image PUBLIC ldesk_log ldesk_accel png_static jpeg-static)

# LVGL 内置 libpng/libjpeg-turbo 适配(src/libs/libpng、libjpeg_turbo)需要链接同一套库
add_dependencies(lvgl ldesk_jpeg_turbo)
target_link_libraries(lvgl PUBLIC png_static jpeg-static)

# ---- 投屏守护进程:共享内存 -> MJPEG/HTTP ----
add_executable(ldesk-cast src/cast/cast_main.cpp src/cast/frame_shm.cpp)
target_include_directories(ldesk-cast PRIVATE
    include
    app-sdk/include
    third_party/zlog/src
    third_party/libjpeg-turbo
    ${LJT_BINARY_DIR}
)
target_link_libraries(ldesk-cast PRIVATE jpeg-static ldesk_log Threads::Threads rt)
add_dependencies(ldesk-cast ldesk_jpeg_turbo)

# ---- 应用宿主进程 ----
add_executable(ldesk-app-host src/runtime/app_host.cpp)
target_include_directories(ldesk-app-host PRIVATE include app-sdk/include)
# 插件在运行时 dlopen,链接器看不到插件对 LVGL 字体等符号的引用;
# whole-archive 把 LVGL 全部符号打进 app-host,-rdynamic 才能导出给插件解析。
target_link_libraries(ldesk-app-host PRIVATE
    -Wl,--whole-archive lvgl::lvgl -Wl,--no-whole-archive
    ldesk_display ldesk_ui ldesk_input_core
    -Wl,--whole-archive ldesk_image ldesk_backlight ldesk_sysinfo -Wl,--no-whole-archive
    ldesk_settings ldesk_i18n ldesk_theme
    ldesk_log Threads::Threads ${CMAKE_DL_LIBS}
)
target_link_options(ldesk-app-host PRIVATE -rdynamic)

# ---- 主机端 LVGL Shell 仿真(自测用,不依赖板机) ----
if(LDESK_BUILD_SIM)
    add_executable(ldesk_sim
        tests/sim_shell.cpp
        src/core/conf.cpp
        src/app/app_info.cpp
        src/app/app_registry.cpp
        src/app/inprocess_runtime.cpp
        src/app/process_runtime.cpp
        src/app/app_manager.cpp
        src/shell/shell.cpp
    )
    target_include_directories(ldesk_sim PRIVATE include app-sdk/include)
    target_link_libraries(ldesk_sim PRIVATE
        -Wl,--whole-archive lvgl::lvgl -Wl,--no-whole-archive
        cjson inih zlog_s ldesk_log ldesk_display ldesk_image ldesk_png
        ldesk_ui ldesk_input_core
        ldesk_settings ldesk_i18n ldesk_theme ldesk_backlight ldesk_sysinfo
        Threads::Threads ${CMAKE_DL_LIBS}
    )
    target_link_options(ldesk_sim PRIVATE -rdynamic)

    add_executable(ldesk_sim_app tests/sim_app.cpp)
    target_include_directories(ldesk_sim_app PRIVATE include app-sdk/include)
    target_link_libraries(ldesk_sim_app PRIVATE
        -Wl,--whole-archive lvgl::lvgl -Wl,--no-whole-archive
        ldesk_png ldesk_settings ldesk_i18n ldesk_theme ldesk_ui
        -Wl,--whole-archive ldesk_image ldesk_backlight ldesk_sysinfo -Wl,--no-whole-archive
        Threads::Threads ${CMAKE_DL_LIBS}
    )
    target_link_options(ldesk_sim_app PRIVATE -rdynamic)
endif()

# ---- 单元测试(不依赖图形) ----
if(LDESK_BUILD_TESTS)
    add_executable(test_conf
        tests/test_conf.cpp
        src/core/conf.cpp
    )
    target_include_directories(test_conf PRIVATE src include)
    target_link_libraries(test_conf PRIVATE inih)

    add_executable(test_input
        tests/test_input.cpp
        src/input/input_event.cpp
    )
    target_include_directories(test_input PRIVATE src include)

    add_executable(test_settings
        tests/test_settings.cpp
        src/core/settings.cpp
    )
    target_include_directories(test_settings PRIVATE src include app-sdk/include)

    add_executable(test_layout tests/test_layout.cpp)
    target_include_directories(test_layout PRIVATE app-sdk/include)

    enable_testing()
    add_test(NAME conf COMMAND test_conf)
    add_test(NAME input COMMAND test_input)
    add_test(NAME settings COMMAND test_settings)
    add_test(NAME layout COMMAND test_layout)
endif()

# ---- 插件应用(MODULE,LVGL 符号由宿主导出) ----
function(add_ldesk_app APP_NAME)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/apps/${APP_NAME}/${APP_NAME}.cpp")
        set(APP_SOURCE "apps/${APP_NAME}/${APP_NAME}.cpp")
        file(GLOB APP_PAGES CONFIGURE_DEPENDS
             "${CMAKE_CURRENT_SOURCE_DIR}/apps/${APP_NAME}/page_*.cpp")
        file(GLOB APP_ASSETS CONFIGURE_DEPENDS
             "${CMAKE_CURRENT_SOURCE_DIR}/apps/${APP_NAME}/fonts/*.c"
             "${CMAKE_CURRENT_SOURCE_DIR}/apps/${APP_NAME}/icons.c")
        list(APPEND APP_SOURCE ${APP_PAGES} ${APP_ASSETS})
    else()
        set(APP_SOURCE "apps/${APP_NAME}/${APP_NAME}.c")
    endif()
    add_library(${APP_NAME} MODULE ${APP_SOURCE})
    target_include_directories(${APP_NAME} PRIVATE third_party/lvgl app-sdk/include)

    # App version is the manifest version, not the ldesk system version.
    set(APP_VERSION "${PROJECT_VERSION}")
    set(APP_MANIFEST "${CMAKE_CURRENT_SOURCE_DIR}/apps/${APP_NAME}/manifest.json")
    if(EXISTS "${APP_MANIFEST}")
        file(READ "${APP_MANIFEST}" APP_MANIFEST_TEXT)
        string(REGEX MATCH "\"version\"[ \t\r\n]*:[ \t\r\n]*\"([^\"]+)\"" APP_VERSION_MATCH "${APP_MANIFEST_TEXT}")
        if(CMAKE_MATCH_1)
            set(APP_VERSION "${CMAKE_MATCH_1}")
        endif()
    endif()
    target_compile_definitions(${APP_NAME} PRIVATE
        LV_CONF_PATH=${LV_CONF_PATH}
        LDESK_APP_VERSION="${APP_VERSION}"
    )
    set_target_properties(${APP_NAME} PROPERTIES
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/apps/${APP_NAME}"
        OUTPUT_NAME ${APP_NAME}
    )
    add_custom_command(TARGET ${APP_NAME} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${CMAKE_CURRENT_SOURCE_DIR}/apps/${APP_NAME}/manifest.json"
                "${CMAKE_BINARY_DIR}/apps/${APP_NAME}/manifest.json"
    )
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/apps/${APP_NAME}/resources")
        add_custom_command(TARGET ${APP_NAME} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_directory
                    "${CMAKE_CURRENT_SOURCE_DIR}/apps/${APP_NAME}/resources"
                    "${CMAKE_BINARY_DIR}/apps/${APP_NAME}/resources"
        )
    endif()
endfunction()

add_ldesk_app(terminal)
add_ldesk_app(settings)
add_ldesk_app(filemgr)
add_ldesk_app(media)
