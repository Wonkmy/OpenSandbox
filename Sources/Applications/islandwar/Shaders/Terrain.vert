#version 460 core
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec2 uv;
struct Block { vec4 center; vec4 tint; };
layout(std430,binding=0) readonly buffer Instances { Block blocks[]; };
uniform mat4 vp;
flat out vec3 faceNormal, blockColor;
uniform vec3 selectedCell;
flat out int selected;
out vec2 faceUV;
out float localY;
out vec3 world;

void main()
{
    // 每条间接命令通过 BaseInstance 指定当前区块的起始位置。
    // Block b = blocks[gl_InstanceID];
    Block b = blocks[gl_BaseInstance + gl_InstanceID];
    selected = b.center.xyz == selectedCell ? 1 : 0;
    faceNormal = normal;
    faceUV = uv;
    localY = position.y + 0.5;
    float variation = fract(sin(dot(b.center.xyz,vec3(12.9898,4.141,78.233))) * 43758.54);
    blockColor = b.tint.rgb * (0.91 + 0.16 * variation);
    world = position + b.center.xyz;
    gl_Position = vp * vec4(world, 1.0);
}
