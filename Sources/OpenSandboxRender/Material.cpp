#include "Material.h"
#include "Environment.h"
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <cstdlib>
#include <vector>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#define STBI_MAX_DIMENSIONS 16384
#include <stb_image.h>

using namespace OpenSandbox;

static std::string PathText(const std::filesystem::path& path)
{
    auto text = path.u8string();
    return std::string(text.begin(), text.end());
}

Render::Texture Render::LoadTexture(const std::filesystem::path& path, bool srgb)
{
    // 用文件系统路径读取，支持 Windows 中文目录。
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    const std::streamoff size = file.tellg();
    if (!file || size <= 0 || size > INT32_MAX)
    {
        throw std::runtime_error("无法读取贴图 " + PathText(path));
    }
    std::vector<stbi_uc> data(static_cast<size_t>(size));
    if (!file.seekg(0).read(reinterpret_cast<char*>(data.data()), size))
    {
        throw std::runtime_error("贴图读取失败 " + PathText(path));
    }
    try
    {
        return LoadTextureMemory(data.data(), data.size(), srgb);
    }
    catch (const std::runtime_error& error)
    {
        throw std::runtime_error(std::string(error.what()) + " " + PathText(path));
    }
}

// 外部图片和 FBX 内嵌图片使用同一套解码、翻转及上传逻辑。
Render::Texture Render::LoadTextureMemory(const void* bytes, size_t size, bool srgb)
{
    if (!bytes || !size || size > INT32_MAX)
    {
        throw std::runtime_error("贴图数据无效");
    }
    int width, height, channels;
    stbi_set_flip_vertically_on_load_thread(1);
    std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
        stbi_load_from_memory(static_cast<const stbi_uc*>(bytes), int(size), &width, &height, &channels, 4), stbi_image_free);
    if (!pixels)
    {
        throw std::runtime_error("贴图解码失败");
    }
    auto format = srgb ? Settings::EInternalFormat::SRGB8_ALPHA8 : Settings::EInternalFormat::RGBA8;
    auto texture = std::make_shared<Resources::Texture2D>(width, height, format, true);
    texture->Upload(pixels.get(), Settings::EPixelFormat::RGBA, Settings::EPixelType::UNSIGNED_BYTE);
    if (texture->GetMipLevels() > 1)
    {
        texture->GenerateMipmaps();
    }
    return texture;
}

void Render::LoadMaterialProgram(Resources::ShaderProgram& shader)
{
    LoadProgram(shader, RENDER_PATH "Material.vert", RENDER_PATH "Material.frag");
}

void Render::Material::Apply(Resources::ShaderProgram& shader) const
{
    shader.SetUniform("kd", diffuse);
    shader.SetUniform("ka", ambient);
    shader.SetUniform("ks", specular);
    shader.SetUniform("ke", emission);
    shader.SetUniform("shininess", shininess);
    shader.SetUniform("opacity", opacity);
    shader.SetUniform("bumpScale", bumpScale);
    shader.SetUniform("bump", int(bump));
    // 纹理单元与 Material.frag 一致，环境贴图使用的单元 7 保持不变。
    auto bind = [&](const Texture& map, int slot, const char* flag)
    {
        shader.SetUniform(flag, int(map != nullptr));
        if (map)
        {
            map->Bind(slot);
        }
    };
    bind(diffuseMap, 0, "hasDiffuse");
    bind(specularMap, 1, "hasSpecular");
    bind(opacityMap, 2, "hasOpacity");
    bind(normalMap, 3, "hasNormal");
    bind(emissionMap, 4, "hasEmission");
}

// 跳过常见贴图选项，保留路径中的空格。
static std::string MapName(std::istringstream& row, float& strength)
{
    std::string name;
    while (row >> std::ws && row.peek() == '-')
    {
        std::string option, value;
        row >> option;
        if (option == "-bm")
        {
            row >> strength;
        }
        else if (option == "-s" || option == "-o" || option == "-t")
        {
            for (int i = 0; i < 3; ++i)
            {
                row >> std::ws;
                auto start = row.tellg();
                row >> value;
                char* tail = nullptr;
                std::strtof(value.c_str(), &tail);
                if (tail == value.c_str() || *tail)
                {
                    row.clear();
                    row.seekg(start);
                    break;
                }
            }
        }
        else
        {
            row >> value;
            if (option == "-mm")
            {
                row >> value;
            }
        }
    }
    std::getline(row, name);
    if (name.size() >= 2 && name.front() == '"' && name.back() == '"')
    {
        name = name.substr(1, name.size()-2);
    }
    return name;
}

void Render::LoadMTL(const std::filesystem::path& path, std::map<std::string, Material>& materials,
                     std::string& warnings)
{
    std::ifstream file(path);
    if (!file)
    {
        warnings += "找不到材质库 " + PathText(path) + "\n";
        return;
    }
    // 同一个材质库中重复引用的贴图只上传一次。
    std::map<std::pair<std::filesystem::path, bool>, Texture> textures;
    Material* m = nullptr;
    std::string line;
    while (std::getline(file, line))
    {
        if (line.starts_with("\xEF\xBB\xBF"))
        {
            line.erase(0, 3);
        }
        line = line.substr(0, line.find('#'));
        line.erase(line.find_last_not_of(" \t\r") + 1);
        std::istringstream row(line);
        std::string key;
        row >> key;
        if (key == "newmtl")
        {
            std::string name;
            std::getline(row >> std::ws, name);
            m = &materials[name];
            *m = Material{};
            continue;
        }
        if (!m)
        {
            continue;
        }
        if (key == "Kd" || key == "Ka" || key == "Ks" || key == "Ke")
        {
            auto& c = key == "Kd" ? m->diffuse : key == "Ka" ? m->ambient :
                      key == "Ks" ? m->specular : m->emission;
            row >> c.r >> c.g >> c.b;
        }
        else if (key == "Ns")
        {
            row >> m->shininess;
        }
        else if (key == "d" || key == "Tr")
        {
            row >> m->opacity;
            if (key == "Tr")
            {
                m->opacity = 1 - m->opacity;
            }
        }
        else
        {
            Texture* target = nullptr;
            if (key == "map_Kd") { target = &m->diffuseMap; }
            else if (key == "map_Ks") { target = &m->specularMap; }
            else if (key == "map_d") { target = &m->opacityMap; }
            else if (key == "map_Ke") { target = &m->emissionMap; }
            else if (key == "norm" || key == "map_Kn" || key == "map_Bump" ||
                     key == "map_bump" || key == "bump" || key == "Bump")
            {
                target = &m->normalMap;
                m->bump = key != "norm" && key != "map_Kn";
            }
            else
            {
                continue;
            }

            const auto name = MapName(row, m->bumpScale);
            const bool srgb = key == "map_Kd" || key == "map_Ke";
            try
            {
                const auto mapPath = (path.parent_path() / std::u8string(name.begin(), name.end())).lexically_normal();
                auto [it, added] = textures.try_emplace(std::make_pair(mapPath, srgb));
                if (added)
                {
                    it->second = LoadTexture(mapPath, srgb);
                }
                *target = it->second;
            }
            catch (const std::exception& error)
            {
                warnings += std::string(error.what()) + "\n";
            }
        }
    }
}
