#pragma once
#include "Mesh.h"
#include <OpenSandbox/Queries/TimestampQuery.h>
#include <imgui.h>
#include <chrono>
#include <array>
#include <algorithm>

namespace OpenSandbox::Render
{
    // 在 Driver 初始化后创建。仅使用面板的应用需要链接 ImGui。
    class StatsPanel
    {
    public:
        enum Stage { Frame, SceneCPU, Events, UI, AnimationUpdate, Clear, Camera, Models,
                     Depth, Surface, Sky, Timestamp, ImGuiDraw, Swap, Cleanup, GPU, Count };

    private:
        // 只保留最近 120 次采样，过期的卡顿不会一直占用峰值。
        struct History
        {
            double samples[120]{};
            int next = 0, size = 0;
            double current = 0, sum = 0, peak = 0;

            void Add(double ms)
            {
                const double expired = samples[next];
                sum += ms - expired;
                samples[next] = current = ms;
                next = (next + 1) % 120;
                if (size < 120)
                {
                    ++size;
                }
                if (ms >= peak)
                {
                    peak = ms;
                }
                else if (expired == peak)
                {
                    peak = *std::max_element(samples, samples + size);
                }
            }
        };
        std::array<History, Count> history{};
        std::array<double, Count> elapsed{};
        using Clock = std::chrono::steady_clock;
        Clock::time_point start, loopStart, last;
        Queries::TimestampQuery beginGPU, endGPU;
        MeshStats meshes;
        bool visible = true, pending = false;
        double gpuMs = -1;
        bool vsync = true, reset = false, discardGPU = false;

    public:
        // 游戏可默认隐藏面板，工具仍默认显示。
        explicit StatsPanel(bool show = true) : visible(show) {}
        bool VSync() const { return vsync; }
        void StartLoop() { loopStart = Clock::now(); }

        // 每个标记结束上一段，同一阶段可分多段累计。
        void Mark(Stage stage)
        {
            if (visible)
            {
                const auto now = Clock::now();
                elapsed[stage] += std::chrono::duration<double, std::milli>(now - last).count();
                last = now;
            }
        }

        void FinishFrame()
        {
            if (!visible)
            {
                return;
            }
            Mark(Cleanup);
            if (reset)
            {
                history = {};
                discardGPU = pending;
                reset = false;
                return;
            }
            elapsed[Frame] = std::chrono::duration<double, std::milli>(last - loopStart).count();
            for (int i = 0; i < GPU; ++i)
            {
                history[i].Add(elapsed[i]);
            }
        }

        ~StatsPanel()
        {
            if (Mesh::stats == &meshes)
            {
                Mesh::stats = nullptr;
            }
        }

        void BeginFrame()
        {
            if (ImGui::IsKeyPressed(ImGuiKey_F3, false))
            {
                visible = !visible;
                reset = visible;
            }
            if (!visible)
            {
                return;
            }
            meshes = {};
            Mesh::stats = &meshes;
            // 只读取已经完成的采样，GPU 忙时沿用上次结果。
            if (pending && endGPU.IsResultAvailable() && beginGPU.IsResultAvailable())
            {
                const auto first = beginGPU.GetNanoseconds();
                // 与 CPU 分段计时的 last 区分。
                const auto gpuEnd = endGPU.GetNanoseconds();
                gpuMs = gpuEnd >= first ? (gpuEnd - first) / 1e6 : -1;
                if (!discardGPU && gpuMs >= 0)
                {
                    history[GPU].Add(gpuMs);
                }
                discardGPU = false;
                pending = false;
            }
            elapsed = {};
            start = Clock::now();
            elapsed[Events] = std::chrono::duration<double, std::milli>(start - loopStart).count();
            last = start;
            if (!pending)
            {
                beginGPU.Record();
                Mark(Timestamp);
            }
        }

