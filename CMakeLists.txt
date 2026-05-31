cmake_minimum_required(VERSION 3.10)
project(cad_extract CXX)

set(CMAKE_CXX_STANDARD 11)

# libdxfrw 路径
set(LIBDXFRW_DIR "${CMAKE_CURRENT_SOURCE_DIR}/libdxfrw")

# 头文件搜索路径
include_directories("${LIBDXFRW_DIR}/src" "${CMAKE_CURRENT_SOURCE_DIR}")

# 链接库路径
link_directories("${LIBDXFRW_DIR}/lib")

# 优化体积
set(CMAKE_CXX_FLAGS_RELEASE "-Os -DNDEBUG -Wall")
set(CMAKE_EXE_LINKER_FLAGS_RELEASE "-s")

add_executable(cad_extract main.cpp dx_iface.cpp)

# 链接 iconv（符号仍被引用）
target_link_libraries(cad_extract dxfrw iconv)

# 静态链接
if(MINGW)
    target_link_options(cad_extract PRIVATE -static -s)
endif()
