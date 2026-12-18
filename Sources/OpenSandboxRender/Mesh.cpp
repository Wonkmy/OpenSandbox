#include "Mesh.h"
#include "Animation.h"
#include <glm/glm.hpp>
#include <algorithm>
#include <charconv>
#include <cctype>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>

using namespace OpenSandbox;

void Render::Mesh::Upload(std::span<const Vertex> vertices, std::span<const uint32_t> indices)
{
    if (vertices.empty() || indices.empty() || indices.size() % 3 != 0 ||
        indices.size() > INT32_MAX || *std::max_element(indices.begin(), indices.end()) >= vertices.size())
    {
        throw std::invalid_argument("Invalid triangle mesh");
    }
    glm::vec3 low = vertices.front().position, high = low;
    for (const auto& v : vertices)
    {
        low = glm::min(low, v.position);
        high = glm::max(high, v.position);
    }
    center = (low + high) * 0.5f;
    auto size = high - low;
    extent = std::max({size.x, size.y, size.z});

    animation.reset();
    skinned = false;
    vbo.Allocate(vertices.size_bytes());
    vbo.Upload(vertices.data());
    parts.clear();
    materials.clear();
    warnings.clear();
    AddPart(indices);
}

void Render::Mesh::UpdateAnimation(float delta)
{
    if (animation)
    {
        animation->Update(delta, vbo);
    }
}

void Render::Mesh::AddPart(std::span<const uint32_t> indices)
{
    // 所有材质共享顶点缓冲，各自保留一组索引。
    auto& part = parts.emplace_back();
    part.ibo.Allocate(indices.size_bytes());
    part.ibo.Upload(indices.data());
    const Data::VertexAttribute layout[] = {
        {Settings::EDataType::FLOAT, 3}, {Settings::EDataType::FLOAT, 3}, {Settings::EDataType::FLOAT, 2}
    };
    part.vao.SetLayout(layout, vbo, part.ibo);
    part.indexCount = static_cast<uint32_t>(indices.size());
}

void Render::Mesh::Draw(Context::Driver& driver, const Data::PipelineState& state,
                        Resources::ShaderProgram* shader) const
{
    // 旧版仅绘制一组索引，现在单材质和多材质走同一流程。
    // driver.DrawIndexed(state, vao, Settings::EPrimitiveMode::TRIANGLES, indexCount);
    if (stats && !parts.empty())
    {
        ++stats->submitted;
        stats->skinned += skinned;
        stats->playing += animation && animation->Playing();
        stats->vertices += vbo.GetSize() / sizeof(Vertex);
        // 同一网格的多个实例共享缓冲，显存只计算一次。
        if (stats->buffers.insert(vbo.GetID()).second)
        {
            stats->bytes += vbo.GetSize();
            for (const auto& part : parts)
            {
                stats->bytes += part.ibo.GetSize();
            }
        }
    }
    for (const auto& part : parts)
    {
        if (shader)
        {
            auto it = materials.find(part.name);
            const Material fallback;
            (it == materials.end() ? fallback : it->second).Apply(*shader);
        }
        driver.DrawIndexed(state, part.vao, Settings::EPrimitiveMode::TRIANGLES, part.indexCount);
    }
}

// OBJ 正索引从 1 开始，负索引从当前列表末尾倒数。
static size_t ObjIndex(std::string_view token, size_t count)
{
    int value = 0;
    const auto end = token.data() + token.size();
    auto result = std::from_chars(token.data(), end, value);
    int64_t index = value < 0 ? static_cast<int64_t>(count) + value : int64_t(value) - 1;
    if (result.ec != std::errc{} || result.ptr != end || index < 0 || size_t(index) >= count)
    {
        throw std::runtime_error("OBJ 索引无效");
    }
    return size_t(index);
}

