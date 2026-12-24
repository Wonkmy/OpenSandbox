#version 330 core
#include "Environment.glsl"
uniform sampler2D texture0;
in vec3 normal;
in vec2 uv;
out vec4 color;
void main()
{
    vec4 texel = texture(texture0,uv);
    if (texel.a < 0.5) { discard; }
    // raylib 的普通纹理在此处转换到线性空间，沿用原工程的环境光与漫反射。
    vec3 base = pow(texel.rgb,vec3(2.2));
    float ndl = max(dot(normalize(normal),sun),0.0);
    vec3 light = base*(ambientLight()*0.55 + ndl*sunlight*0.16);
    color = vec4(pow(max(light,vec3(0)),vec3(1.0/2.2)),1);
}
