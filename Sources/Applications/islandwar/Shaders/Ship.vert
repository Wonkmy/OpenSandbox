#version 460 core
layout(location=0) in vec3 position;
layout(location=1) in vec3 vertexNormal;
layout(location=2) in vec2 uv;
uniform mat4 vp, model;
out vec3 world, normal;
out vec2 texCoord;

void main()
{
    world = (model * vec4(position,1)).xyz;
    normal = normalize(transpose(inverse(mat3(model))) * vertexNormal);
    texCoord = uv;
    gl_Position = vp * vec4(world,1);
}
