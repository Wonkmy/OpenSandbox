#include "Mesh.h"
#include "Animation.h"
#include <ufbx.h>
#include <glm/glm.hpp>
#include <stdexcept>

using namespace OpenSandbox;

static glm::vec3 ToVec3(ufbx_vec3 v)
{
    return {float(v.x), float(v.y), float(v.z)};
}

static std::filesystem::path TexturePath(ufbx_string name)
{
    if (!name.length)
    {
        return {};
    }
    return std::filesystem::path(std::u8string(name.data, name.data + name.length));
}

static Render::Material ReadMaterial(const ufbx_material& src, const std::filesystem::path& folder,
                                     std::string& warnings, const Render::DiffuseOverrides& overrides)
{
    Render::Material mat;
    const auto& pbr = src.pbr;
    const auto& fbx = src.fbx;
    if (pbr.base_color.has_value)
    {
        mat.diffuse = ToVec3(pbr.base_color.value_vec3);
    }
    else if (fbx.diffuse_color.has_value)
    {
        mat.diffuse = ToVec3(fbx.diffuse_color.value_vec3);
    }
    if (fbx.specular_color.has_value)
    {
        mat.specular = ToVec3(fbx.specular_color.value_vec3);
    }
    if (fbx.specular_exponent.has_value)
    {
        mat.shininess = float(fbx.specular_exponent.value_real);
    }
    if (pbr.emission_color.has_value)
    {
        mat.emission = ToVec3(pbr.emission_color.value_vec3);
    }
    if (pbr.opacity.has_value)
    {
        mat.opacity = float(pbr.opacity.value_real);
    }

    auto load = [&](const ufbx_material_map& map, bool srgb) -> Render::Texture
    {
        if (!map.texture || !map.texture_enabled)
        {
            return {};
        }
        const auto* image = map.texture;
        if (image->file_textures.count)
        {
            image = image->file_textures.data[0];
        }
        try
        {
            // 内嵌贴图直接从内存解码，不在模型目录写临时文件。
            if (image->content.size)
            {
                return Render::LoadTextureMemory(image->content.data, image->content.size, srgb);
            }
            auto path = TexturePath(image->filename);
            if (image->relative_filename.length)
            {
                auto relative = folder / TexturePath(image->relative_filename);
                if (std::filesystem::is_regular_file(relative))
                {
                    path = relative;
                }
            }
            if (!std::filesystem::is_regular_file(path))
            {
                path = folder / path.filename();
            }
            return Render::LoadTexture(path, srgb);
        }
        catch (const std::exception& error)
        {
            warnings += std::string(error.what()) + "\n";
            return {};
        }
    };
    // 手动指定成功后跳过原始路径，避免继续查找导出前的 PSD。
    const std::string name(src.name.data, src.name.length);
    auto overrideIt = overrides.find(name);
    if (overrideIt != overrides.end())
    {
        try
        {
            mat.diffuseMap = Render::LoadTexture(folder / overrideIt->second);
        }
        catch (const std::exception& error)
        {
            warnings += name + " " + error.what() + "\n";
        }
    }
    if (!mat.diffuseMap)
    {
        mat.diffuseMap = load(pbr.base_color.texture ? pbr.base_color : fbx.diffuse_color, true);
    }
    mat.specularMap = load(fbx.specular_color, false);
    mat.emissionMap = load(pbr.emission_color, true);
    mat.opacityMap = load(pbr.opacity, false);
    mat.normalMap = load(pbr.normal_map.texture ? pbr.normal_map : fbx.normal_map, false);
    if (!mat.normalMap && fbx.bump.texture)
    {
        mat.bump = true;
        mat.normalMap = load(fbx.bump, false);
    }
    return mat;
}

