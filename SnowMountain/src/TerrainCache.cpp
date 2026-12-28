#include "TerrainCache.h"
#ifdef SNOW_TERRAIN_IO
#include "Biomes.h"
#include "Climb.h"
#include "MountainMesh.h"
#include "MountainMap.h"
#include "MountainScene.h"
#include "Trial.h"
#include <filesystem>

namespace fs=std::filesystem;

// 改动地形算法、植被规则、任务选址或二进制布局时递增。无需让玩家存档跟着失效。
static constexpr unsigned cacheVersion=1;
#ifdef SNOW_DEV_TERRAIN_CACHE
static constexpr char cacheDirectory[]="../../TerrainCache";
#endif

#ifndef SNOW_PACKED_TERRAIN
// 检查实际选中的 OBJ 内容，兼容复制后修改时间改变、同尺寸覆盖和保留时间戳的导出。
static std::uint64_t SourceKey(const std::string& path)
{
    std::ifstream file(path,std::ios::binary);
    if (!file) { return 0; }
    std::vector<unsigned char> chunk(1024*1024);
    std::uint64_t key=0;
    while (file)
    {
        file.read(reinterpret_cast<char*>(chunk.data()),chunk.size());
        int size=int(file.gcount());
        if (!size) { break; }
        key=(key*1099511628211ULL) ^ (std::uint64_t(size)<<32) ^ ComputeCRC32(chunk.data(),size);
    }
    return file.eof() && !file.bad()?key:0;
}
#endif

// 发布资源由加密包逐块认证，开发缓存保留原来的 CRC 和磁盘格式。
bool TerrainIO::Block(void* data,size_t bytes,size_t stride)
{
    if (bytes>INT_MAX) { return false; }
#ifdef SNOW_TERRAIN_BAKER
    return file.Write(data,bytes,stride);
#elif defined(SNOW_PACKED_TERRAIN)
    if (bytes>remaining || !file.Read(data,bytes)) { return false; }
    remaining-=bytes;
    return true;
#else
    unsigned crc=0;
    if (reading)
    {
        if (remaining<sizeof(crc)+bytes) { return false; }
        remaining-=sizeof(crc)+bytes;
        file.read(reinterpret_cast<char*>(&crc),sizeof(crc));
        file.read(static_cast<char*>(data),bytes);
        return file && crc==ComputeCRC32(static_cast<unsigned char*>(data),int(bytes));
    }
    crc=ComputeCRC32(static_cast<unsigned char*>(data),int(bytes));
    file.write(reinterpret_cast<const char*>(&crc),sizeof(crc));
    file.write(static_cast<const char*>(data),bytes);
    return file.good();
#endif
}

struct CacheHeader
{
#ifdef SNOW_DEV_TERRAIN_CACHE
    unsigned magic=0x534D4348,version=cacheVersion;
#else
    // 发布场景额外包含静态光照，禁止与开发缓存混用。
    unsigned magic=0x534D5054,version=cacheVersion;
#endif
    int id=mountain,trial=MountainUnlocked(mountain)?0:1;
    std::uint64_t obj=0;
};

