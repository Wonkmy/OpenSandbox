#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include "Scene.h"
#include <OpenSandboxRender/StatsPanel.h>
#include <OpenSandboxRender/Preview.h>
#include <iostream>

static void Run(GLFWwindow* window)
{
    // 场景内的 GL 资源必须在窗口销毁前释放。
    Scene scene;
    // 场景内部也需要记录分段耗时，共用同一面板。
    // OpenSandbox::Render::StatsPanel stats;
    auto& stats = scene.stats;
    using Stage = OpenSandbox::Render::StatsPanel;
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    const char* font = "C:/Windows/Fonts/msyh.ttc";
    if (std::filesystem::exists(font))
    {
        io.Fonts->AddFontFromFileTTF(font, 17.0f, nullptr, io.Fonts->GetGlyphRangesChineseFull());
    }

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
        OpenSandbox::Render::preview.Input();
        ImGui::NewFrame();
        stats.BeginFrame();
        scene.Panel();
        stats.Mark(Stage::UI);
        scene.Draw(width, height, io.DeltaTime);

        const bool previousSync = stats.VSync();
        stats.EndFrame(scene.GetDrawStats(), width, height);
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        stats.Mark(Stage::ImGuiDraw);
        const auto& draws = scene.GetDrawStats();
        OpenSandbox::Render::preview.Capture(window, width, height, draws.calls, draws.triangles);
        glfwSwapBuffers(window);
        stats.Mark(Stage::Swap);
        scene.EndFrame();
        stats.FinishFrame();
        if (previousSync != stats.VSync())
        {
            glfwSwapInterval(stats.VSync() ? 1 : 0);
        }
    }
}

// int main()  // 保留普通启动，额外接收 CLI 预览参数。
int main(int argc, char** argv)
{
    glfwSetErrorCallback([](int, const char* error) { std::cerr << error << '\n'; });
    if (!glfwInit())
    {
        return 1;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    OpenSandbox::Render::preview.Configure(argc, argv);
    GLFWwindow* window = glfwCreateWindow(1280, 800, APP_TITLE, nullptr, nullptr);
    if (!window)
    {
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);
    ImGui::CreateContext();
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 460");

    int result = 0;
    try
    {
        Run(window);
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        result = 1;
    }
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return result;
}
