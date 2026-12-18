#version 460 core
#include "Environment.glsl"
uniform vec3 eye;
in vec3 world, normal;
out vec4 color;

void main()
{
    vec3 fill = ambientLight();
    vec3 v = normalize(eye-world);
    vec3 face = normalize(cross(dFdx(world),dFdy(world)));
    vec3 n = normalize(mix(normal,face,0.68));
    vec2 uv = world.xz + world.y*vec2(0.43,0.82);
    float grain = 0.6*field(uv*8.0).x + 0.4*field(uv*52.0).x;
    float dry = smoothstep(0.06,0.32,world.y+grain*0.06);
    vec3 rock = mix(vec3(0.12,0.14,0.16),vec3(0.62,0.55,0.44),grain);
    // 原来使用固定环境亮度，改为由天空和日光共同照亮岩石。
    // rock *= (0.48+0.52*dry)*(0.47+0.7*max(dot(n,sun),0.0));
    rock *= (0.48+0.52*dry)*(0.52*fill+0.14*sunlight*max(dot(n,sun),0.0));
    rock += 0.25*(1.0-dry)*pow(max(dot(reflect(-v,n),sun),0.0),32.0);
    color = vec4(rock,1);
}
