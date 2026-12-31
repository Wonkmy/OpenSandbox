#version 330
in vec3 vertexPosition;
in vec3 vertexNormal;
in vec4 vertexColor;
in vec2 vertexTexCoord;
uniform mat4 mvp;
uniform mat4 matModel;
out vec3 pos;
out vec3 normal;
out vec3 pigment;
out vec2 uv;
flat out int surfaceKind;

void main()
{
    pos=(matModel*vec4(vertexPosition,1.)).xyz;
    normal=normalize(mat3(matModel)*vertexNormal);
    pigment=pow(max(vertexColor.rgb,vec3(.002)),vec3(1./2.2));
    // 模型各材质使用独立的 U 区段，整栋屋共用一个绘制批次。
    surfaceKind=int(floor(vertexTexCoord.x/32.));
    uv=vertexTexCoord;
    gl_Position=mvp*vec4(vertexPosition,1.);
}
