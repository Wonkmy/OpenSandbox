cmake_minimum_required(VERSION 3.22)
project(RaylibDemo LANGUAGES C)

# 只链接静态库，关闭官方示例项目。
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
add_subdirectory(vendor/raylib EXCLUDE_FROM_ALL)

add_executable(RaylibDemo main.c)
target_link_libraries(RaylibDemo PRIVATE raylib)
set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT RaylibDemo)
