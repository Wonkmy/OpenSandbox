#pragma once
#include "raylib.h"
#include <cstddef>
#include <string>
#include <vector>

// 路线纵深、场景高差、雪线比例、林木数量、林线比例、峰顶气温。
struct MountainProfile { float length,rise,snow; int trees; float woods,topTemp; };
extern const MountainProfile profiles[5];
extern int mountain;
inline constexpr float startZ=24;
// 旧峰位只用于保持入口溪流、岩柱和湖岸的坐标。新主峰落在各自的山群中。
inline constexpr float oldSummitX[]={72,-86,103,-114,126};
inline constexpr float summitX[]={72,-172,62,-141,280};
// static constexpr float springDistance[]={72,83,92,99,106};
inline constexpr float springDistance[]={84,116,92,99,106};

float Random01();
float Smooth(float a,float b,float x);
float Hash(int x,int z);
float Noise(float x,float z);
float CampZ();
float Stretch();
float WorldZ(float z);
float MassifOffset(int id,float z);
// 选山地图可以读取指定山峰的地貌，不切换当前游戏场景。
// 横向为东，s 为相对营地向北的米数。正值在山体内，负值在外坡。
float MountainInset(int id,float x,float s,float* elevation=nullptr);
Rectangle MountainBounds(int id);
Rectangle SurfaceBounds();
bool OnMountain(float x,float z,float margin);
Vector2 MountainSite(float u,float v,bool foothills);
float Trail(float z,int id=mountain);
float IceTongue(float x,float z,int id=mountain);
// 建图时采样指定山体，进山后直接取脚下三角面的高度。
float Height(float x,float z,int id);
float Height(float x,float z);
float AltitudeFraction(float z);
float SurfaceAt(float x,float z,Vector3& slope);
inline constexpr float noGround=-10000.f;
bool FloorAt(float x,float z,float maxY,float& height,Vector3& slope);
float LayerHeight(float x,float z,float feet);

// 从上游湿地沿溪谷流入林下池塘。地形、水面、动物和小地图使用相同的横断面。
struct WaterSection
{
    float x=0,level=0,width=0,marsh=0;
};
// 原始断面只用于程序地形和选山预览。进山后用实测的河床。
WaterSection OriginalWaterAt(float z,int id);
WaterSection WaterAt(float z);
inline constexpr float waterStep=.5f;
bool InWater(float x,float z,float margin=0);

struct Obstacle { float x,z,r,height=5.2f,base=noGround; };
extern std::vector<Obstacle> rocks;
extern std::vector<Vector3> trees,posts;
extern Vector3 mapCamp,mapHouse,lakeHut,mapStation,summitPoint;
extern float baseElevation;
void FitLandscapeSites();
bool NearBuilding(float x,float z,float margin=0);
extern std::size_t mapRockCount;
extern std::vector<Rectangle> baseFootprints;
bool NearChalet(float x,float z);

// 保留现有合批网格，只记录每块地形或物体在缓冲区中的连续范围。
struct DrawPart
{
    BoundingBox bounds;
    int first,count;
    int farFirst=-1,farCount=0;
    float farDistance=0;
};
// 远近两套索引共用同一张地形顶点表。
inline constexpr int groundSide=221,groundTile=10;
extern std::vector<std::vector<DrawPart>> meshParts;
void IncludePoint(BoundingBox& box,Vector3 p);
void UpdateFrustum(Matrix m);
bool InFrustum(const BoundingBox& box);
// 缓存校验和实际导入使用同一份 OBJ。
std::string MountainSurfacePath();
void LoadMountainSurface(const char* path);
Mesh Ground(int ix,int iz);
Mesh Creek();
Mesh Scree();
void Landmarks(std::vector<Mesh>& meshes,std::vector<int>& kinds);
void Trailhead(std::vector<Mesh>& meshes,std::vector<int>& kinds);

// 地形、建筑和植被在加载时共用这组网格缓冲，FinishMesh 结束当前批次。
extern std::vector<Vector3> points,normals;
extern std::vector<Vector2> plantUV;
extern std::vector<DrawPart> objectParts;
void FinishObject();
void Face(Vector3 a,Vector3 b,Vector3 c);
Mesh FinishMesh();
void Block(Vector3 p,float w,float h,float d,float top=1);
