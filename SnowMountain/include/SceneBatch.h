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

// 将 CPU 合批和显存上传分开。缓存只保留顶点、索引等数据，不保留显卡对象。
struct LandVertex { Vector3 position,normal; Vector2 uv; float kind; };
struct LandscapeBuffers
{
    std::vector<LandVertex> vertices;
    std::vector<unsigned> indices;
};

void IndexObstacles(bool useSavedHeight=false);
bool CanWalk(float x,float z,float feet=1e30f);
bool ClearFootprint(float x,float z,float w,float d);
bool ClearSight(Vector3 eye,Vector3 target);
void ReleaseLandscape();
void PrepareLandscape(std::vector<Mesh>& meshes,const std::vector<int>& kinds,LandscapeBuffers& buffers);
void UploadLandscape(const LandscapeBuffers& buffers);
void DrawShadowBatch(Shader depth,Matrix vp,int count);
void DrawMeadow(Vector3 eye,int& triangles,int& vertexCount,int& meshCount);
void DrawLandscape(Vector3 eye,const std::vector<Mesh>& meshes,const std::vector<int>& kinds,
                          int& triangles,int& vertexCount,int& meshCount);
