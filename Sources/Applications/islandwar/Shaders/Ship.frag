#version 460 core
#include "Environment.glsl" //! #include "../../../OpenSandboxRender/Shaders/Environment.glsl"

// 名称和纹理单元与 OpenSandboxRender 的 Material::Apply 对应。
layout(binding = 0) uniform sampler2D diffuseMap;
uniform int hasDiffuse;
uniform vec3 kd, eye;
uniform float opacity;
in vec3 world, normal;
in vec2 texCoord;
out vec4 color;

void main()
{
    vec4 albedo = hasDiffuse != 0 ? texture(diffuseMap, texCoord) : vec4(1.0);
    if (albedo.a * opacity < 0.5)
    {
        discard;
    }
    vec3 n = normalize(normal);// 法线
    vec3 viewDir = normalize(eye - world);// 视线方向
    float diffuse = max(dot(n, sun), 0.0);// 漫反射
    float specular = pow(max(dot(n, normalize(viewDir + sun)), 0.0), 32.0);// 高光反射
    vec3 light = kd * albedo.rgb * (0.65 * ambientLight() + vec3(0.16 * sunlight * diffuse));// 光照计算
    light += vec3(0.025 * sunlight * diffuse * specular);// 高光反射
    //color = vec4(pow(max(light, vec3(0)), vec3(1.0 / 2.2)), 1.0);// 伽马校正
    //color = vec4(albedo.rgb, 1.0);
    color = vec4(n * 0.5 + 0.5, 1.0);
}
