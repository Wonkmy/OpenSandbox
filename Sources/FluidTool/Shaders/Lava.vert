#version 460 core
#include "Environment.glsl"
uniform mat4 vp;
uniform int grid, sparkPass;
uniform vec3 cameraRight, cameraUp;
uniform float time, amplitude, wavelength, angle, shear, detail, cooling;
out vec3 world;
out vec2 flow, sparkUV;
out float molten, energy;
const vec2 corners[6] = vec2[6](vec2(0,0),vec2(0,1),vec2(1,0),
    vec2(1,0),vec2(0,1),vec2(1,1));

void main()
{
    vec2 corner = corners[gl_VertexID % 6];
    vec2 dir = vec2(cos(angle),sin(angle));
    vec2 side = vec2(-dir.y,dir.x);
    vec2 p;
    float age = 0.0;
    float seed = float(gl_InstanceID);
    float t = time;
    if (sparkPass == 1)
    {
        // 火星从出生时刻的熔体表面出发，受上升热流和侧向风影响。
        float cycle = time * (0.35+0.55*hash(vec2(seed,3))) + hash(vec2(seed,12));
        age = fract(cycle);
        t -= age/(0.35+0.55*hash(vec2(seed,3)));
        vec2 id = vec2(seed,floor(cycle));
        p = (vec2(hash(id+7.1),hash(id+31.3))-0.5)*10.8;
    }
    else
    {
        int cell = gl_VertexID / 6;
        p = ((vec2(cell%grid,cell/grid)+corner)/float(grid)-0.5)*12.0;
    }

    // 大尺度流动推挤冷壳，局部温度决定岩面厚度。
    vec2 q = vec2(dot(p,dir)-t,dot(p,side))*3.4/max(wavelength,0.1);
    vec2 bend = vec2(field(q*0.37+vec2(0.16*t,3)).x,field(q*0.42-vec2(7,0.09*t)).x);
    flow = q + shear*(bend-0.5)*1.75;
    vec2 s = flow*vec2(0.59,0.88);
    float roll = field(s+vec2(0.24*t,0)).x;
    float heatField = 0.62*field(s+15.6).x + 0.26*field(2.23*s-0.09*t).x
                    + 0.12*field(5.67*s).x;
    molten = heatField - cooling;
    float crust = smoothstep(-0.09,0.11,-molten);
    float height = 1.1*(roll-0.5) + 0.42*(crust-0.5)
                 + detail*(0.18*field(4.8*s).x + 0.09*field(11.3*s).x);
    world = vec3(p.x,amplitude*height,p.y);
    sparkUV = corner*2.0-1.0;
    energy = 0.0;
    if (sparkPass == 1)
    {
        float r = hash(vec2(seed,28.3));
        float size = (0.045+0.09*r)*(1.0-0.6*age);
        world.y += age*(1.6+2.7*r-1.4*age);
        world.xz += dir*age*(0.3+r) + side*age*0.4*sin(seed+age*6.0);
        world += size*(cameraRight*sparkUV.x + cameraUp*sparkUV.y*1.45);
        energy = smoothstep(-0.1,0.08,molten)*smoothstep(0.0,0.08,age)*(1.0-age);
    }
    gl_Position = vp*vec4(world,1);
}