static bool TransferScene(TerrainIO& io,std::uint64_t key,std::vector<Mesh>& meshes,
                          std::vector<int>& kinds,LandscapeBuffers& buffers,MountainScene* scene=nullptr)
{
    CacheHeader header;
    header.obj=key;
    if (!io.Field(header) || header.magic!=CacheHeader{}.magic || header.version!=cacheVersion ||
        !header.obj || (key && header.obj!=key) || header.id!=mountain ||
        header.trial!=int(!MountainUnlocked(mountain))) { return false; }

    if (!TransferMountainMesh(io) || !TransferGround(io) || !TransferSites(io)) { return false; }
    if (!io.List(rocks) || !io.Field(mapRockCount) || mapRockCount>rocks.size() ||
        !io.List(trees) || !io.List(posts) || !io.List(baseFootprints) || !io.List(plantRoots) ||
        !io.List(pasture) || !io.List(grassSeeds) || !io.List(grassTiles)) { return false; }
    if (header.trial && !io.Field(trialSign)) { return false; }

    // 合批后 Mesh 只剩调试面板用的数量。实际绘制依赖各块范围、远景索引和连续顶点表。
    if (!io.List(kinds,256) || kinds.empty()) { return false; }
    if (io.reading)
    {
        meshes.resize(kinds.size());
        meshParts.resize(kinds.size());
    }
    if (meshes.size()!=kinds.size() || meshParts.size()!=kinds.size()) { return false; }
    for (size_t i=0;i<meshes.size();i++)
    {
        if (!io.Field(meshes[i].vertexCount) || !io.Field(meshes[i].triangleCount) ||
            !io.List(meshParts[i])) { return false; }
    }
    auto& batch=landscapeBatch;
    if (!io.Field(batch.groundCount) || !io.Field(batch.count) || !io.List(buffers.vertices) ||
        !io.List(buffers.indices) || batch.groundCount<=0 || batch.groundCount>batch.count ||
        size_t(batch.count)>buffers.indices.size() || buffers.vertices.empty()) { return false; }
    if (!TransferVisitSite(io) || !TransferFieldMap(io)) { return false; }
#ifndef SNOW_DEV_TERRAIN_CACHE
    if (!scene || !TransferBakedShadows(io,*scene)) { return false; }
#endif
    return !io.reading || !io.remaining;
}

#ifdef SNOW_DEV_TERRAIN_CACHE
bool TerrainCache::Load(const std::string& obj,std::vector<Mesh>& meshes,
                        std::vector<int>& kinds,LandscapeBuffers& buffers)
{
    sourceKey=SourceKey(obj);
    if (!sourceKey) { return false; }
    // 试玩有额外围栏、路牌和瞭望空地，解锁后不能复用这些几何与碰撞。
    path=std::string(cacheDirectory)+"/"+fs::path(obj).stem().string()+
         (MountainUnlocked(mountain)?".bin":".trial.bin");
    std::error_code error;
    auto bytes=fs::file_size(path,error);
    if (!error)
    {
        std::fstream file(path,std::ios::binary|std::ios::in);
        TerrainIO io{file,true,bytes};
        if (file && TransferScene(io,sourceKey,meshes,kinds,buffers))
        {
            TraceLog(LOG_INFO,"Terrain cache HIT: %s (%s)",path.c_str(),obj.c_str());
            TraceLog(LOG_INFO,"Summit (%.2f, %.2f, %.2f)",summitPoint.x,summitPoint.y,summitPoint.z);
            return true;
        }
        // 可能已经读入部分网格，不能让旧的范围、顶点或碰撞混进重新生成的场景。
        ClearMountainMesh();
        meshes.clear(); meshParts.clear(); kinds.clear(); rocks.clear();
        buffers={}; landscapeBatch={};
    }
    TraceLog(LOG_INFO,"Terrain cache MISS: %s",path.c_str());
    return false;
}

void TerrainCache::Save(const std::string& obj,std::vector<Mesh>& meshes,
                        std::vector<int>& kinds,LandscapeBuffers& buffers)
{
    // 缺失、解析失败或加载期间被 Blender 覆盖时，不用回退地形替换上次有效缓存。
    if (!sourceKey || !HasMountainMesh() || SourceKey(obj)!=sourceKey) { return; }
    std::error_code error;
    fs::create_directories(cacheDirectory,error);
    if (!error)
    {
        std::string temp=path+".tmp";
        std::fstream file(temp,std::ios::binary|std::ios::out|std::ios::trunc);
        TerrainIO io{file,false};
        bool complete=file && TransferScene(io,sourceKey,meshes,kinds,buffers);
        file.close();
        if (complete && file)
        {
            fs::rename(temp,path,error);
            if (!error)
            {
                TraceLog(LOG_INFO,"Terrain cache SAVED: %s",path.c_str());
                return;
            }
        }
        fs::remove(temp,error);
    }
    TraceLog(LOG_WARNING,"Cannot save terrain cache: %s, using generated scene",path.c_str());
}
#else
// 一次进山只读所选场景。文件名和头部均区分正式开放与体验区。
static std::string SceneFile()
{
    return "mountain_0"+std::to_string(mountain+1)+(MountainUnlocked(mountain)?".smt":".trial.smt");
}

