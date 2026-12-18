file(GLOB FLUID_SHADERS CONFIGURE_DEPENDS "Shaders/*")
add_executable(FluidTool main.cpp FluidTool.h FluidPanel.cpp FluidRenderer.cpp ${FLUID_SHADERS})
# 通过渲染库传递原来的 OpenSandboxGL 依赖。
# target_link_libraries(FluidTool PRIVATE OpenSandboxGL glfw imgui)
target_link_libraries(FluidTool PRIVATE OpenSandboxRender glfw imgui)
target_compile_definitions(FluidTool PRIVATE FLUID_PATH="${CMAKE_CURRENT_SOURCE_DIR}/Shaders/")
set_target_properties(FluidTool PROPERTIES FOLDER "Applications")
if(MSVC)
    target_compile_options(FluidTool PRIVATE /utf-8)
endif()

if(CMAKE_GENERATOR MATCHES "Visual Studio")
    # 单独生成时复用已有静态库，保留原 FluidTool 的完整依赖关系。
    add_custom_target(FluidToolOnly
        # 仅让子进程输出英文简要日志，避免 VS 转发中文时出现乱码。
        COMMAND "${CMAKE_COMMAND}" -E env VSLANG=1033 PreferredUILang=en-US
                "${CMAKE_VS_MSBUILD_COMMAND}" "${CMAKE_CURRENT_BINARY_DIR}/FluidTool.vcxproj"
                /t:Build /p:Configuration=$<CONFIG> /p:Platform=${CMAKE_VS_PLATFORM_NAME}
                /p:BuildProjectReferences=false /nologo /verbosity:minimal
        VERBATIM
    )
    # 避免生成整个解决方案时重复编译 FluidTool。
    set_target_properties(FluidToolOnly PROPERTIES FOLDER "Applications" EXCLUDE_FROM_DEFAULT_BUILD TRUE)
endif()
