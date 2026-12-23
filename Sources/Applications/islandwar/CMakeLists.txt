# 项目名取自文件夹，复制模板后无需替换源码里的名字。
get_filename_component(APP_NAME "${CMAKE_CURRENT_SOURCE_DIR}" NAME)
add_executable(${APP_NAME} main.cpp Scene.h Scene.cpp Shaders/Cube.vert Shaders/Cube.frag)
target_sources(${APP_NAME} PRIVATE Player.h Player.cpp)
target_sources(${APP_NAME} PRIVATE Shaders/Ship.vert Shaders/Ship.frag)
target_sources(${APP_NAME} PRIVATE Terrain.h Terrain.cpp TerrainGeneration.cpp TerrainRenderer.cpp
    Shaders/Terrain.vert Shaders/Terrain.frag)
# OpenSandboxRender 已公开链接 OpenSandboxGL。
target_link_libraries(${APP_NAME} PRIVATE OpenSandboxRender glfw imgui)
target_compile_definitions(${APP_NAME} PRIVATE
    APP_TITLE="${APP_NAME}"
    SHADER_DIR="${CMAKE_CURRENT_SOURCE_DIR}/Shaders/"
    ASSET_DIR="${CMAKE_CURRENT_SOURCE_DIR}/Assets/"
    RESOURCE_DIR="${PROJECT_SOURCE_DIR}/Res/")
set_target_properties(${APP_NAME} PROPERTIES FOLDER "Applications")
if(MSVC)
    target_compile_options(${APP_NAME} PRIVATE /utf-8)
endif()
