uniform vec3 sun, sky;
uniform float ambient, sunlight, clouds;
uniform vec2 cloudOffset;
uniform int useSkyCube;
layout(binding=7) uniform samplerCube skyCube;

vec3 ambientLight()
{
    return ambient * mix(vec3(1),sky,0.28);
}

float hash(vec2 p)
{
    vec3 a = fract(p.xyx * vec3(0.1031,0.1030,0.0973));
    a += dot(a,a.yzx + 33.33);
    return fract((a.x+a.y)*a.z);
}

// 返回平滑噪声值和二维偏导，用于打散规则波纹和太阳高光。
vec3 field(vec2 p)
{
    vec2 i = floor(p), f = fract(p);
    vec2 t = f*f*(3.0-2.0*f);
    float a = hash(i), b = hash(i+vec2(1,0)), c = hash(i+vec2(0,1)), d = hash(i+1.0);
    float k = a-b-c+d;
    return vec3(a+(b-a)*t.x+(c-a)*t.y+k*t.x*t.y,
        6.0*f*(1.0-f)*(vec2(b-a,c-a)+k*t.yx));
}

// 背景和水面反射共用天色、云层及日晕。
vec3 skyLight(vec3 direction)
{
    if (useSkyCube != 0)
    {
        return texture(skyCube,direction).rgb;
    }
    float h = clamp(direction.y,0.0,1.0);
    vec2 cloudUV = direction.xz/(0.28+h)*2.1 + cloudOffset;
    float cover = smoothstep(0.43,0.78,0.72*field(cloudUV).x + 0.28*field(cloudUV*3.6).x);
    vec3 env = mix(vec3(0.88,0.95,1.0),sky*sky,sqrt(h));
    env = mix(env,vec3(1.0),cover*clouds);
    float alignment = max(dot(direction,sun),0.0);
    return env + sunlight*vec3(1.0,0.84,0.59)*(0.055*pow(alignment,90.0)
        + smoothstep(0.99988,0.99994,alignment));
}
