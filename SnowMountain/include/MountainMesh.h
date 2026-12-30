#pragma once
#include "raylib.h"

bool LoadMountainMesh(const char* path);
void ClearMountainMesh();
bool HasMountainMesh();
BoundingBox MountainMeshBounds();
Vector3 FindMeshSummit(Vector3 original);
Mesh BuildMountainMesh();
unsigned MountainIndex(int index);

// 装饰取露天表面，行走时只取脚下可到达的一层。陡壁和顶板另做体积碰撞。
bool MeshFloor(float x,float z,float maxY,float& height,Vector3& slope);
bool MeshClear(float x,float z,float feet,float radius=.20f,float bodyHeight=1.85f);
bool MeshBlocksSegment(Vector3 start,Vector3 end);
