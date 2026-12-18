#pragma once

#include <OpenSandbox/Context/Driver.h>
#include <OpenSandbox/Resources/ShaderProgram.h>
#include <OpenSandbox/Resources/TextureCube.h>

namespace OpenSandbox::Render
{
    // 片元着色器可以通过 #include "Environment.glsl" 复用环境光和反射。
    void LoadProgram(Resources::ShaderProgram& shader, const char* vs, const char* fs);

    struct EnvironmentSettings
    {
        glm::vec3 sky{0.24f, 0.53f, 0.88f};
        float ambient = 1.0f, sunlight = 5.0f;
        float azimuth = -143, elevation = 33, clouds = 0.45f;
        glm::vec2 cloudOffset{0.0f};
        bool visible = true;
        // 可选的线性颜色天空盒，由调用方持有，使用纹理单元 7。
        const Resources::TextureCube* cubemap = nullptr;
    };

    // 在图形上下文初始化后创建，退出上下文前释放。
    class Environment
    {
    public:
        Environment();
        EnvironmentSettings settings;
        void Apply(Resources::ShaderProgram& shader) const;
        void DrawSky(Context::Driver& driver, const glm::mat4& view, const glm::mat4& projection);

    private:
        Resources::ShaderProgram program;
        Buffers::VertexArray vao;
    };
}
