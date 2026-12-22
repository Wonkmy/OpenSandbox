add_library(OpenSandboxRender STATIC Environment.h Environment.cpp
    StatsPanel.h
    Mesh.h Mesh.cpp MeshFBX.cpp Animation.h Animation.cpp SceneDepth.h SceneDepth.cpp
    ../../Dependencies/ufbx/ufbx.c
    Material.h Material.cpp Shaders/Material.vert Shaders/Material.frag
    Shaders/Environment.glsl Shaders/Sky.vert Shaders/Sky.frag)
target_link_libraries(OpenSandboxRender PUBLIC OpenSandboxGL)
target_include_directories(OpenSandboxRender PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_include_directories(OpenSandboxRender PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../Dependencies/stb")
# ufbx v0.25.0，直接编进渲染库，其他工具无需单独链接。
target_include_directories(OpenSandboxRender PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../Dependencies/ufbx")
if(OSB_PORTABLE)
    target_compile_definitions(OpenSandboxRender PRIVATE RENDER_PATH="RenderShaders/")
else()
    target_compile_definitions(OpenSandboxRender PRIVATE RENDER_PATH="${CMAKE_CURRENT_SOURCE_DIR}/Shaders/")
endif()
set_target_properties(OpenSandboxRender PROPERTIES FOLDER "Libraries")
if(MSVC)
    target_compile_options(OpenSandboxRender PRIVATE /utf-8)
endif()
