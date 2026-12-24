#version 330 core
#include "Environment.glsl"
uniform vec3 eye, base, crest;
uniform vec4 wake;
uniform float speed;
uniform float viewScale;
uniform float waterStep;
uniform sampler2D sceneDepth;
uniform vec2 clipPlanes;
uniform int viewportLeft;
uniform float pixelFocal;
uniform int environment;
uniform float time, angle, ripples, scale, depth, absorption, ior;
uniform float caustics, reflection, roughness;
uniform float foam, threshold, foamScale, shore;
in vec3 world, normal;
in float compression;
out vec4 color;

vec2 ripple(vec2 p)
{
    // 群岛远景中，细波接近单像素时提前淡出。
    float footprint = length(fwidth(p));
    float fade = 1.0 - (waterStep > 0.0 ? smoothstep(0.25,0.85,footprint)
                                       : smoothstep(0.35,1.15,footprint));
    return fade * field(p).yz;
}

// 默认 OpenGL 透视投影深度 [0,1] 转为正的视空间距离。
float linearDepth(float z)
{
    float nearZ = clipPlanes.x, farZ = clipPlanes.y;
    return nearZ * farZ / (farZ - z * (farZ - nearZ));
}

void main()
{
    // 天空改由 Environment::DrawSky 绘制，水和石头仍共享同一份光照。
    vec3 fill = ambientLight();
    vec3 v = normalize(eye-world);
    // 原岩石材质分支已整体迁移至 Mesh.frag。
    vec2 wind = vec2(cos(angle),sin(angle));
    vec2 drift = time * wind;
    vec2 p = world.xz;
    vec2 fine = ripple((p-0.34*drift)*4.3*scale)
        + 0.73*ripple((p+0.17*drift)*10.7*scale)
        + 0.46*ripple((p-0.13*drift)*24.1*scale);
    vec3 n = normalize(normal + ripples*vec3(fine.x,0,fine.y));
    // 在深度丢弃前计算相邻像素的法线变化，避免高光在单个像素间跳动。
    float variance = 0.0;
    if (waterStep > 0.0)
    {
        vec3 dx = dFdx(n), dy = dFdy(n);
        variance = min(0.04,0.125*(dot(dx,dx)+dot(dy,dy)));
    }
    float facing = clamp(dot(n,v),0.0,1.0);
    vec3 reflected = reflect(-v,n);
    float f0 = (ior-1.0)/(ior+1.0);
    float fresnel = f0*f0 + (1.0-f0*f0)*pow(1.0-facing,5.0);

    // 保留虚拟沙底，遇到更近的水下网格时缩短吸收光程。
    vec3 ray = refract(-v,n,1.0/ior);
    float travel = max(0.02,depth+world.y) / max(0.15,-ray.y);
    /* 旧版仅支持预设石头的椭球求交，现统一使用不透明场景深度。
    float gap = 100.0;
    bool hit = false;
    if (rocks == 1)
    {
        for (int i=0; i<5; ++i)
        {
            vec3 radius = stone[i].w * rockSize * vec3(1.12,0.86,0.9);
            vec3 o = (world-stone[i].xyz)/radius;
            gap = min(gap,(length(o)-1.0)*radius.z);
            vec3 d = ray/radius;
            float b = dot(o,d), a = dot(d,d);
            float disc = b*b - a*(dot(o,o)-1.0);
            if (disc > 0.0)
            {
                float t = (-b - sqrt(disc))/a;
                if (t > 0.0 && t < travel)
                {
                    travel = t;
                    hit = true;
                }
            }
        }
    }
    */
    // 逐像素读取，避免插值把远处背景混进物体轮廓。
    ivec2 pixel = ivec2(gl_FragCoord.xy) - ivec2(viewportLeft,0);
    float rawDepth = texelFetch(sceneDepth,pixel,0).r;
    // 不透明场景已在第一遍渲染，水面不能覆盖船体和露出水面的沙滩。
    if (gl_FragCoord.z > rawDepth) { discard; }
    float waterZ = linearDepth(gl_FragCoord.z);
    float gap = rawDepth < 1.0 ? max(0.0,linearDepth(rawDepth)-waterZ) : clipPlanes.y;
    bool hit = gap < travel;
    travel = min(travel,gap);
    vec2 floorUV = p + ray.xz*travel;
    float sand = field(floorUV*3.2).x*0.65 + field(floorUV*39.0).x*0.35;
    float focus = field(floorUV*3.8 + 0.42*drift).x + field(floorUV*5.2 - 0.36*drift).x;
    float lines = exp(-15.0*abs(focus-1.0));
    vec3 bottom = hit ? vec3(0.16,0.19,0.18)*(0.5+sand)
        : mix(vec3(0.43,0.35,0.22),vec3(0.88,0.84,0.66),sand) + caustics*lines;
    vec3 trans = exp(-travel * absorption * vec3(2.35,0.91,0.68));
    vec3 scatter = mix(base*base,crest*crest,exp(-0.88*travel*absorption));
    vec3 water = mix(scatter,bottom,trans);
    water *= 0.78*fill + 0.06*sunlight*max(dot(n,sun),0.0);

    // 天空、地平线和太阳均随反射方向变化。
    /* 原来仅水面可见天空，现统一调用 skyLight。
    float h = clamp(reflected.y,0.0,1.0);
    vec2 cloudUV = reflected.xz/(0.28+h)*2.1 + drift*0.016;
    float cover = smoothstep(0.43,0.78,0.72*field(cloudUV).x + 0.28*field(cloudUV*3.6).x);
    vec3 env = mix(vec3(0.88,0.95,1.0),sky*sky,sqrt(h));
    env = mix(env,vec3(1.0),cover*clouds);
    */
    vec3 env = skyLight(reflected);
    float glint = max(dot(reflected,sun),0.0);
    // 原高光只看材质粗糙度。局部法线变化大时拓宽亮斑，并补偿峰值强度。
    // float spec = pow(glint,2.0/(roughness*roughness));
    float width2 = roughness*roughness + variance;
    float spec = pow(glint,2.0/width2)*(roughness*roughness/width2);
    vec3 light = mix(water,env,clamp(fresnel*reflection,0.0,1.0));
    light += sunlight*vec3(1.0,0.95,0.83)*spec*(0.32+fresnel);
    light = sqrt(clamp(light,0.0,1.0));

    // 接触带叠加两种尺度的泡沫，内圈保持连贯，外圈随水流破碎。
    vec2 uv = (p-0.24*drift)*foamScale;
    float patches = field(uv*5.0).x;
    float grain = field(uv*28.0 + patches*2.0 + time*0.45).x;
    float edge = 0.0;
    if (shore > 0.0)
    {
        float width = 0.04+shore*(0.55+patches);
        float contact = gap;
        // 陡直侧壁在俯视时容易错过同像素交点，补采周围相近深度的表面。
        if (gap > width)
        {
            ivec2 limit = textureSize(sceneDepth,0)-1;
            float units = waterZ / pixelFocal;
            int stepPx = clamp(int(0.28*width/units),1,16);
            for (int i=0; i<8; ++i)
            {
                const ivec2 offsets[8] = ivec2[8](ivec2(1,0),ivec2(-1,0),ivec2(0,1),ivec2(0,-1),
                    ivec2(1,1),ivec2(-1,1),ivec2(1,-1),ivec2(-1,-1));
                ivec2 offset = offsets[i]*stepPx;
                float z = texelFetch(sceneDepth,clamp(pixel+offset,ivec2(0),limit),0).r;
                if (z < 1.0)
                {
                    contact = min(contact,length(vec3(vec2(offset)*units,linearDepth(z)-waterZ)));
                }
            }
        }
        edge = 1.0-smoothstep(0.02,width,contact);
    }
    float whitecap = smoothstep(threshold,threshold+0.16,compression);
    float mask = max(edge,whitecap);
    // 船尾两股泡沫向外散开，减速时逐渐消失。
    vec2 rel = p - wake.xy;
    float aft = -dot(rel,wake.zw);
    float side = abs(dot(rel,vec2(-wake.w,wake.z)));
    float trail = 1.0-smoothstep(0.08,0.55,abs(side-0.42-0.29*aft+0.35*(patches-0.5)));
    mask = max(mask,trail*smoothstep(0.6,1.6,aft)*(1.0-smoothstep(2.0,8.0,aft))*smoothstep(0.4,4.5,speed));
    float bubbles = smoothstep(0.68,1.15,mask+0.55*grain+0.22*patches);
    color = vec4(mix(light,vec3(0.92,0.98,1.0),foam*mask*bubbles),1);
    if (environment == 1)
    {
        // 远海渐隐到地平线，避免出现网格截断的硬边。
        // 未设置群岛缩放时沿用海战原有的渐隐距离。
        color.rgb = mix(color.rgb,sqrt(skyLight(-v)),smoothstep(26.0,76.0,length(eye-world)/max(1.0,viewScale)));
    }
}
