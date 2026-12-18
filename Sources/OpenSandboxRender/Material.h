#pragma once
#include <OpenSandbox/Resources/ShaderProgram.h>
#include <OpenSandbox/Resources/Texture2D.h>
#include <filesystem>
#include <map>
#include <memory>

namespace OpenSandbox::Render
{
    using Texture = std::shared_ptr<Resources::Texture2D>;

    // 颜色贴图按 sRGB 解码，法线、透明度等数据贴图传 false。
    Texture LoadTexture(const std::filesystem::path& path, bool srgb = true);
    Texture LoadTextureMemory(const void* bytes, size_t size, bool srgb);
    void LoadMaterialProgram(Resources::ShaderProgram& shader);

    struct Material
    {
        glm::vec3 diffuse{1}, ambient{1}, specular{0}, emission{0};
        float shininess = 32, opacity = 1, bumpScale = 1;
        Texture diffuseMap, specularMap, opacityMap, normalMap, emissionMap;
        bool bump = false;

        void Apply(Resources::ShaderProgram& shader) const;
    };

    void LoadMTL(const std::filesystem::path& path, std::map<std::string, Material>& materials,
                 std::string& warnings);
}
