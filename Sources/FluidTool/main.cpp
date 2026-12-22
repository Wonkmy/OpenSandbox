#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include "FluidTool.h"
#include <OpenSandboxRender/StatsPanel.h>
#include <iostream>
#include <stdexcept>

static void Run(GLFWwindow* window)
{
    FluidTool tool;
    // 场景内部也需要记录分段耗时，共用同一面板。
    // OpenSandbox::Render::StatsPanel stats;
    auto& stats = tool.stats;
    using Stage = OpenSandbox::Render::StatsPanel;
    
    auto& io = ImGui::GetIO();
    // 使用系统微软雅黑，完整字库覆盖“沫、阈、礁”等字。
    io.Fonts->AddFontFromFileTTF("C:/Windows/Fonts/msyh.ttc", 16.0f, nullptr, io.Fonts->GetGlyphRangesChineseFull());
    io.IniFilename = nullptr;
    auto& style = ImGui::GetStyle();
    style.WindowPadding = {18, 18};
    style.FramePadding = {6, 6};
    style.FrameRounding = 4;
    style.ItemSpacing = {8, 10};
    style.Colors[ImGuiCol_CheckMark] = style.Colors[ImGuiCol_SliderGrab] = {0.28f, 0.83f, 0.79f, 1};

    while (!glfwWindowShouldClose(window))
    {
        stats.StartLoop();
        glfwPollEvents();
        int width, height;
        glfwGetFramebufferSize(window, &width, &height);
        if (width <= 0 || height <= 0)
        {
            glfwWaitEventsTimeout(0.1);
            continue;
        }
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        stats.BeginFrame();
        tool.UpdatePanel();
        stats.Mark(Stage::UI);
        tool.Draw(width, height, static_cast<int>(FluidTool::panel * io.DisplayFramebufferScale.x));
        const bool previousSync = stats.VSync();
        stats.EndFrame(tool.GetDrawStats(), width, height);
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        stats.Mark(Stage::ImGuiDraw);
        glfwSwapBuffers(window);
        stats.Mark(Stage::Swap);
        tool.EndFrame();
        stats.FinishFrame();
        if (previousSync != stats.VSync())
        {
            glfwSwapInterval(stats.VSync() ? 1 : 0);
        }
    }
}

int main()
{
#ifdef OPENSANDBOX_PORTABLE
    extern bool UsePortableDirectory();
    if (!UsePortableDirectory())
    {
        return 1;
    }
#endif
    glfwSetErrorCallback([](int, const char* message) { std::cerr << message << '\n'; });
    if (!glfwInit())
    {
        return 1;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    GLFWwindow* window = glfwCreateWindow(1280, 800, "Fluid Tool", nullptr, nullptr);
    if (!window)
    {
        glfwTerminate();
        return 1;
    }
    glfwSetWindowSizeLimits(window, 720, 480, GLFW_DONT_CARE, GLFW_DONT_CARE);
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);
    ImGui::CreateContext();
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 460");
    int code = 0;
    try
    {
        // 在销毁窗口之前释放全部 GL 资源。
        Run(window);
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        code = 1;
    }
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return code;
}
