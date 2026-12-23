#version 460 core
#include "Environment.glsl" //! #include "../../../OpenSandboxRender/Shaders/Environment.glsl"
flat in vec3 faceNormal, blockColor;
flat in int selected;
in vec2 faceUV;
in float localY;
in vec3 world;
uniform vec3 eye;
uniform vec2 fogRange;
out vec4 color;

void main()
{
    // 侧壁底部压暗，远处淡化方块边线，减少闪烁。
    vec2 edge = min(faceUV,1.0-faceUV);
    float width = max(fwidth(faceUV.x),fwidth(faceUV.y));
    float border = (1.0-smoothstep(0.0,0.022+width,min(edge.x,edge.y)))
                   * (1.0-smoothstep(0.04,0.18,width));
    float shade = mix(0.58,1.0,localY) * (1.0-0.18*border);
    float direct = max(dot(faceNormal,sun),0.0);
    vec3 light = ambientLight()*0.62 + vec3(0.155*sunlight*direct);
    color = vec4(pow(max(blockColor*light*shade,vec3(0)),vec3(1.0/2.2)),1);
    if (selected != 0)
    {
        float outline = 1.0-smoothstep(0.012,0.012+max(width,0.001),min(edge.x,edge.y));
        color.rgb = mix(color.rgb,vec3(1.0,0.88,0.48),outline);
    }
    // 使用视空间深度，使远处区块在裁剪前融入天空。
    float fog = smoothstep(fogRange.x,fogRange.y,1.0/gl_FragCoord.w);
    if (fog > 0.0)
    {
        color.rgb = mix(color.rgb,sqrt(skyLight(normalize(world-eye))),fog);
    }
}
