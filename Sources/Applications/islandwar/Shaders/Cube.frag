#version 460 core
#include "Environment.glsl" //! #include "../../../OpenSandboxRender/Shaders/Environment.glsl"

in vec3 worldNormal;
uniform vec3 baseColor;
out vec4 color;

void main()
{
    vec3 n = normalize(worldNormal);
    float diffuse = max(dot(n, sun), 0.0);
    vec3 light = ambientLight() * 0.55 + vec3(diffuse * sunlight * 0.16);
    color = vec4(pow(baseColor * light, vec3(1.0 / 2.2)), 1.0);
}
