#version 330 core
uniform mat4 vp;
uniform int grid;
uniform vec2 origin;
uniform float waterStep;
uniform vec2 clipPlanes;
// 原 rockPass、stone 和 rockSize 现由独立网格绘制替代。
uniform float time, amplitude, wavelength, angle, detail, steepness;
out vec3 world, normal;
out float compression;
const ivec2 corners[6] = ivec2[6](ivec2(0,0),ivec2(0,1),ivec2(1,0),
    ivec2(1,0),ivec2(0,1),ivec2(1,1));

vec3 tx = vec3(1,0,0), tz = vec3(0,0,1);
float spacing = 0.0;

void swell(vec2 p, float offset, float ratio, float weight, float phase)
{
    vec2 d = vec2(cos(angle + offset), sin(angle + offset));
    float k = 6.283185 / max(wavelength * ratio, 0.32);
    // 每个波长不足四格时逐渐衰减，两格以下不再采样，避免远海波纹反向跳动。
    if (waterStep > 0.0)
    {
        float samplesPerWave = max(wavelength * ratio, 0.32) / spacing;
        weight *= smoothstep(2.0,4.0,samplesPerWave);
    }
    float a = amplitude * weight;
    // 限制各波水平位移，防止高陡度下网格自交。
    float q = steepness * min(a, 0.92 * weight / k);
    float f = k * dot(d,p) - sqrt(9.81*k) * time + phase;
    vec2 shift = q * cos(f) * d;
    world += vec3(shift.x, a * sin(f), shift.y);
    vec3 slope = k * vec3(-q*d.x*sin(f), a*cos(f), -q*d.y*sin(f));
    tx += d.x * slope;
    tz += d.y * slope;
}

void main()
{
    // 原天空通道已迁至 OpenSandboxRender 的 Sky.vert。
    int cell = gl_VertexID / 6;
    int cols = grid;
    ivec2 index = ivec2(cell % cols, cell / cols) + corners[gl_VertexID % 6];
    compression = 0.0;
    /* 石头已由 BuildRock 生成，网格变换移至 Mesh.vert。
    if (rockPass == 1)
    {
        vec4 r = stone[gl_InstanceID];
        vec2 uv = vec2(index) / vec2(48,24);
        float u = uv.x * 6.283185, v = (uv.y - 0.5) * 3.141593;
        vec3 n = vec3(cos(u)*cos(v), sin(v), sin(u)*cos(v));
        float bump = 1.0 + 0.065*sin(4.0*u+r.x)*cos(v)*cos(5.0*v) + 0.04*sin(7.0*n.z+4.0*n.y);
        vec3 radii = vec3(1.12,0.86,0.9) * r.w * rockSize;
        world = r.xyz + n * radii * bump;
        normal = normalize(n / radii);
    }
    else
    */
    {
        vec2 p = (vec2(index) / float(grid) - 0.5) * 12.0;
        if (waterStep > 0.0)
        {
            // 与 main 的 FluidTool 一样固定世界采样点，只在最外 32 格扩展到远海。
            vec2 cells = vec2(index) - 0.5*float(grid);
            p = (origin + cells)*waterStep;
            vec2 edge = max(abs(cells)-(0.5*float(grid)-32.0),0.0)/32.0;
            p += sign(cells)*clipPlanes.y*edge*edge*edge;
            float t = max(edge.x,edge.y);
            spacing = waterStep + 3.0*clipPlanes.y*t*t/32.0;
        }
        else if (grid > 224)
        {
            // 中间保留原有 224 格精度，外围网格逐渐加宽直到远裁面。
            vec2 cells = vec2(index) - 0.5*float(grid);
            vec2 outerCells = max(abs(cells)-112.0,0.0);
            p = cells*(12.0/224.0) + sign(cells)*0.00048*outerCells*outerCells*outerCells;
        }
        if (waterStep <= 0.0) { p += origin; }
        world = vec3(p.x,0,p.y);
        swell(p,0.0,1.0,0.42,0.0);
        swell(p,0.52,0.71,0.24,1.7);
        swell(p,-0.68,0.46,0.15,4.1);
        swell(p,1.24,0.29,0.10*detail,2.2);
        swell(p,-0.29,0.17,0.065*detail,5.0);
        swell(p,0.77,0.11,0.04*detail,0.8);
        normal = normalize(cross(tz,tx));
        // 水平面积收缩处更容易形成浪尖白沫。
        compression = 1.0 - (tx.x*tz.z - tx.z*tz.x);
    }
    gl_Position = vp * vec4(world,1);
}
