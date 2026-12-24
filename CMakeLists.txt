cmake_minimum_required(VERSION 3.22)
project(RaylibDemo LANGUAGES C CXX)

# 只链接静态库，关闭官方示例项目。
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
add_subdirectory(vendor/raylib EXCLUDE_FROM_ALL)

add_executable(RaylibDemo main.c)
target_link_libraries(RaylibDemo PRIVATE raylib)
set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT RaylibDemo)

# 三个应用使用同一份 raylib，独立输出，避免并行构建时覆盖资源。
function(add_sample name)
    add_executable(${name} Gui.c ${name}/main.cpp ${ARGN})
    target_compile_features(${name} PRIVATE cxx_std_20 c_std_11)
    target_include_directories(${name} PRIVATE . Sea vendor/glm vendor/raygui)
    target_link_libraries(${name} PRIVATE raylib)
    if(MSVC)
        target_compile_options(${name} PRIVATE /utf-8 /bigobj)
        target_compile_definitions(${name} PRIVATE _CRT_SECURE_NO_WARNINGS)
    endif()
    set_target_properties(${name} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/${name}")
endfunction()

add_sample(PerlinTerrain PerlinTerrain/TerrainRenderer.cpp PerlinTerrain/Terrain.cpp PerlinTerrain/TerrainGeneration.cpp PerlinTerrain/Player.cpp)
add_sample(IslandWater Sea/Sea.cpp)
add_sample(PirateBattle PirateBattle/Battle.cpp Sea/Sea.cpp)
foreach(app PerlinTerrain IslandWater PirateBattle)
    foreach(folder Assets Shaders)
        if(app STREQUAL "PerlinTerrain" AND folder STREQUAL "Assets")
            continue()
        endif()
        add_custom_command(TARGET ${app} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/Sea/${folder}" "$<TARGET_FILE_DIR:${app}>/Sea/${folder}")
    endforeach()
endforeach()
