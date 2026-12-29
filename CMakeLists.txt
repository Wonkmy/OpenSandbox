cmake_minimum_required(VERSION 3.22)
project(RaylibDemo LANGUAGES C CXX)

# 只链接静态库，关闭官方示例项目。
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
add_subdirectory(vendor/raylib EXCLUDE_FROM_ALL)

# 旧版入口 main.c 已改为 RaylibDemo/main.cpp。所有示例共用 RayUi，避免重复编译 Gui.c。
add_library(RayUi STATIC RayUi/src/Gui.c RayUi/src/Ui.cpp RayUi/src/UiLayout.cpp
    RayUi/src/UiPaths.cpp vendor/cJSON/cJSON.c)
target_compile_features(RayUi PUBLIC cxx_std_20 PRIVATE c_std_11)
target_compile_definitions(RayUi PRIVATE CJSON_HIDE_SYMBOLS _CRT_SECURE_NO_WARNINGS)
target_include_directories(RayUi PUBLIC RayUi/include vendor/raygui PRIVATE .)
target_link_libraries(RayUi PUBLIC raylib)
if(MSVC)
    target_compile_options(RayUi PRIVATE /utf-8 /bigobj)
endif()
set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT RaylibDemo)

# 每个应用独立输出，避免并行构建时覆盖资源。
function(add_sample name)
    add_executable(${name} ${ARGN})
    target_include_directories(${name} PRIVATE Shared Sea vendor/glm)
    target_link_libraries(${name} PRIVATE RayUi)
    if(MSVC)
        target_compile_options(${name} PRIVATE /utf-8 /bigobj)
        target_compile_definitions(${name} PRIVATE _CRT_SECURE_NO_WARNINGS)
    endif()
    set_target_properties(${name} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/$<CONFIG>/${name}")
endfunction()

add_sample(RaylibDemo RaylibDemo/main.cpp)
if(WIN32)
    add_sample(RayUiEditor RayUiEditor/RayUiEditor.cpp RayUiEditor/RayUiFileDialog.cpp)
    target_link_libraries(RayUiEditor PRIVATE comdlg32)
endif()
foreach(app RaylibDemo RayUiEditor)
    if(TARGET ${app})
        add_custom_command(TARGET ${app} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/Assets/UI" "$<TARGET_FILE_DIR:${app}>/Assets/UI")
    endif()
endforeach()

add_sample(PerlinTerrain PerlinTerrain/main.cpp PerlinTerrain/TerrainRenderer.cpp PerlinTerrain/Terrain.cpp PerlinTerrain/TerrainGeneration.cpp PerlinTerrain/Player.cpp)
add_sample(IslandWater IslandWater/main.cpp Sea/Sea.cpp)
add_sample(PirateBattle PirateBattle/main.cpp PirateBattle/Battle.cpp Sea/Sea.cpp)
foreach(app PerlinTerrain IslandWater PirateBattle)
    foreach(folder Assets Shaders)
        if(app STREQUAL "PerlinTerrain" AND folder STREQUAL "Assets")
            continue()
        endif()
        add_custom_command(TARGET ${app} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/Sea/${folder}" "$<TARGET_FILE_DIR:${app}>/Sea/${folder}")
    endforeach()
endforeach()
