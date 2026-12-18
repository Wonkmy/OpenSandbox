#version 460 core
uniform mat4 vp;
uniform int grid;
uniform float time, amplitude, wavelength, angle, detail;
out vec3 world;
out vec3 normal;
out vec2 flow;
out float wave;

const ivec2 corners[6] = ivec2[6](
    ivec2(0,0), ivec2(0,1), ivec2(1,0),
    ivec2(1,0), ivec2(0,1), ivec2(1,1));

void main()
{
    int cell = gl_VertexID / 6;
    ivec2 index = ivec2(cell % grid, cell / grid) + corners[gl_VertexID % 6];
    vec2 p = (vec2(index) / float(grid) - 0.5) * 12.0;
    vec2 dir = vec2(cos(angle), sin(angle));
    mat2 axes = mat2(dir, vec2(-dir.y, dir.x));
    flow = p * axes;
    float k = 6.2831853 / wavelength;

    // 叠加不同方向的波，同步计算高度对两个方向的偏导，得到连续法线。
    vec4 dx = vec4(1.0, 0.83, 1.75, 3.1);
    vec4 dz = vec4(0.0, 1.24, -1.5, 2.1);
    vec4 phase = k * (flow.x * dx + flow.y * dz) - time * vec4(1.6, 2.0, 2.5, 3.3);
    vec4 weight = vec4(0.65, 0.29, detail * 0.24, detail * 0.12);
    wave = dot(sin(phase), weight);
    vec4 slope = cos(phase) * weight * k * amplitude;
    vec2 gradient = axes * vec2(dot(slope, dx), dot(slope, dz));
    normal = normalize(vec3(-gradient.x, 1.0, -gradient.y));
    world = vec3(p.x, amplitude * wave, p.y);
    gl_Position = vp * vec4(world, 1.0);
}
