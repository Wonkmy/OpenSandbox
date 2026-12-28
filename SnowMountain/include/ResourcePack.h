#pragma once

// 正式版从 exe 同级读取资源，开发版工作目录仍为 SnowMountain/Data。
#ifdef SNOW_PACKED_TERRAIN
#define SNOW_SAVE(name) name
#else
#define SNOW_SAVE(name) "../../" name
#endif

#if defined(SNOW_PACKED_TERRAIN) || defined(SNOW_TERRAIN_BAKER)
#include <cstdint>
#include <string>
#include <vector>

struct PackedFile
{
#ifdef SNOW_TERRAIN_BAKER
    std::string name;
    bool Write(const void* data,size_t bytes,size_t stride=1) const;
#else
    size_t next=0,end=0;
    std::uint64_t length=0;
    bool Open(const std::string& name);
    bool Read(void* data,size_t bytes);
#endif
};

#ifdef SNOW_TERRAIN_BAKER
bool BeginResourcePack(const wchar_t* output);
bool FinishResourcePack(const wchar_t* keyFile);
#else
bool OpenResourcePack();
std::vector<unsigned char> ReadResource(const char* name);
#endif
#endif
