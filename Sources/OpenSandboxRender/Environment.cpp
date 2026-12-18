#include "Environment.h"
#include <glm/gtc/matrix_transform.hpp>
#include <cmath>
#include <fstream>
#include <sstream>
#include <stdexcept>

using namespace OpenSandbox;

static std::string ReadShader(const char* path)
{
    std::ifstream file(path);
    if (!file)
    {
        throw std::runtime_error(std::string("Cannot open ") + path);
    }
    std::ostringstream source;
    source << file.rdbuf();
    return source.str();
}

static void CompileStage(Resources::ShaderStage& stage, const char* path)
{
    // GLSL 默认不支持 include，只展开约定的共享环境文件。
    std::string source = ReadShader(path);
    const std::string marker = R"(#include "Environment.glsl")";
    const auto pos = source.find(marker);
    if (pos != std::string::npos)
    {
        source.replace(pos, marker.size(), ReadShader(RENDER_PATH "Environment.glsl"));
    }
    stage.Upload(source);
    auto result = stage.Compile();
    if (!result.Success)
    {
        throw std::runtime_error(std::string(path) + "\n" + result.Log);
    }
}

void Render::LoadProgram(Resources::ShaderProgram& shader, const char* vs, const char* fs)
{
    Resources::ShaderStage vertex(Settings::EShaderType::VERTEX);
    Resources::ShaderStage fragment(Settings::EShaderType::FRAGMENT);
    CompileStage(vertex, vs);
    CompileStage(fragment, fs);
    shader.Attach(vertex);
    shader.Attach(fragment);
    auto result = shader.Link();
    if (!result.Success)
    {
        throw std::runtime_error(result.Log);
    }
    shader.DetachAll();
}

Render::Environment::Environment()
{
    LoadProgram(program, RENDER_PATH "Sky.vert", RENDER_PATH "Sky.frag");
}

void Render::Environment::Apply(Resources::ShaderProgram& shader) const
{
    const float az = glm::radians(settings.azimuth);
    const float el = glm::radians(settings.elevation);
    shader.SetUniform("sun", glm::vec3(sinf(az)*cosf(el), sinf(el), cosf(az)*cosf(el)));
    shader.SetUniform("sky", settings.sky);
    shader.SetUniform("ambient", settings.ambient);
    shader.SetUniform("clouds", settings.clouds);
    shader.SetUniform("sunlight", settings.sunlight);
    shader.SetUniform("cloudOffset", settings.cloudOffset);
    shader.SetUniform("useSkyCube", int(settings.cubemap != nullptr));
    if (settings.cubemap)
    {
        settings.cubemap->Bind(7);
    }
}

void Render::Environment::DrawSky(Context::Driver& driver, const glm::mat4& view, const glm::mat4& projection)
{
    if (!settings.visible)
    {
        return;
    }
    // 不继承物体的线框和混合设置，保留已经绘制的场景深度。
    auto state = driver.CreatePipelineState();
    state.Culling = false;
    state.DepthTest = true;
    state.DepthWriting = false;
    state.Blending = false;
    state.RasterizationMode = Settings::ERasterizationMode::FILL;
    program.Bind();
    Apply(program);
    program.SetUniform("inverseSky", glm::inverse(projection * glm::mat4(glm::mat3(view))));
    driver.Draw(state, vao, Settings::EPrimitiveMode::TRIANGLES, 3);
    program.Unbind();
}
