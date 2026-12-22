cmake_minimum_required(VERSION 3.20)

project(OpenSandbox LANGUAGES C CXX)
option(OSB_PORTABLE "Load CLI staged resources beside the executable" OFF)
if(OSB_PORTABLE)
    add_compile_definitions(OSB_PORTABLE)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(OPENSANDBOX_BUILD_FRAMEWORK "Build the OpenSandbox framework on top of the OpenGL wrapper" ON)
option(OPENSANDBOX_BUILD_SANDBOX "Build the Sandbox application and its experiments" ON)
option(OPENSANDBOX_BUILD_FLUID_TOOL "Build the standalone fluid editor" ${OPENSANDBOX_BUILD_FRAMEWORK})

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set_property(GLOBAL PROPERTY USE_FOLDERS ON)
    set_property(GLOBAL PROPERTY PREDEFINED_TARGETS_FOLDER "CMake")

    foreach(CONFIG Debug Release RelWithDebInfo MinSizeRel)
        string(TOUPPER ${CONFIG} CFG)
        set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${CFG} ${CMAKE_BINARY_DIR}/bin/${CONFIG})
        set(CMAKE_LIBRARY_OUTPUT_DIRECTORY_${CFG} ${CMAKE_BINARY_DIR}/bin/${CONFIG})
        set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY_${CFG} ${CMAKE_BINARY_DIR}/lib/${CONFIG})
    endforeach()
endif()

if(NOT TARGET glm::glm)
    if(NOT TARGET glm)
        add_library(glm INTERFACE)
        target_include_directories(glm INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/Dependencies/glm)
    endif()

    add_library(glm::glm ALIAS glm)
endif()

if(NOT TARGET glad)
    add_library(glad STATIC ${CMAKE_CURRENT_SOURCE_DIR}/Dependencies/glad/src/glad.c)
    target_include_directories(glad PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/Dependencies/glad/include)
    set_target_properties(glad PROPERTIES FOLDER "Dependencies")
endif()

add_subdirectory(Sources/OpenSandboxGL)
add_subdirectory(Sources/OpenSandboxRender)

# 批处理创建的独立工具也需要 GLFW 和 ImGui。
if(OSB_APP_DIR)
    # 外部工作区只加载本次选择的游戏。
    set(TOOL_PROJECTS "${OSB_APP_DIR}/CMakeLists.txt")
else()
    file(GLOB TOOL_PROJECTS CONFIGURE_DEPENDS "Sources/Applications/*/CMakeLists.txt")
endif()
# if(OPENSANDBOX_BUILD_FRAMEWORK OR OPENSANDBOX_BUILD_FLUID_TOOL)
if(OPENSANDBOX_BUILD_FRAMEWORK OR OPENSANDBOX_BUILD_FLUID_TOOL OR TOOL_PROJECTS)
    set(GLFW_BUILD_DOCS     OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(GLFW_INSTALL        OFF CACHE BOOL "" FORCE)

    add_subdirectory(Dependencies/glfw)

    set_target_properties(glfw PROPERTIES FOLDER "Dependencies")

    set(imgui_SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/Dependencies/imgui)

    add_library(imgui STATIC
        ${imgui_SOURCE_DIR}/imgui.cpp
        ${imgui_SOURCE_DIR}/imgui_demo.cpp
        ${imgui_SOURCE_DIR}/imgui_draw.cpp
        ${imgui_SOURCE_DIR}/imgui_tables.cpp
        ${imgui_SOURCE_DIR}/imgui_widgets.cpp
        ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
        ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp
    )
    target_include_directories(imgui PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
    target_link_libraries(imgui PUBLIC glfw)
    set_target_properties(imgui PROPERTIES FOLDER "Dependencies")
endif()

if(OPENSANDBOX_BUILD_FLUID_TOOL)
    add_subdirectory(Sources/FluidTool)
endif()

foreach(TOOL_FILE IN LISTS TOOL_PROJECTS)
    get_filename_component(TOOL_DIR "${TOOL_FILE}" DIRECTORY)
    if(OSB_APP_DIR)
        add_subdirectory("${TOOL_DIR}" "${CMAKE_BINARY_DIR}/Game")
    else()
        add_subdirectory("${TOOL_DIR}")
    endif()
endforeach()

if(OPENSANDBOX_BUILD_FRAMEWORK)
    add_subdirectory(Sources/OpenSandbox)

    if(OPENSANDBOX_BUILD_SANDBOX)
        add_subdirectory(Sources/Sandbox)
        set_property(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT Sandbox)
    endif()
endif()
