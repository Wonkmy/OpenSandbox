#version 460 core
#include "Environment.glsl"
uniform int sparkPass;
uniform vec3 base, crest, eye;
uniform float time, detail, heat, fissure, shear;
in vec3 world;
in vec2 flow, sparkUV;
in float molten, energy;
out vec4 color;

// 相邻岩片间距，扭曲后的坐标让裂口沿流动方向伸展。
float seam(vec2 p)
{
    vec2 cell = floor(p);
    vec2 f = fract(p);
    float first = 8.0, second = 8.0;
    for (int y=-1; y<=1; ++y)
    {
        for (int x=-1; x<=1; ++x)
        {
            vec2 o = vec2(x,y);
            vec2 center = vec2(hash(cell+o),hash(cell+o+27.3));
            vec2 delta = o+0.12+center*0.76-f;
            float d = dot(delta,delta);
            second = min(second,max(first,d));
            first = min(first,d);
        }
    }
    return sqrt(second)-sqrt(first);
}

void main()
{
    if (sparkPass == 1)
    {
        float r2 = dot(sparkUV,sparkUV);
        float glow = exp(-6.0*r2);
        color = vec4(crest+vec3(0.8,0.58,0.2)*exp(-50.0*r2),energy*heat*glow);
        return;
    }

    vec2 q = flow*vec2(0.84,1.32);
    vec2 warp = vec2(field(q*2.1).x,field(q*2.3+12.5).x)-0.5;
    q += warp*(0.09+0.24*shear);
    float grit = field(q*29.0).x;
    float flakes = field(q*9.2).x*0.65 + grit*0.35;
    float gap = seam(q + 0.045*detail*(flakes-0.5));
    float width = fissure*(0.32+field(q*1.3).x);
    float crack = 1.0-smoothstep(0.0,width,gap);
    float rim = exp(-gap/max(width,0.001)*1.8);
    float pool = smoothstep(-0.035,0.21,molten+(flakes-0.5)*0.12*detail);
    float vein = smoothstep(-0.46,-0.04,molten)*crack;
    float folds = field(flow*vec2(3.7,10.0)+vec2(0.8*time,0)).x;
    float temp = max(pool*(0.64+0.31*folds),vein*(0.65+0.27*flakes));
    temp += 0.14*rim + 0.08*smoothstep(-0.2,0.0,molten);

    // 凝固层有厚度和颗粒，热熔体从暗红、橙红过渡到黄白。
    vec3 n = normalize(cross(dFdx(world),dFdy(world)));
    vec2 grain = field(q*17.0).yz;
    n = normalize(n + vec3(grain.x,0,grain.y)*detail*0.48);
    vec3 v = normalize(eye-world);
    float shade = max(dot(n,normalize(vec3(-0.55,0.82,-0.28))),0.0);
    float edge = pow(1.0-abs(clamp(dot(n,v),-1.0,1.0)),3.0);
    vec3 rock = base*(0.36+shade*0.88+detail*(flakes-0.5)) + 0.055*edge;
    vec3 hot = mix(crest*vec3(0.78,0.09,0.08),crest,smoothstep(0.16,0.78,temp));
    hot = mix(hot,vec3(1,0.93,0.59),smoothstep(0.76,1.22,temp*heat));
    float halo = 0.24*rim + 0.17*smoothstep(-0.18,0.10,molten);
    color = vec4(rock*(1.0-min(temp,1.0)) + heat*(hot*smoothstep(0.0,0.59,temp)
               + crest*vec3(1,0.34,0.11)*halo),1);
}
