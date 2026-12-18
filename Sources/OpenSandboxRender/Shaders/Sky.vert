#version 460 core
uniform mat4 inverseSky;
out vec3 direction;

void main()
{
    // 用全屏三角形重建视线方向，天空只跟随相机旋转。
    vec2 xy = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2) * 2.0 - 1.0;
    gl_Position = vec4(xy,0.999999,1.0);
    direction = (inverseSky * vec4(xy,1,1)).xyz;
}
