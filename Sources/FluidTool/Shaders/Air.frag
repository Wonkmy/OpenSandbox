#version 460 core
#include "Environment.glsl"
uniform vec3 base, crest;
uniform float time, mist, detail;
in vec2 ribbon;
in float fade;
flat in float seed;
flat in int kind;
out vec4 color;

void main()
{
    float u = ribbon.x, y = ribbon.y;
    float taper = smoothstep(0.0,0.58,u)*(1.0-smoothstep(0.75,1.0,u));
    float opacity;
    vec3 tint;
    if (kind == 0)
    {
        // 雾层内部有平行细缕和断续的空隙，轮廓随流动轻微散开。
        vec2 q = vec2(4.2*u-0.34*time,3.0*y)+seed*39.0;
        float wisps = field(q).x*0.6 + field(q*vec2(1.7,4.4)).x*0.4;
        float thickness = mix(0.5,smoothstep(0.18,0.81,wisps),detail);
        opacity = 0.17*mist*thickness*exp(-3.6*y*y)*sin(3.141593*u);
        tint = mix(base,crest,0.18*wisps);
    }
    else if (kind == 1)
    {
        opacity = 0.65*exp(-5.0*y*y)*taper;
        tint = crest;
    }
    else
    {
        // 亚像素细线按像素覆盖率降低峰值，减少远处闪烁。
        float width = max(0.14,0.52*fwidth(y));
        float core = exp(-y*y/(width*width))*0.14/width;
        opacity = (0.42*core+0.085*exp(-4.5*y*y))*taper*(0.45+seed);
        tint = mix(base,crest,0.24+0.65*u);
    }
    color = vec4(tint,clamp(opacity*fade,0.0,1.0));
}
