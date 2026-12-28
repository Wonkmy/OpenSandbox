#pragma once
#include "raylib.h"
#include <vector>

// 每座山一张顶点表，材质编号跟随顶点。32 位索引可跨越原来每张网格的 65535 限制。
struct LandscapeBatch
{
    unsigned vao=0,vertices=0,indices=0;
    int groundCount=0,count=0;
};
extern LandscapeBatch landscapeBatch;

void IndexObstacles();
bool CanWalk(float x,float z);
void ReleaseLandscape();
void UploadLandscape(std::vector<Mesh>& meshes,const std::vector<int>& kinds);
void DrawShadowBatch(Shader depth,Matrix vp,int count);
void DrawMeadow(Vector3 eye,int& triangles,int& vertexCount,int& meshCount);
void DrawLandscape(Vector3 eye,const std::vector<Mesh>& meshes,const std::vector<int>& kinds,
                          int& triangles,int& vertexCount,int& meshCount);
