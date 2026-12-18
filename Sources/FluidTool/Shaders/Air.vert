#version 460 core
#include "Environment.glsl"
uniform mat4 vp;
uniform vec3 eye;
uniform float time, amplitude, wavelength, angle, detail, swirl, spread, trail, widthScale;
out vec2 ribbon;
out float fade;
flat out float seed;
flat out int kind;
const vec2 corners[6] = vec2[6](vec2(0,0),vec2(0,1),vec2(1,0),
    vec2(1,0),vec2(0,1),vec2(1,1));

// 同一束的雾、细丝和示踪粒子沿相邻路径行进，在两处涡旋中卷入和展开。
vec3 pathAt(float x, vec2 origin, float phase)
{
    float k = 6.283185/max(0.4,wavelength);
    float a = x*k - time*0.24;
    float vortex = swirl*(smoothstep(-5.8,0.4,x) - 1.35*smoothstep(0.1,5.8,x));
    vortex *= 1.0/(1.0+0.32*dot(origin,origin));
    vortex += 0.17*swirl*sin(a*0.67+phase);
    vec2 section = mat2(cos(vortex),sin(vortex),-sin(vortex),cos(vortex))*origin;
    section *= spread*(0.82+0.21*cos(0.81*a)+0.22*smoothstep(0.0,6.0,x));
    section.y += amplitude*(0.94*sin(0.72*a+0.44*origin.x) + 0.45*cos(1.18*a-0.35*phase));
    section.x += amplitude*(0.82*cos(0.69*a+0.45*origin.y) + 0.32*sin(a+phase));
    section += detail*vec2(0.14*sin(2.1*a+phase),0.20*cos(1.8*a+phase))
             + detail*0.055*vec2(cos(4.15*a-phase),sin(3.76*a+phase));
    vec2 dir = vec2(cos(angle),sin(angle));
    vec2 xz = dir*x + vec2(-dir.y,dir.x)*section.x;
    return vec3(xz.x,section.y,xz.y);
}

void main()
{
    float id = float(gl_InstanceID);
    float groupId = floor(id/6.0);
    seed = hash(vec2(id,22.7));
    kind = gl_InstanceID%6;
    float phase = 6.283185*hash(vec2(groupId,91.2));
    float radius = sqrt(hash(vec2(groupId,4.0)));
    vec2 origin = radius*vec2(2.65*cos(phase),1.45*sin(phase));
    origin += vec2(seed-0.5,hash(vec2(id,8.0))-0.5)*0.32;
    vec2 corner = corners[gl_VertexID%6];
    float u = (float(gl_VertexID/6)+corner.x)/96.0;
    float speed = 1.28 - 0.47*radius + 0.28*seed;
    float len = trail*(kind == 0 ? 6.7 : (kind == 1 ? 0.14+seed*0.48 : 1.6+seed*3.1));
    // 尾部也离开视野后才回绕，避免整条流线突然跳变。
    float span = 14.0+len;
    float x = fract(hash(vec2(id,3.9))+time*speed/span)*span-7.0-(1.0-u)*len;
    vec3 center = pathAt(x,origin,phase);
    vec3 tangent = pathAt(x+0.018,origin,phase)-pathAt(x-0.018,origin,phase);
    vec3 side = cross(tangent,eye-center);
    if (dot(side,side)<1e-10)
    {
        side = vec3(0,1,0);
    }
    float halfWidth = kind == 0 ? 0.52+seed*0.62 : (kind == 1 ? 0.025 : 0.045+seed*0.065);
    halfWidth *= widthScale*(0.35+0.65*sin(3.141593*u));
    ribbon = vec2(u,corner.y*2.0-1.0);
    fade = 1.0-smoothstep(4.35,6.95,abs(x));
    gl_Position = vp*vec4(center+normalize(side)*halfWidth*ribbon.y,1);
}