#ifdef SNOW_TERRAIN_BAKER
// 原 bakeDirectory 存放独立的 .smt，现在各山的分块直接进入同一个资源包。
static std::uint64_t bakeKey=0;

bool SavePublishedTerrain(MountainScene& scene,LandscapeBuffers& buffers)
{
    if (SourceKey(MountainSurfacePath())!=bakeKey)
    {
        TraceLog(LOG_WARNING,"OBJ changed during baking: %s",MountainSurfacePath().c_str());
        return false;
    }
    PackedFile file{SceneFile()};
    TerrainIO io{file,false};
    return TransferScene(io,bakeKey,scene.meshes,scene.kinds,buffers,&scene);
#if 0 // 原来每座山单独写出明文 .smt，保留作格式对照。
    auto path=bakeDirectory/SceneFile();
    auto temp=path;
    temp+=".tmp";
    std::fstream file(temp,std::ios::binary|std::ios::out|std::ios::trunc);
    TerrainIO io{file,false};
    bool complete=file && TransferScene(io,bakeKey,scene.meshes,scene.kinds,buffers,&scene);
    file.close();
    std::error_code error;
    if (complete && file)
    {
        fs::rename(temp,path,error);
        if (!error) { return true; }
    }
    fs::remove(temp,error);
    return false;
#endif
}

int BakeAllTerrain(const wchar_t* output,const wchar_t* keyFile)
{
    // 发布脚本把工作目录固定在项目 SnowMountain/Data。烘焙工具不读取开发缓存或个人存档。
    if (!BeginResourcePack(output)) { return 1; }
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
    InitWindow(64,64,"SnowMountain terrain baker");
    if (!IsWindowReady()) { return 1; }
    bool ok=true;
    for (int id=0;id<5 && ok;id++)
    {
        mountain=id;
        bakeKey=SourceKey(MountainSurfacePath());
        if (!bakeKey)
        {
            TraceLog(LOG_WARNING,"Cannot read project OBJ: %s",MountainSurfacePath().c_str());
            ok=false;
            break;
        }
        for (int variant=0;variant<(id<2?1:2);variant++)
        {
            // 仅工具进程内切换前置结局，沿用游戏生成围栏、避让树石和委托区域的逻辑。
            for (bool& done:hasBestEnd) { done=variant==0; }
            TraceLog(LOG_INFO,"Baking %s from %s",SceneFile().c_str(),MountainSurfacePath().c_str());
            MountainScene scene;
            ok=scene.Load(id);
            scene.Release();
            UnloadMountainMaps();
            if (!ok)
            {
                TraceLog(LOG_WARNING,"Terrain bake failed: %s",SceneFile().c_str());
                break;
            }
        }
    }
    CloseWindow();
    return ok && FinishResourcePack(keyFile)?0:1;
}
#else
bool LoadPublishedTerrain(MountainScene& scene,LandscapeBuffers& buffers)
{
    // 正式包不携带 OBJ，直接按山峰及解锁状态读成品，头部版本与各数据块仍须校验。
    // 原 std::fstream file("Terrain/"+SceneFile(),...) 改成包内读取，磁盘不落地明文。
    const std::string path=SceneFile();
    PackedFile file;
    if (!file.Open(path)) { return false; }
    TerrainIO io{file,true,file.length};
    if (!TransferScene(io,0,scene.meshes,scene.kinds,buffers,&scene))
    {
        TraceLog(LOG_WARNING,"Missing or invalid published terrain: %s",path.c_str());
        return false;
    }
    TraceLog(LOG_INFO,"Loaded published terrain: %s",path.c_str());
    return true;
}
#endif
#endif
#endif
