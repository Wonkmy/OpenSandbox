#pragma once
#if defined(OSB_PORTABLE) && defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#include <GLFW/glfw3.h>
#include <glad/glad.h>
#include <imgui.h>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace OpenSandbox::Render
{
    // CLI 预览只向本进程的 ImGui 输入队列注入事件。
    struct Preview
    {
        int frame = 0, limit = 0, x = -1, y = -1;
        char key = '-';

        void Configure(int argc, char** argv)
        {
#if defined(OSB_PORTABLE) && defined(_WIN32)
            // 使用 Windows 宽字符路径，支持在中文目录中启动发布包。
            wchar_t path[32768]{};
            const auto size = GetModuleFileNameW(nullptr, path, 32768);
            if (size > 0 && size < 32768)
            {
                std::filesystem::current_path(std::filesystem::path(path).parent_path());
            }
#endif
            if (argc == 6 && std::string(argv[1]) == "--osb-preview")
            {
                limit = std::stoi(argv[2]);
                x = std::stoi(argv[3]);
                y = std::stoi(argv[4]);
                key = argv[5][0];
                glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
            }
        }

        void Input()
        {
            if (!limit)
            {
                return;
            }
            ++frame;
            auto& io = ImGui::GetIO();
            io.DeltaTime = 1.f / 60.f;
            if (x >= 0 && y >= 0)
            {
                io.AddMousePosEvent(float(x), float(y));
                // 等待布局稳定后，分两帧按下和释放。
                if (frame == 3 || frame == 4)
                {
                    io.AddMouseButtonEvent(0, frame == 3);
                }
            }
            if (frame == 5 && key >= 'A' && key <= 'Z')
            {
                io.AddKeyEvent(static_cast<ImGuiKey>(ImGuiKey_A + (key - 'A')), true);
            }
        }

        void Capture(GLFWwindow* window, int width, int height, uint64_t calls, uint64_t triangles)
        {
            if (!limit || frame != limit)
            {
                return;
            }
            // OpenGL 和正高度 BMP 均从下向上存储，24 位像素按 4 字节对齐。
            const int stride = (width * 3 + 3) & ~3;
            std::vector<unsigned char> pixels(size_t(stride) * height);
            glPixelStorei(GL_PACK_ALIGNMENT, 4);
            glReadPixels(0, 0, width, height, GL_BGR, GL_UNSIGNED_BYTE, pixels.data());
            std::ofstream bmp("preview.bmp", std::ios::binary);
            bmp.exceptions(std::ios::badbit | std::ios::failbit);
            const uint32_t header[] = {54u + uint32_t(pixels.size()), 0, 54, 40, uint32_t(width),
                                       uint32_t(height), (24u << 16) | 1u, 0, uint32_t(pixels.size()), 0, 0, 0, 0};
            bmp.write("BM", 2);
            bmp.write(reinterpret_cast<const char*>(header), sizeof(header));
            bmp.write(reinterpret_cast<const char*>(pixels.data()), pixels.size());
            bmp.close();
            std::ofstream state("state.json");
            state << "{\"frame\":" << frame << ",\"width\":" << width << ",\"height\":" << height
                  << ",\"drawCalls\":" << calls << ",\"triangles\":" << triangles << "}";
            glfwSetWindowShouldClose(window, GLFW_TRUE);
        }
    };
    inline Preview preview;
}
