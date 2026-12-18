#include "Animation.h"
#include <ufbx.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
#include <string_view>

namespace OpenSandbox::Render
{
    static std::string NodeName(const ufbx_node* node)
    {
        std::string name(node->name.data, node->name.length);
        // 不同导出文件可能带有不同的命名空间，例如 Rig:Bip001。
        return name.substr(name.find_last_of(':') + 1);
    }

    // 单帧通道也参与采样，但不能单独构成可播放的片段。
    static bool ReadKeyRange(const ufbx_anim_stack& stack, const ufbx_node& node, double& first, double& last)
    {
        bool animated = false;
        for (size_t k = 0; k < stack.layers.count; ++k)
        {
            auto props = ufbx_find_anim_props(stack.layers.data[k], &node.element);
            for (size_t p = 0; p < props.count; ++p)
            {
                const auto& prop = props.data[p];
                std::string_view name(prop.prop_name.data, prop.prop_name.length);
                if (!prop.anim_value || (name != UFBX_Lcl_Translation &&
                    name != UFBX_Lcl_Rotation && name != UFBX_Lcl_Scaling))
                {
                    continue;
                }
                for (auto* curve : prop.anim_value->curves)
                {
                    if (curve && curve->keyframes.count)
                    {
                        animated = true;
                        const auto& keys = curve->keyframes;
                        if (keys.count > 1)
                        {
                            first = std::min(first, keys.data[0].time);
                            last = std::max(last, keys.data[keys.count-1].time);
                        }
                    }
                }
            }
        }
        return animated;
    }

    Animation::Animation(std::shared_ptr<ufbx_scene> scene, std::vector<Vertex> vertices,
                         std::vector<uint32_t> nodes) :
        model(std::move(scene)), rest(std::move(vertices)), meshNodes(std::move(nodes))
    {
        AddClips(model, "");
    }

    void Animation::AddClips(const std::shared_ptr<ufbx_scene>& source, const std::string& prefix)
    {
        // 只匹配能影响网格的节点及其父节点，重名时不猜测绑定关系。
        std::set<const ufbx_node*> targets;
        auto addParents = [&](const ufbx_node* node)
        {
            while (node && !node->is_root && targets.insert(node).second)
            {
                node = node->parent;
            }
        };
        for (uint32_t id : meshNodes)
        {
            addParents(model->nodes.data[id]);
        }
        for (size_t i = 0; i < model->skin_clusters.count; ++i)
        {
            addParents(model->skin_clusters.data[i]->bone_node);
        }
        std::map<std::string, const ufbx_node*> byName;
        for (auto* node : targets)
        {
            auto [it, inserted] = byName.emplace(NodeName(node), node);
            if (!inserted)
            {
                it->second = nullptr;
            }
        }

        for (size_t i = 0; i < source->anim_stacks.count; ++i)
        {
            auto* stack = source->anim_stacks.data[i];
            Track track;
            track.source = source;
            track.stack = stack;
            double first = std::numeric_limits<double>::max(), last = -first;
            std::set<uint32_t> mapped;
            bool ambiguous = false;
            for (size_t j = 0; j < source->nodes.count; ++j)
            {
                auto* node = source->nodes.data[j];
                if (node->is_root)
                {
                    continue;
                }
                const auto* target = node;
                if (source != model)
                {
                    auto it = byName.find(NodeName(node));
                    if (it == byName.end() || !it->second)
                    {
                        continue;
                    }
                    target = it->second;
                }
                else if (!targets.contains(node))
                {
                    continue;
                }
                bool animated = ReadKeyRange(*stack, *node, first, last);
                if (animated && source != model)
                {
                    if (!mapped.insert(target->typed_id).second)
                    {
                        ambiguous = true;
                        break;
                    }
                    track.bindings.emplace_back(node->typed_id, target->typed_id);
                }
            }
            // 排除只有单帧的空 Take。未填写时间范围时使用关键帧范围。
            if (ambiguous || last <= first || !stack->anim)
            {
                continue;
            }
            bool validSpan = stack->time_end > stack->time_begin;
            track.start = validSpan ? stack->time_begin : first;
            track.controls.duration = float((validSpan ? stack->time_end : last) - track.start);
            track.controls.name = prefix + (stack->name.length ? std::string(stack->name.data, stack->name.length)
                                                              : "动作 " + std::to_string(i+1));
            clips.push_back(std::move(track));
        }
    }

    bool Animation::LoadExternal(const std::filesystem::path& path)
    {
        message.clear();
        ufbx_load_opts opts{};
        opts.file_format = UFBX_FILE_FORMAT_FBX;
        opts.target_axes = ufbx_axes_right_handed_y_up;
        opts.target_unit_meters = 1.0;
        opts.ignore_geometry = true;
        opts.skip_skin_vertices = true;
        auto filename = path.u8string();
        ufbx_error error{};
        std::shared_ptr<ufbx_scene> source(
            ufbx_load_file_len(reinterpret_cast<const char*>(filename.data()), filename.size(), &opts, &error),
            ufbx_free_scene);
        if (!source)
        {
            char reason[512]{};
            ufbx_format_error(reason, sizeof(reason), &error);
            message = std::string("动作加载失败 ") + reason;
            return false;
        }
        auto before = clips.size();
        auto file = path.stem().u8string();
        AddClips(source, std::string(file.begin(), file.end()) + " / ");
        if (clips.size() == before)
        {
            message = "未匹配到可播放的动作，请检查关键帧和骨骼名称。";
            return false;
        }
        Select(before);
        return true;
    }

