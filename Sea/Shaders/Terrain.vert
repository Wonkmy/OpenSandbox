#version 330 core
layout(location=0) in vec3 position;
layout(location=2) in vec3 normal;
layout(location=1) in vec2 uv;
// 每个实例读取一组属性。间接命令的 BaseInstance 直接偏移属性起点。
layout(location=4) in vec4 center;
layout(location=5) in vec4 tint;
uniform mat4 vp;
flat out vec3 faceNormal, blockColor;
uniform vec3 selectedCell;
flat out int selected;
out vec2 faceUV;
out float localY;
out vec3 world;

void main()
{
    selected = center.xyz == selectedCell ? 1 : 0;
    faceNormal = normal;
    faceUV = uv;
    localY = position.y + 0.5;
    float variation = fract(sin(dot(center.xyz,vec3(12.9898,4.141,78.233))) * 43758.54);
    blockColor = tint.rgb * (0.91 + 0.16 * variation);
    world = position + center.xyz;
    gl_Position = vp * vec4(world, 1.0);
}
