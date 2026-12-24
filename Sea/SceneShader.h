#pragma once
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include <string>

inline std::string Read(const std::string& path)
{
    char* data=LoadFileText(path.c_str());
    if (!data) { return {}; }
    std::string text(data);
    UnloadFileText(data);
    return text;
}

inline Shader Program(const std::string& name)
{
    std::string path="Sea/Shaders/"+name;
    auto vs=Read(path+".vert"), fs=Read(path+".frag");
    const std::string include="#include \"Environment.glsl\"";
    auto at=fs.find(include);
    if (at==std::string::npos || vs.empty()) { return {}; }
    fs.replace(at,include.size(),Read("Sea/Shaders/Environment.glsl"));
    return LoadShaderFromMemory(vs.c_str(),fs.c_str());
}

inline void Uniform(Shader s,const char* key,float v)
{
    SetShaderValue(s,GetShaderLocation(s,key),&v,SHADER_UNIFORM_FLOAT);
}

inline void DrawSky(Shader sky,unsigned vao)
{
    Matrix rotation=rlGetMatrixModelview();
    rotation.m12=rotation.m13=rotation.m14=0;
    Matrix inverse=MatrixInvert(MatrixMultiply(rotation,rlGetMatrixProjection()));
    SetShaderValueMatrix(sky,GetShaderLocation(sky,"inverseSky"),inverse);
    rlDisableDepthMask();
    rlEnableShader(sky.id);
    rlEnableVertexArray(vao);
    rlDrawVertexArray(0,3);
    rlDisableVertexArray();
    rlDisableShader();
    rlEnableDepthMask();
}
