#include "FluidTool.h"
#include <OpenSandboxRender/Animation.h>
#include <glm/trigonometric.hpp>
#include <imgui.h>
#include <algorithm>
#include <cmath>

using namespace OpenSandbox;

static void DrawPlayback(Render::Animation& animation)
{
    if (animation.Count() == 0)
    {
        ImGui::TextDisabled("暂无可播放动作");
        return;
    }
    int current = animation.Current();
    const char* preview = current < 0 ? "初始姿势" : animation.GetClip(current).name.c_str();
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##clip", preview))
    {
        if (ImGui::Selectable("初始姿势", current < 0))
        {
            animation.ResetPose();
        }
        for (size_t i = 0; i < animation.Count(); ++i)
        {
            ImGui::PushID(int(i));
            if (ImGui::Selectable(animation.GetClip(i).name.c_str(), int(i) == current))
            {
                animation.Select(i);
            }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    if (ImGui::Button(animation.Playing() ? "暂停动作" : "播放动作"))
    {
        if (animation.Playing())
        {
            animation.Pause();
        }
        else
        {
            animation.Play();
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("停止"))
    {
        animation.Stop();
    }
    if (animation.Current() >= 0)
    {
        auto& clip = animation.GetClip(animation.Current());
        ImGui::SameLine();
        ImGui::Checkbox("循环", &clip.loop);
        ImGui::SliderFloat("倍速", &clip.speed, 0.1f, 3.0f, "%.2f x", ImGuiSliderFlags_AlwaysClamp);
        float seconds = clip.time;
        if (ImGui::SliderFloat("时间", &seconds, 0, clip.duration, "%.2f 秒"))
        {
            animation.Pause();
            animation.Seek(seconds);
        }
        ImGui::TextDisabled("%.2f / %.2f 秒", clip.time, clip.duration);
    }
}

void FluidTool::UpdatePanel()
{
    auto& io = ImGui::GetIO();
    auto& lighting = environment.settings;
    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize({panel, io.DisplaySize.y});
    ImGui::Begin("Surface", nullptr, ImGuiWindowFlags_NoDecoration & ~ImGuiWindowFlags_NoScrollbar
        | ImGuiWindowFlags_NoMove);
    ImGui::TextColored({0.32f, 0.87f, 0.84f, 1}, "流体工具    /    三维表面");
    ImGui::SetNextItemWidth(-1);
    ImGui::Combo("##preset", &mode, "水面\0岩浆\0气流\0");
    Surface& s = surfaces[mode];
    auto& [yaw, pitch, distance, target] = views[mode];
    float& time = times[mode];
    ImGui::SeparatorText("流动");
    ImGui::SliderFloat(mode == 0 ? "波高" : mode == 1 ? "翻涌" : "起伏", &s.height, 0, 1);
    ImGui::SliderFloat(mode == 0 ? "波长" : mode == 1 ? "岩块尺度" : "弯曲尺度", &s.length, 1, 8);
    ImGui::SliderFloat("流速", &s.speed, 0, 5);
    ImGui::SliderFloat("流向", &s.direction, -180, 180, "%.0f 度");
    ImGui::SliderFloat(mode == 0 ? "细节" : mode == 1 ? "粗糙度" : "湍流", &s.detail, 0, 1);
    ImGui::SeparatorText("外观");
    ImGui::ColorEdit3(mode == 0 ? "深水" : mode == 1 ? "冷壳" : "雾色", &s.base.x);
    ImGui::ColorEdit3(mode == 0 ? "浅水" : mode == 1 ? "熔体" : "流线", &s.crest.x);
    ImGui::Checkbox("线框", &wire);
    ImGui::SameLine();
    ImGui::Checkbox("暂停流体", &paused);
    if (ImGui::Button("重置参数", {130, 0}))
    {
        s = defaults[mode];
        if (mode == 0)
        {
            water = Water{};
            lighting = Render::EnvironmentSettings{};
        }
        else if (mode == 1)
        {
            lava = Lava{};
        }
        else
        {
            air = Air{};
        }
        time = 0;
    }
    ImGui::SameLine();
    if (ImGui::Button("重置视角", {-1, 0}))
    {
        views[mode] = initialViews[mode];
        if (mode == 0 && !lighting.visible)
        {
            pitch = 0.58f;
        }
    }
    ImGui::Separator();
    ImGui::TextDisabled("左键旋转  右键平移  滚轮缩放");
    if (mode == 0)
    {
        ImGui::PushItemWidth(145);
        // 模型改由代码加载，不再显示拖放提示。
        // ImGui::TextDisabled("拖入 OBJ 文件加载模型");
        if (!importError.empty())
        {
            ImGui::TextWrapped("%s", importError.c_str());
        }
        /* 原界面只控制一个模型，改成按实例分别编辑。
        if (imported && ImGui::CollapsingHeader("外部模型", ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGui::DragFloat3("位置", &meshPosition.x, 0.02f, 0, 0, "%.2f");
            ImGui::SliderFloat("大小", &meshSize, 0.1f, 12);
            ImGui::SliderFloat("旋转", &meshYaw, -180, 180);
            if (ImGui::Button("移除模型"))
            {
                imported.reset();
            }
        }
        */
        if (!models.empty() && ImGui::CollapsingHeader("外部模型", ImGuiTreeNodeFlags_DefaultOpen))
        {
            for (size_t i = 0; i < models.size(); ++i)
            {
                auto& item = models[i];
                auto name = item.path.filename().u8string();
                ImGui::PushID(static_cast<int>(i));
                bool remove = false;
                if (ImGui::TreeNodeEx("model", ImGuiTreeNodeFlags_DefaultOpen, "%d  %s",
                                      static_cast<int>(i + 1), reinterpret_cast<const char*>(name.c_str())))
                {
                    ImGui::PushItemWidth(178);
                    ImGui::DragFloat3("位置", &item.position.x, 0.02f, 0, 0, "%.2f");
                    ImGui::DragFloat3("旋转", &item.rotation.x, 0.5f, 0, 0, "%.1f");
                    ImGui::DragFloat3("缩放", &item.scale.x, 0.01f, 0, 0, "%.3f");
                    ImGui::PopItemWidth();
                    if (auto* animation = item.mesh->GetAnimation())
                    {
                        ImGui::SeparatorText("模型动画");
                        ImGui::SetNextItemWidth(-1);
                        ImGui::InputTextWithHint("##animationPath", "外部动作 FBX 路径",
                                                 item.animationPath, sizeof(item.animationPath));
                        if (ImGui::Button("加载动作"))
                        {
                            std::string path(item.animationPath);
                            if (path.size() >= 2 && path.front() == '"' && path.back() == '"')
                            {
                                path = path.substr(1, path.size()-2);
                            }
                            AddAnimation(i, std::filesystem::path(std::u8string(path.begin(), path.end())));
                        }
                        if (!animation->message.empty())
                        {
                            ImGui::TextWrapped("%s", animation->message.c_str());
                        }
                        DrawPlayback(*animation);
                    }
                    if (!item.mesh->warnings.empty())
                    {
                        ImGui::TextWrapped("%s", item.mesh->warnings.c_str());
                    }
                    remove = ImGui::Button("移除模型");
                    ImGui::TreePop();
                }
                ImGui::PopID();
                if (remove)
                {
                    models.erase(models.begin() + i);
                    break;
                }
            }
        }
        // 动画时钟独立于流体暂停开关和面板展开状态，在采集场景深度前更新。
        stats.Mark(Render::StatsPanel::UI);
        for (auto& item : models)
        {
            item.mesh->UpdateAnimation(io.DeltaTime);
        }
        stats.Mark(Render::StatsPanel::AnimationUpdate);
        if (ImGui::CollapsingHeader("白沫与岩石", ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGui::Checkbox("显示岩石", &water.rocks);
            ImGui::SliderFloat("石块大小", &water.rockSize, 0.5f, 1.5f);
            ImGui::SliderFloat("岸沫宽度", &water.shore, 0, 1);
            ImGui::SliderFloat("白沫浓度", &water.foam, 0, 1);
            ImGui::SliderFloat("浪尖阈值", &water.threshold, 0, 0.8f);
            ImGui::SliderFloat("白沫密度", &water.foamScale, 0.3f, 3);
        }
        if (ImGui::CollapsingHeader("波浪细节"))
        {
            ImGui::SliderFloat("陡度", &water.steepness, 0, 1);
            ImGui::SliderFloat("细波强度", &water.ripples, 0, 0.35f);
            ImGui::SliderFloat("细波密度", &water.scale, 0.3f, 3);
        }
        if (ImGui::CollapsingHeader("水体光学"))
        {
            ImGui::SliderFloat("水深", &water.depth, 0.2f, 8);
            ImGui::SliderFloat("吸收", &water.absorption, 0, 3);
            ImGui::SliderFloat("折射率", &water.refraction, 1.01f, 1.6f);
            ImGui::SliderFloat("焦散", &water.caustics, 0, 2);
            ImGui::SliderFloat("反射", &water.reflection, 0, 2);
        }
        if (ImGui::CollapsingHeader("天空与光照"))
        {
            ImGui::Checkbox("环境背景", &lighting.visible);
            ImGui::SliderFloat("环境光", &lighting.ambient, 0, 2);
            ImGui::ColorEdit3("天色", &lighting.sky.x);
            ImGui::SliderFloat("云量", &lighting.clouds, 0, 1);
            ImGui::SliderFloat("日光强度", &lighting.sunlight, 0, 12);
            ImGui::SliderFloat("太阳方位", &lighting.azimuth, -180, 180);
            ImGui::SliderFloat("太阳高度", &lighting.elevation, 5, 90);
            ImGui::SliderFloat("粗糙度", &water.roughness, 0.025f, 0.35f);
        }
        ImGui::PopItemWidth();
    }
    else if (mode == 1)
    {
        ImGui::SeparatorText("熔岩与冷壳");
        ImGui::SliderFloat("冷却", &lava.cooling, 0, 1);
        ImGui::SliderFloat("裂隙宽度", &lava.fissure, 0.02f, 0.45f);
        ImGui::SliderFloat("炽热度", &lava.heat, 0.3f, 2);
        ImGui::SliderFloat("扭曲", &lava.shear, 0, 1.5f);
        ImGui::SliderInt("火星数量", &lava.sparks, 0, 400, "%d", ImGuiSliderFlags_AlwaysClamp);
    }
    else
    {
        ImGui::SeparatorText("气流与涡旋");
        ImGui::SliderInt("流线数量", &air.streams, 30, 600, "%d", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SliderFloat("旋涡强度", &air.swirl, 0, 4);
        ImGui::SliderFloat("扩散", &air.spread, 0.2f, 2);
        ImGui::SliderFloat("尾迹长度", &air.trail, 0.15f, 2);
        ImGui::SliderFloat("流线粗细", &air.width, 0.25f, 3);
        ImGui::SliderFloat("雾量", &air.mist, 0, 2);
    }
    grid = mode == 0 ? (lighting.visible ? 352 : 224) : 192;
    if (mode == 2)
    {
        ImGui::TextDisabled("三维流线    %.0f FPS", io.Framerate);
    }
    else
    {
        ImGui::TextDisabled("网格 %d x %d    %.0f FPS", grid, grid, io.Framerate);
    }
    ImGui::End();

    if (!io.WantCaptureMouse)
    {
        if (ImGui::IsMouseDragging(ImGuiMouseButton_Left))
        {
            yaw -= io.MouseDelta.x * 0.007f;
            pitch = std::clamp(pitch + io.MouseDelta.y * 0.007f, 0.08f, 1.55f);
        }
        if (ImGui::IsMouseDragging(ImGuiMouseButton_Right))
        {
            // 在视平面上移动观察中心，按焦距换算每个屏幕像素的位移。
            glm::vec3 right(cosf(yaw), 0, -sinf(yaw));
            glm::vec3 up(-sinf(pitch)*sinf(yaw), cosf(pitch), -sinf(pitch)*cosf(yaw));
            float units = 2.0f * distance * tanf(glm::radians(22.5f)) / io.DisplaySize.y;
            target += units * (up * io.MouseDelta.y - right * io.MouseDelta.x);
        }
        distance = std::clamp(distance - io.MouseWheel, 3.0f, 36.0f);
    }
    if (!paused)
    {
        // 积分流速，拖动速度滑块时保持波形连续。
        time += std::min(io.DeltaTime, 0.05f) * s.speed;
    }
}
