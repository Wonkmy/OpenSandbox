#version 330
uniform mat4 inverseSky;
out vec3 ray;
void main(){
    vec2 p=vec2((gl_VertexID<<1)&2,gl_VertexID&2)*2.-1.;
    // gl_Position=vec4(p,.99999,1.); // 天空最后绘制，深度固定在远裁面，避免盖住远峰。
    gl_Position=vec4(p,1.,1.);
    ray=(inverseSky*vec4(p,1.,1.)).xyz;
}