void Render::Mesh::Load(const std::filesystem::path& path, const DiffuseOverrides& overrides)
{
    auto ext = path.extension().string();
    for (char& c : ext)
    {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    if (ext == ".obj")
    {
        LoadOBJ(path);
        for (const auto& [name, file] : overrides)
        {
            auto it = materials.find(name);
            if (it == materials.end() && std::none_of(parts.begin(), parts.end(),
                [&](const Part& part) { return part.name == name; }))
            {
                warnings += "未找到材质 " + name + "\n";
                continue;
            }
            try
            {
                auto texture = LoadTexture(path.parent_path() / file);
                materials[name].diffuseMap = texture;
            }
            catch (const std::exception& error)
            {
                warnings += name + " " + error.what() + "\n";
            }
        }
    }
    else if (ext == ".fbx")
    {
        LoadFBX(path, overrides);
    }
    else
    {
        throw std::runtime_error("仅支持 OBJ 和 FBX");
    }
}

void Render::Mesh::UploadGroups(std::span<const Vertex> vertices, const std::map<std::string, std::vector<uint32_t>>& groups)
{
    if (groups.empty())
    {
        throw std::runtime_error("模型没有三角面");
    }
    auto group = groups.begin();
    Upload(vertices, group->second);
    parts.front().name = group->first;
    while (++group != groups.end())
    {
        AddPart(group->second);
        parts.back().name = group->first;
    }
}

void Render::Mesh::LoadOBJ(const std::filesystem::path& path)
{
    std::ifstream file(path);
    if (!file)
    {
        throw std::runtime_error("无法打开 OBJ");
    }
    std::vector<glm::vec3> positions, normals;
    std::vector<glm::vec2> uvs;
    std::vector<Vertex> vertices;
    // 原单索引表改为按材质归组，同名材质即使分段出现也只绘制一次。
    // std::vector<uint32_t> indices;
    std::map<std::string, std::vector<uint32_t>> groups;
    std::vector<std::filesystem::path> libraries;
    std::string current;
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
        std::string type;
        row >> type;
        if (type == "mtllib")
        {
            std::string names;
            std::getline(row >> std::ws, names);
            // 优先匹配带空格的完整路径，再处理同一行列出的多个库。
            auto full = path.parent_path() / std::u8string(names.begin(), names.end());
            std::error_code error;
            if (names.find('"') == std::string::npos && std::filesystem::is_regular_file(full, error))
            {
                libraries.push_back(full);
            }
            else
            {
                std::istringstream files(names);
                std::string name;
                while (files >> std::quoted(name, '"', '|'))
                {
                    libraries.push_back(path.parent_path() / std::u8string(name.begin(), name.end()));
                }
            }
        }
        else if (type == "usemtl")
        {
            std::getline(row >> std::ws, current);
        }
        else if (type == "v" || type == "vn")
        {
            glm::vec3 p;
            if (!(row >> p.x >> p.y >> p.z))
            {
                throw std::runtime_error("OBJ 坐标无效");
            }
            (type == "v" ? positions : normals).push_back(p);
        }
        else if (type == "vt")
        {
            glm::vec2 uv;
            if (!(row >> uv.x >> uv.y))
            {
                throw std::runtime_error("OBJ 纹理坐标无效");
            }
            uvs.push_back(uv);
        }
        else if (type == "f")
        {
            auto& indices = groups[current];
            const size_t first = vertices.size();
            std::string token;
            while (row >> token && token[0] != '#')
            {
                std::istringstream fields(token);
                std::string p, t, n;
                std::getline(fields, p, '/');
                std::getline(fields, t, '/');
                std::getline(fields, n, '/');
                Vertex v{positions[ObjIndex(p, positions.size())], glm::vec3(0), glm::vec2(0)};
                if (!t.empty())
                {
                    v.uv = uvs[ObjIndex(t, uvs.size())];
                }
                if (!n.empty())
                {
                    v.normal = normals[ObjIndex(n, normals.size())];
                }
                vertices.push_back(v);
            }
            if (vertices.size() < first + 3 || vertices.size() > UINT32_MAX)
            {
                throw std::runtime_error("OBJ 面无效");
            }
            // 三角形和凸多边形按扇形拆分，缺少法线时补面法线。
            glm::vec3 face(0);
            for (size_t i = first + 2; i < vertices.size(); ++i)
            {
                face += glm::cross(vertices[i-1].position - vertices[first].position,
                                   vertices[i].position - vertices[first].position);
                indices.insert(indices.end(), {uint32_t(first), uint32_t(i-1), uint32_t(i)});
            }
            for (size_t i = first; i < vertices.size(); ++i)
            {
                if (glm::dot(vertices[i].normal, vertices[i].normal) == 0)
                {
                    vertices[i].normal = glm::length(face) > 0 ? glm::normalize(face) : glm::vec3(0,1,0);
                }
            }
        }
    }
    if (groups.empty())
    {
        throw std::runtime_error("未找到 OBJ 三角面");
    }
    // OBJ 和 FBX 共用原有的分材质上传流程。
    UploadGroups(vertices, groups);
    if (libraries.empty())
    {
        auto sibling = path;
        sibling.replace_extension(".mtl");
        if (std::filesystem::is_regular_file(sibling))
        {
            libraries.push_back(sibling);
        }
    }
    for (const auto& library : libraries)
    {
        LoadMTL(library, materials, warnings);
    }
    for (auto& part : parts)
    {
        if (part.name.empty() && materials.size() == 1)
        {
            part.name = materials.begin()->first;
        }
        if (!part.name.empty() && !materials.contains(part.name))
        {
            warnings += "未找到材质 " + part.name + "\n";
        }
    }
}
