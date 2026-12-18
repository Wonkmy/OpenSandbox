#version 460 core
uniform int mode;
uniform vec3 eye, base, crest;
uniform float time, detail;
in vec3 world;
in vec3 normal;
in vec2 flow;
in float wave;
out vec4 color;

vec2 hash(vec2 p)
{
    vec3 q = fract(p.xyx * vec3(0.1031, 0.1030, 0.0973));
    q += dot(q, q.yzx + 33.33);
    return fract((q.xx + q.yz) * q.zy);
}

// 最近和次近晶核距离接近的位置形成熔岩裂缝。
float cracks(vec2 p)
{
    vec2 nearest = vec2(10.0);
    for (int y = -1; y <= 1; ++y)
    {
        for (int x = -1; x <= 1; ++x)
        {
            vec2 offset = vec2(x,y);
            vec2 d = offset + 0.15 + 0.7 * hash(floor(p) + offset) - fract(p);
            float r = dot(d,d);
            nearest.y = min(nearest.y, max(nearest.x, r));
            nearest.x = min(nearest.x, r);
        }
    }
    return sqrt(nearest.y) - sqrt(nearest.x);
}

void main()
{
    vec3 n = normalize(normal);
    vec3 v = normalize(eye - world);
    vec3 light = normalize(vec3(-0.45, 0.8, -0.55));
    float diffuse = max(dot(light, n), 0.0);
    vec2 p = flow - vec2(time * 0.6, 0.0);
    if (mode == 0)
    {
        float fresnel = pow(1.0 - clamp(dot(n,v), 0.0, 1.0), 4.0);
        float glint = max(dot(n, normalize(light + v)), 0.0);
        float depth = clamp(0.18 + 0.25 * wave + 0.14 * diffuse, 0.0, 1.0);
        vec3 water = mix(base, crest, depth) * (0.55 + 0.55 * diffuse);
        vec3 sky = mix(vec3(0.33,0.56,0.85), vec3(0.88,0.97,1.0), fresnel);
        water = mix(water, sky, 0.12 + 0.73 * fresnel);
        water += 0.22 * pow(glint, 24.0) + 0.85 * pow(glint, 240.0);
        color = vec4(water, 1.0);
    }
    else if (mode == 1)
    {
        p += 0.16 * sin(2.7 * p.yx + wave) + detail * 0.05 * sin(p.yx * 9.0);
        float gap = cracks(p * (0.9 + detail));
        float heat = exp(-gap * 8.0) * (0.83 + 0.17 * wave);
        vec3 lava = base * (0.55 + diffuse) + crest * heat * 2.1;
        lava += vec3(1.0, 0.72, 0.26) * pow(heat, 4.0);
        color = vec4(lava, 1.0);
    }
    else
    {
        float across = p.y + 0.28 * sin(p.x * 1.45 + p.y) + 0.15 * wave;
        float band = 0.5 + 0.5 * cos(across * 5.5);
        float streak = pow(0.5 + 0.5 * cos(across * 33.0), 6.0);
        float pulse = 0.5 + 0.5 * sin(2.3 * p.x + 3.2 * p.y);
        float alpha = pow(band, 3.0) * (0.28 + 0.65 * pulse) + detail * streak * band;
        alpha *= 1.0 - smoothstep(4.7, 6.0, max(abs(world.x), abs(world.z)));
        if (alpha < 0.01)
        {
            discard;
        }
        color = vec4(mix(base, crest, pulse * band), min(alpha, 1.0));
    }
}
