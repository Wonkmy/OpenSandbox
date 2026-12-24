#version 330 core
in vec3 vertexPosition;
in vec3 vertexNormal;
in vec2 vertexTexCoord;
uniform mat4 mvp, matModel;
out vec3 normal;
out vec2 uv;
void main()
{
    normal = mat3(matModel)*vertexNormal;
    uv = vertexTexCoord;
    gl_Position = mvp*vec4(vertexPosition,1);
}