void Render::Mesh::LoadFBX(const std::filesystem::path& path, const DiffuseOverrides& overrides)
{
    ufbx_load_opts opts{};
    opts.file_format = UFBX_FILE_FORMAT_FBX;
    // 旧版只读静态网格，现在保留曲线和权重供 CPU 蒙皮。
    // opts.ignore_animation = true;
    // opts.skip_skin_vertices = true;
    opts.generate_missing_normals = true;
    opts.target_axes = ufbx_axes_right_handed_y_up;
    opts.target_unit_meters = 1.0;
    ufbx_error error{};
    const auto filename = path.u8string();
    std::shared_ptr<ufbx_scene> scene(
        ufbx_load_file_len(reinterpret_cast<const char*>(filename.data()), filename.size(), &opts, &error),
        ufbx_free_scene);
    if (!scene)
    {
        char message[512]{};
        ufbx_format_error(message, sizeof(message), &error);
        throw std::runtime_error(message);
    }

    std::vector<Vertex> vertices;
    std::vector<uint32_t> meshNodes;
    std::map<std::string, std::vector<uint32_t>> groups;
    std::map<std::string, const ufbx_material*> used;
    for (size_t i = 0; i < scene->nodes.count; ++i)
    {
        const auto* node = scene->nodes.data[i];
        const auto* mesh = node->mesh;
        if (!mesh || !mesh->num_triangles || !mesh->vertex_position.exists || !mesh->vertex_normal.exists)
        {
            continue;
        }
        if (mesh->num_indices > UINT32_MAX - vertices.size())
        {
            throw std::runtime_error("FBX 顶点过多");
        }
        // 动画帧必须沿用初始顶点顺序，才能复用 UV 和每个材质的索引。
        meshNodes.push_back(node->typed_id);
        const auto& transform = node->geometry_to_world;
        auto normals = ufbx_matrix_for_normals(&transform);
        bool mirrored = ufbx_matrix_determinant(&transform) < 0;
        uint32_t base = uint32_t(vertices.size());
        for (size_t j = 0; j < mesh->num_indices; ++j)
        {
            auto p = ufbx_get_vertex_vec3(&mesh->vertex_position, j);
            auto n = ufbx_get_vertex_vec3(&mesh->vertex_normal, j);
            ufbx_vec2 uv{};
            if (mesh->vertex_uv.exists)
            {
                uv = ufbx_get_vertex_vec2(&mesh->vertex_uv, j);
            }
            glm::vec3 normal = ToVec3(ufbx_transform_direction(&normals, n));
            normal = glm::length(normal) > 0 ? glm::normalize(normal) : glm::vec3(0,1,0);
            vertices.push_back({ToVec3(ufbx_transform_position(&transform, p)), normal,
                                {float(uv.x), float(uv.y)}});
        }

        std::vector<uint32_t> triangles(mesh->max_face_triangles * 3);
        for (size_t j = 0; j < mesh->faces.count; ++j)
        {
            auto face = mesh->faces.data[j];
            if (face.num_indices < 3 || (j < mesh->face_hole.count && mesh->face_hole.data[j]))
            {
                continue;
            }
            auto count = ufbx_triangulate_face(triangles.data(), triangles.size(), mesh, face);
            if (count == 0)
            {
                continue;
            }
            // 同一个网格的不同实例可以绑定不同的材质，优先读取节点材质槽。
            uint32_t slot = j < mesh->face_material.count ? mesh->face_material.data[j] : 0;
            const auto& slots = node->materials.count ? node->materials : mesh->materials;
            const auto* material = slot < slots.count ? slots.data[slot] : nullptr;
            std::string key;
            if (material)
            {
                key = std::to_string(material->typed_id);
                used[key] = material;
            }
            auto& indices = groups[key];
            for (size_t k = 0; k < size_t(count)*3; k += 3)
            {
                indices.push_back(base + triangles[k]);
                indices.push_back(base + triangles[k + (mirrored ? 2 : 1)]);
                indices.push_back(base + triangles[k + (mirrored ? 1 : 2)]);
            }
        }
    }
    UploadGroups(vertices, groups);
    skinned = scene->skin_deformers.count > 0;
    if (scene->skin_deformers.count || scene->anim_stacks.count || scene->bones.count)
    {
        animation = std::make_shared<Animation>(scene, std::move(vertices), std::move(meshNodes));
    }
    for (const auto& [key, material] : used)
    {
        materials[key] = ReadMaterial(*material, path.parent_path(), warnings, overrides);
    }
    for (const auto& [name, file] : overrides)
    {
        bool found = false;
        for (const auto& [key, material] : used)
        {
            if (name == std::string_view(material->name.data, material->name.length))
            {
                found = true;
                break;
            }
        }
        if (!found)
        {
            warnings += "未找到材质 " + name + "\n";
        }
    }
}
