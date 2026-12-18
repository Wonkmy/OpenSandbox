#pragma once
#include "Material.h"
#include <deque>
#include <OpenSandbox/Context/Driver.h>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <filesystem>
#include <span>
#include <unordered_set>
#include <vector>

namespace OpenSandbox::Render
{
    class Animation;
    struct MeshStats
    {
        uint64_t submitted = 0, skinned = 0, playing = 0, vertices = 0, bytes = 0;
        std::unordered_set<uint32_t> buffers;
    };
    // 材质名 -> 漫反射贴图，文件名相对模型目录解析，也可传绝对路径。
    using DiffuseOverrides = std::map<std::string, std::filesystem::path>;

    struct Vertex
    {
        glm::vec3 position;
        glm::vec3 normal;
        glm::vec2 uv;
    };

    class Mesh
    {
    public:
        // 仅在当前线程的统计区间内收集场景数据。
        inline static thread_local MeshStats* stats = nullptr;
        void Upload(std::span<const Vertex> vertices, std::span<const uint32_t> indices);
        void Load(const std::filesystem::path& path, const DiffuseOverrides& overrides = {});
        void LoadOBJ(const std::filesystem::path& path);
        void LoadFBX(const std::filesystem::path& path, const DiffuseOverrides& overrides = {});
        Animation* GetAnimation() const { return animation.get(); }
        void UpdateAnimation(float delta);
        // 传入已绑定的材质程序时按 usemtl 分批设置参数；不传则沿用调用方的着色器。
        void Draw(Context::Driver& driver, const Data::PipelineState& state,
                  Resources::ShaderProgram* shader = nullptr) const;
        bool HasMaterials() const { return !materials.empty(); }
        std::string warnings;

        glm::vec3 center{0};
        float extent = 0;

    private:
        bool skinned = false;
        std::shared_ptr<Animation> animation;
        Buffers::VertexBuffer vbo;
        struct Part
        {
            Buffers::IndexBuffer ibo;
            Buffers::VertexArray vao;
            uint32_t indexCount = 0;
            std::string name;
        };
        std::deque<Part> parts;
        std::map<std::string, Material> materials;
        void AddPart(std::span<const uint32_t> indices);
        void UploadGroups(std::span<const Vertex> vertices, const std::map<std::string, std::vector<uint32_t>>& groups);
    };
}