    void Animation::Select(size_t index)
    {
        if (index < clips.size())
        {
            current = int(index);
            playing = false;
            dirty = true;
        }
    }

    void Animation::Play()
    {
        if (current < 0)
        {
            Select(0);
        }
        if (current >= 0)
        {
            auto& clip = clips[current].controls;
            if (clip.time >= clip.duration)
            {
                clip.time = 0;
            }
            playing = true;
            dirty = true;
            message.clear();
        }
    }

    void Animation::Stop()
    {
        Pause();
        Seek(0);
    }

    void Animation::Seek(float seconds)
    {
        if (current >= 0)
        {
            auto& clip = clips[current].controls;
            clip.time = std::clamp(seconds, 0.f, clip.duration);
            dirty = true;
        }
    }

    void Animation::ResetPose()
    {
        current = -1;
        playing = false;
        dirty = true;
    }

    void Animation::Update(float delta, Buffers::VertexBuffer& buffer)
    {
        if (playing)
        {
            auto& clip = clips[current].controls;
            clip.time += delta * clip.speed;
            if (clip.time >= clip.duration)
            {
                clip.time = clip.loop ? std::fmod(clip.time, clip.duration) : clip.duration;
                playing = clip.loop;
            }
            dirty = true;
        }
        if (!dirty)
        {
            return;
        }
        dirty = false;
        if (current < 0)
        {
            buffer.Upload(rest.data());
            return;
        }

        const auto& track = clips[current];
        const double time = track.start + track.controls.time;
        const ufbx_anim* anim = track.stack->anim;
        ufbx_error error{};
        std::unique_ptr<ufbx_anim, decltype(&ufbx_free_anim)> mapped(nullptr, ufbx_free_anim);
        if (track.source != model)
        {
            // 只传递同骨架的局部变换，权重和绑定矩阵始终来自原模型。
            std::vector<ufbx_transform_override> overrides;
            overrides.reserve(track.bindings.size());
            for (auto [from, to] : track.bindings)
            {
                auto transform = ufbx_evaluate_transform(anim, track.source->nodes.data[from], time);
                overrides.push_back({to, transform});
            }
            ufbx_anim_opts options{};
            options.transform_overrides.data = overrides.data();
            options.transform_overrides.count = overrides.size();
            mapped.reset(ufbx_create_anim(model.get(), &options, &error));
            anim = mapped.get();
        }

        ufbx_evaluate_opts opts{};
        opts.evaluate_skinning = true;
        std::unique_ptr<ufbx_scene, decltype(&ufbx_free_scene)> frame(
            anim ? ufbx_evaluate_scene(model.get(), anim, time, &opts, &error) : nullptr, ufbx_free_scene);
        if (!frame)
        {
            char reason[512]{};
            ufbx_format_error(reason, sizeof(reason), &error);
            message = std::string("动作计算失败 ") + reason;
            Pause();
            return;
        }
        if (pose.empty())
        {
            pose = rest;
            // 首次播放才切换为动态缓冲，原 VAO 和材质索引仍然有效。
            buffer.Allocate(rest.size() * sizeof(Vertex), Settings::EBufferUsage::DYNAMIC_DRAW);
        }
        size_t offset = 0;
        for (auto id : meshNodes)
        {
            auto* node = frame->nodes.data[id];
            auto* mesh = node->mesh;
            if (!mesh || !mesh->skinned_position.exists || !mesh->skinned_normal.exists ||
                mesh->num_indices > pose.size() - offset)
            {
                message = "动画网格与原模型不一致";
                Pause();
                return;
            }
            const auto normalMatrix = ufbx_matrix_for_normals(&node->geometry_to_world);
            for (size_t i = 0; i < mesh->num_indices; ++i)
            {
                auto p = ufbx_get_vertex_vec3(&mesh->skinned_position, i);
                auto n = ufbx_get_vertex_vec3(&mesh->skinned_normal, i);
                // 蒙皮输出已在世界空间，只有局部顶点还需要节点变换。
                if (mesh->skinned_is_local)
                {
                    p = ufbx_transform_position(&node->geometry_to_world, p);
                    n = ufbx_transform_direction(&normalMatrix, n);
                }
                pose[offset].position = glm::vec3(float(p.x), float(p.y), float(p.z));
                glm::vec3 normal(float(n.x), float(n.y), float(n.z));
                pose[offset].normal = glm::length(normal) > 0 ? glm::normalize(normal) : rest[offset].normal;
                ++offset;
            }
        }
        if (offset != pose.size())
        {
            message = "动画顶点数量与原模型不一致";
            Pause();
            return;
        }
        buffer.Upload(pose.data());
    }
}
