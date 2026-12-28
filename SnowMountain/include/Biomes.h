#pragma once
#include "Landscape.h"

struct GrazingPatch { Vector3 pos; float ready=0; };
// 只保存每束草的根、地面坡度、高度和最远显示距离。叶片在顶点着色器中展开。
struct GrassSeed { Vector3 root,slope; float height,range; };

extern std::vector<Vector3> plantRoots;
extern std::vector<GrazingPatch> pasture;
extern std::vector<GrassSeed> grassSeeds;
extern std::vector<DrawPart> grassTiles;

void Woodland(std::vector<Mesh>& meshes,std::vector<int>& kinds);
