#pragma once

#if defined(SNOW_DEV_TERRAIN_CACHE) || defined(SNOW_TERRAIN_BAKER) || defined(SNOW_PACKED_TERRAIN)
#define SNOW_TERRAIN_IO
#include "ResourcePack.h"
#include "SceneBatch.h"
#include <climits>
#include <cstdint>
#include <fstream>
#include <string>
#include <type_traits>

// 开发缓存与发布场景共用静态数据布局。显卡对象、指针和个人进度不写入文件。
struct TerrainIO
{
#ifdef SNOW_DEV_TERRAIN_CACHE
    std::fstream& file;
#else
    PackedFile& file;
#endif
    bool reading;
    std::uintmax_t remaining=0;
    bool Block(void* data,size_t bytes,size_t stride=1);

    template<class T> bool Field(T& value)
    {
        static_assert(std::is_trivially_copyable_v<T> && !std::is_pointer_v<T>);
        return Block(&value,sizeof(value));
    }

    template<class T> bool List(std::vector<T>& values,size_t limit=INT_MAX/sizeof(T))
    {
        static_assert(std::is_trivially_copyable_v<T> && !std::is_pointer_v<T>);
        size_t count=values.size();
        if (!Field(count) || count>limit) { return false; }
        if (reading)
        {
            if (count>remaining/sizeof(T)) { return false; }
            values.resize(count);
        }
        return !count || Block(values.data(),count*sizeof(T),sizeof(T));
    }
};

bool TransferMountainMesh(TerrainIO& io);
bool TransferGround(TerrainIO& io);
bool TransferSites(TerrainIO& io);
bool TransferVisitSite(TerrainIO& io);
bool TransferFieldMap(TerrainIO& io);

struct MountainScene;
#if defined(SNOW_TERRAIN_BAKER) || defined(SNOW_PACKED_TERRAIN)
bool TransferBakedShadows(TerrainIO& io,MountainScene& scene);
#endif
#ifdef SNOW_TERRAIN_BAKER
int BakeAllTerrain(const wchar_t* output,const wchar_t* keyFile);
bool SavePublishedTerrain(MountainScene& scene,LandscapeBuffers& buffers);
#elif defined(SNOW_PACKED_TERRAIN)
bool LoadPublishedTerrain(MountainScene& scene,LandscapeBuffers& buffers);
#elif defined(SNOW_DEV_TERRAIN_CACHE)
struct TerrainCache
{
    std::string path;
    std::uint64_t sourceKey=0;
    bool Load(const std::string& obj,std::vector<Mesh>& meshes,std::vector<int>& kinds,LandscapeBuffers& buffers);
    void Save(const std::string& obj,std::vector<Mesh>& meshes,std::vector<int>& kinds,LandscapeBuffers& buffers);
};
#endif
#endif
