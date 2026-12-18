#version 460 core
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;

uniform mat4 vp, model;
out vec3 worldNormal;

void main()
{
    worldNormal = transpose(inverse(mat3(model))) * normal;
    gl_Position = vp * model * vec4(position, 1.0);
}
