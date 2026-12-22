cmake_minimum_required(VERSION 3.20)

project(OpenSandbox LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
option(OPENSANDBOX_PORTABLE "Build standalone Windows packages" OFF)
if(OPENSANDBOX_PORTABLE)
    # 仅独立发布使用静态运行库，常规开发工程不变。
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    set(USE_MSVC_RUNTIME_LIBRARY_DLL OFF CACHE BOOL "" FORCE)
endif()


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
file(GLOB TOOL_PROJECTS CONFIGURE_DEPENDS "Sources/Applications/*/CMakeLists.txt")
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
    add_subdirectory("${TOOL_DIR}")
endforeach()

if(OPENSANDBOX_BUILD_FRAMEWORK)
    add_subdirectory(Sources/OpenSandbox)

    if(OPENSANDBOX_BUILD_SANDBOX)
        add_subdirectory(Sources/Sandbox)
        set_property(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT Sandbox)
    endif()
endif()

if(OPENSANDBOX_PORTABLE)
    # 复用各项目原有的路径宏，发布时把源码路径改成包内路径。
    function(portable_paths target folder)
        get_target_property(src ${target} SOURCE_DIR)
        get_target_property(defs ${target} COMPILE_DEFINITIONS)
        if(defs)
            string(REPLACE "${src}/" "${folder}/" defs "${defs}")
            string(REPLACE "${CMAKE_SOURCE_DIR}/Res/" "Res/" defs "${defs}")
            set_property(TARGET ${target} PROPERTY COMPILE_DEFINITIONS "${defs}")
        endif()
    endfunction()

    portable_paths(OpenSandboxRender Render)
    set(apps FluidTool Sandbox)
    foreach(file IN LISTS TOOL_PROJECTS)
        get_filename_component(dir "${file}" DIRECTORY)
        get_filename_component(name "${dir}" NAME)
        list(APPEND apps "${name}")
    endforeach()
    foreach(app IN LISTS apps)
        if(NOT TARGET ${app})
            continue()
        endif()
        portable_paths(${app} Data)
        target_compile_definitions(${app} PRIVATE OPENSANDBOX_PORTABLE)
        target_sources(${app} PRIVATE Scripts/PortableDirectory.cpp)
        get_target_property(src ${app} SOURCE_DIR)
        install(TARGETS ${app} RUNTIME DESTINATION . COMPONENT ${app})
        foreach(dir Shaders Assets Resources)
            if(IS_DIRECTORY "${src}/${dir}")
                install(DIRECTORY "${src}/${dir}" DESTINATION Data COMPONENT ${app})
            endif()
        endforeach()
        if(NOT app STREQUAL "Sandbox")
            install(DIRECTORY Sources/OpenSandboxRender/Shaders DESTINATION Render COMPONENT ${app})
        endif()
        # 新建应用模板还会加载根目录的示例角色及动作。
        get_target_property(defs ${app} COMPILE_DEFINITIONS)
        if(defs MATCHES "RESOURCE_DIR=")
            install(DIRECTORY Res DESTINATION . COMPONENT ${app})
        endif()
        install(FILES LICENSE DESTINATION Licenses COMPONENT ${app})
        foreach(license Dependencies/glfw/LICENSE.md Dependencies/glm/copying.txt Dependencies/imgui/LICENSE.txt Dependencies/ufbx/LICENSE)
            get_filename_component(dir "${license}" DIRECTORY)
            get_filename_component(lib "${dir}" NAME)
            install(FILES "${license}" DESTINATION "Licenses/${lib}" COMPONENT ${app})
        endforeach()
    endforeach()
endif()
