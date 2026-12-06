# Use the zlib built alongside ldesk instead of searching the host/sysroot.
# libpng's CMakeLists calls find_package(ZLIB), so this module keeps the
# vendored static zlib authoritative for both host and cross builds.

if(TARGET zlibstatic AND NOT TARGET ZLIB::ZLIB)
    add_library(ZLIB::ZLIB ALIAS zlibstatic)
endif()

set(ZLIB_FOUND TRUE)
set(ZLIB_INCLUDE_DIRS "${CMAKE_SOURCE_DIR}/third_party/zlib" "${CMAKE_BINARY_DIR}/third_party/zlib")
set(ZLIB_INCLUDE_DIR "${CMAKE_SOURCE_DIR}/third_party/zlib" "${CMAKE_BINARY_DIR}/third_party/zlib")
set(ZLIB_LIBRARIES zlibstatic)
set(ZLIB_VERSION_STRING "1.3.1")