        void EndFrame(const Context::Driver::DrawStats& draws, int width, int height)
        {
            if (!visible)
            {
                return;
            }
            if (!pending)
            {
                endGPU.Record();
                pending = true;
                Mark(Timestamp);
            }
            // 保留原场景计时范围，整帧数据等交换缓冲完成后再入库。
            const double cpuMs = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
            elapsed[SceneCPU] = cpuMs;
            Mesh::stats = nullptr;

            const auto* view = ImGui::GetMainViewport();
            ImGui::SetNextWindowPos({view->Pos.x + view->Size.x - 12, view->Pos.y + 12},
                                    ImGuiCond_Always, {1, 0});
            ImGui::SetNextWindowBgAlpha(0.86f);
            ImGui::SetNextWindowSizeConstraints({0, 0}, {view->Size.x, view->Size.y - 24});
            // 原 NoInputs 禁止点击，保留固定位置并允许操作垂直同步开关。
            // ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoFocusOnAppearing;
            constexpr auto flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize |
                ImGuiWindowFlags_NoFocusOnAppearing;
            if (ImGui::Begin("##RenderStats", nullptr, flags))
            {
                const float fps = ImGui::GetIO().Framerate;
                ImGui::TextColored({0.32f, 0.87f, 0.84f, 1}, "渲染统计   [F3]     %.1f FPS", fps);
                ImGui::Text("%d x %d     %.2f ms/帧", width, height, fps > 0 ? 1000.f / fps : 0.f);
                reset |= ImGui::Checkbox("垂直同步", &vsync);
                ImGui::SameLine();
                reset |= ImGui::Button("清空统计");
                // 旧版只显示单次采样，改为同表对比当前、均值和峰值。
                // ImGui::Text("CPU %.2f ms", cpuMs);
                // ImGui::Text("  GPU %.2f ms", gpuMs);
                // ImGui::TextDisabled("  GPU --");
                ImGui::TextDisabled("主线程含等待    最近 %d / 120 帧", history[Frame].size);
                if (ImGui::BeginTable("Timings", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchSame,
                                      {ImGui::GetFontSize() * 19, 0}))
                {
                    ImGui::TableSetupColumn("阶段 ms", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 6);
                    ImGui::TableSetupColumn("当前");
                    ImGui::TableSetupColumn("平均");
                    ImGui::TableSetupColumn("峰值");
                    ImGui::TableHeadersRow();
                    const char* names[Count] = {"整帧", "场景 CPU", "事件/准备", "界面更新", "动画更新",
                        "清空缓冲", "相机/状态", "模型绘制", "深度复制", "流体绘制", "天空绘制",
                        "时间戳提交", "ImGui 绘制", "交换缓冲", "帧末清理", "场景 GPU"};
                    for (int i = 0; i < Count; ++i)
                    {
                        const auto& h = history[i];
                        if (!h.size || (h.peak == 0 && i != GPU))
                        {
                            continue;
                        }
                        ImGui::TableNextColumn();
                        ImGui::TextUnformatted(names[i]);
                        for (double value : {h.current, h.sum / h.size, h.peak})
                        {
                            ImGui::TableNextColumn();
                            ImGui::Text("%.2f", value);
                        }
                    }
                    ImGui::EndTable();
                }
                ImGui::Separator();
                ImGui::Text("绘制调用 %llu    批次 %s%llu", draws.calls,
                            draws.unknownBatches ? ">=" : "", draws.batches);
                ImGui::Text("三角形 %llu    顶点 %llu", draws.triangles, draws.vertices + meshes.vertices);
                ImGui::Text("索引 %llu    网格缓冲 %.2f MiB", draws.indices, meshes.bytes / 1048576.0);
                ImGui::Text("网格提交 %llu   蒙皮 %llu   播放 %llu", meshes.submitted, meshes.skinned, meshes.playing);
                if (draws.indirect)
                {
                    ImGui::TextDisabled("几何数量不含间接绘制");
                }
            }
            ImGui::End();
        }
    };
}
