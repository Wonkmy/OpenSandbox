#version 460 core
#include "Environment.glsl"
in vec3 direction;
out vec4 color;

void main()
{
    color = vec4(sqrt(skyLight(normalize(direction))),1);
}
