#pragma once

#ifdef _WIN32
// 图形窗口尚未就绪时也能显示的系统提示。
void ShowStartupError(const wchar_t* message);
#endif

// 正式版打开 PAK 后，工作目录是当前用户的“文档/SnowMountain”。
#ifdef SNOW_PACKED_TERRAIN
// #define SNOW_SAVE(name) name  // 旧版写在 exe 旁。
#define SNOW_SAVE(name) "Saves/" name
inline constexpr char settingsFile[]="settings.ini";
inline constexpr char photoDirectory[]="Photos";
bool PreparePlayerDirectory();
#else
// 开发版仍以 SnowMountain/Data 为工作目录，数据放在程序旁。
#define SNOW_SAVE(name) "../../" name
inline constexpr char settingsFile[]=SNOW_SAVE("settings.ini");
inline constexpr char photoDirectory[]=SNOW_SAVE("FieldJournal");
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
