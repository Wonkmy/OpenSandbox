#pragma once
#include "Mesh.h"

struct ufbx_scene;
struct ufbx_anim_stack;

namespace OpenSandbox::Render
{
    class Animation
    {
    public:
        struct Clip
        {
            std::string name;
            float duration = 0, time = 0, speed = 1;
            bool loop = true;
        };

        Animation(std::shared_ptr<ufbx_scene> scene, std::vector<Vertex> vertices,
                  std::vector<uint32_t> nodes);
        bool LoadExternal(const std::filesystem::path& path);
        void Select(size_t index);
        void Play();
        void Pause() { playing = false; }
        void Stop();
        void Seek(float seconds);
        void ResetPose();
        void Update(float delta, Buffers::VertexBuffer& buffer);

        int Current() const { return current; }
        bool Playing() const { return playing; }
        size_t Count() const { return clips.size(); }
        Clip& GetClip(size_t index) { return clips.at(index).controls; }
        std::string message;

    private:
        struct Track
        {
            Clip controls;
            std::shared_ptr<ufbx_scene> source;
            const ufbx_anim_stack* stack = nullptr;
            double start = 0;
            // 外部动作源节点 -> 当前模型节点。
            std::vector<std::pair<uint32_t, uint32_t>> bindings;
        };
        void AddClips(const std::shared_ptr<ufbx_scene>& source, const std::string& prefix);
        std::shared_ptr<ufbx_scene> model;
        std::vector<Vertex> rest, pose;
        std::vector<uint32_t> meshNodes;
        std::vector<Track> clips;
        int current = -1;
        bool playing = false, dirty = false;
    };
}
