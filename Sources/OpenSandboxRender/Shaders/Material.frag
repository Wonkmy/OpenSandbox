#version 460 core
#include "Environment.glsl"
layout(binding=0) uniform sampler2D diffuseMap;
layout(binding=1) uniform sampler2D specularMap;
layout(binding=2) uniform sampler2D opacityMap;
layout(binding=3) uniform sampler2D normalMap;
layout(binding=4) uniform sampler2D emissionMap;
uniform int hasDiffuse, hasSpecular, hasOpacity, hasNormal, hasEmission, bump;
uniform vec3 eye, kd, ka, ks, ke;
uniform float shininess, opacity, bumpScale;
in vec3 world, normal;
in vec2 texCoord;
out vec4 color;

vec3 materialNormal(vec3 n)
{
    // 利用位置和 UV 的屏幕导数构建切线，退化 UV 保留模型法线。
    vec3 dx = dFdx(world), dy = dFdy(world);
    vec2 u = dFdx(texCoord), v = dFdy(texCoord);
    float det = u.x*v.y-u.y*v.x;
    vec3 value = texture(normalMap,texCoord).rgb;
    vec3 local = value*2.0-1.0;
    if (bump == 1 && abs(value.r-value.g)+abs(value.g-value.b) < 0.02)
    {
        // map_Bump 常用灰度高度图，也可能直接给出 RGB 法线图。
        vec2 stepUV = 1.0/vec2(textureSize(normalMap,0));
        vec2 nextHeight = vec2(texture(normalMap,texCoord+vec2(stepUV.x,0)).r,
                               texture(normalMap,texCoord+vec2(0,stepUV.y)).r);
        local = vec3(value.r-nextHeight,1);
    }
    local.xy *= bumpScale;
    vec3 tangent = (dx*v.y-dy*u.y)*sign(det);
    tangent -= n*dot(n,tangent);
    if (abs(det) < 1e-12 || dot(tangent,tangent) < 1e-24)
    {
        return n;
    }
    tangent = normalize(tangent);
    vec3 bitangent = cross(n,tangent)*sign(det);
    return normalize(mat3(tangent,bitangent,n)*local);
}

void main()
{
    vec4 albedo = hasDiffuse != 0 ? texture(diffuseMap,texCoord) : vec4(1);
    float alpha = opacity * albedo.a;
    if (hasOpacity != 0)
    {
        alpha *= texture(opacityMap,texCoord).r;
    }
    vec3 n = normalize(normal);
    if (hasNormal != 0)
    {
        n = materialNormal(n);
    }
    vec3 specular = hasSpecular != 0 ? ks*texture(specularMap,texCoord).rgb : ks;
    vec3 emission = hasEmission != 0 ? texture(emissionMap,texCoord).rgb * (length(ke)>0.0 ? ke : vec3(1)) : ke;
    // 镂空区不写深度，避免在透明位置形成接触白沫。
    if (alpha < 0.5)
    {
        discard;
    }
    vec3 viewDir = normalize(eye-world);
    float ndl = max(dot(n,sun),0.0);
    float highlight = pow(max(dot(n,normalize(viewDir+sun)),0.0),max(1.0,shininess));
    vec3 base = kd*albedo.rgb;
    vec3 light = base*ka*ambientLight()*0.55 + (base+specular*highlight)*ndl*sunlight*0.16 + emission;
    color = vec4(pow(max(light,vec3(0)),vec3(1.0/2.2)),1);
}
