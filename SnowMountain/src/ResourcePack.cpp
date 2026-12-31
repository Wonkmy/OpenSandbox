#include "ResourcePack.h"
#ifdef _WIN32
// Windows 头文件单独留在这里，避免和 raylib 的 CloseWindow、Rectangle 等名字冲突。
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

void ShowStartupError(const wchar_t* message)
{
    MessageBoxW(nullptr,message,L"雪境之巅 · 无法启动",MB_OK|MB_ICONERROR|MB_SETFOREGROUND);
}
#endif

#if defined(SNOW_PACKED_TERRAIN) || defined(SNOW_TERRAIN_BAKER)
#ifdef SNOW_PACKED_TERRAIN
#include <objbase.h>
#include <shlobj.h>
#pragma comment(lib,"ole32.lib")
#pragma comment(lib,"uuid.lib")
#endif
#include <bcrypt.h>
#include <compressapi.h>
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#ifdef SNOW_TERRAIN_BAKER
#include <cstdio>
#include <deque>
#include <future>
#include <unordered_map>
#endif
#pragma comment(lib,"bcrypt.lib")
#pragma comment(lib,"cabinet.lib")

namespace
{
    using Bytes=std::vector<unsigned char>;
    constexpr unsigned magic=0x314D4E53,blockSize=4*1024*1024;
    struct Seal { unsigned char nonce[12],tag[16]; };
    struct Header { unsigned format=magic,indexBytes=0; Seal seal{}; };
    struct Part
    {
        char name[64]{};
        std::uint64_t offset=0;
        unsigned stored=0,raw=0,stride=1;
        Seal seal{};
    };
    std::vector<Part> parts;
    struct Cipher
    {
        BCRYPT_ALG_HANDLE aes=nullptr;
        BCRYPT_KEY_HANDLE key=nullptr;
        ~Cipher()
        {
            if (key) { BCryptDestroyKey(key); }
            if (aes) { BCryptCloseAlgorithmProvider(aes,0); }
        }
        bool Init(unsigned char (&secret)[32])
        {
            return BCryptOpenAlgorithmProvider(&aes,BCRYPT_AES_ALGORITHM,nullptr,0)>=0 &&
                   BCryptSetProperty(aes,BCRYPT_CHAINING_MODE,(PUCHAR)BCRYPT_CHAIN_MODE_GCM,sizeof(BCRYPT_CHAIN_MODE_GCM),0)>=0 &&
                   BCryptGenerateSymmetricKey(aes,&key,nullptr,0,secret,sizeof(secret),0)>=0;
        }
        // 目录本身也加密并验证。每个独立块使用新的随机 nonce，读取只需解开当前资源。
        bool Process(void* data,unsigned bytes,Seal& seal)
        {
            BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
            BCRYPT_INIT_AUTH_MODE_INFO(info);
            info.pbNonce=seal.nonce; info.cbNonce=sizeof(seal.nonce);
            info.pbTag=seal.tag; info.cbTag=sizeof(seal.tag);
            auto p=static_cast<PUCHAR>(data);
            ULONG written=0;
#ifdef SNOW_TERRAIN_BAKER
            if (BCryptGenRandom(nullptr,seal.nonce,sizeof(seal.nonce),BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0) { return false; }
            return BCryptEncrypt(key,p,bytes,&info,nullptr,0,p,bytes,&written,0)>=0 && written==bytes;
#else
            return BCryptDecrypt(key,p,bytes,&info,nullptr,0,p,bytes,&written,0)>=0 && written==bytes;
#endif
        }
    } cipher;
}

#ifdef SNOW_TERRAIN_BAKER
namespace
{
    namespace fs=std::filesystem;
    fs::path destination,temporary;
    std::ofstream outputFile;
    unsigned char secret[32]{};
    BCRYPT_ALG_HANDLE sha=nullptr;
    std::unordered_map<std::string,size_t> shared;
    std::deque<std::pair<size_t,std::future<Bytes>>> pending;
    std::uint64_t reused=0,original=0;

    // 相邻顶点的相同字节排在一起，提高浮点、索引和深度图的压缩率，不量化坐标。
    Bytes CompressPart(Bytes input,unsigned stride)
    {
        if (stride>1)
        {
            Bytes planes(input.size());
            size_t count=input.size()/stride;
            for (unsigned i=0;i<stride;i++)
            {
                for (size_t j=0;j<count;j++) { planes[i*count+j]=input[j*stride+i]; }
            }
            input.swap(planes);
        }
        COMPRESSOR_HANDLE handle=nullptr;
        if (!CreateCompressor(COMPRESS_ALGORITHM_LZMS,nullptr,&handle)) { return {}; }
        Bytes result(input.size());
        SIZE_T size=0;
        BOOL ok=Compress(handle,input.data(),input.size(),result.data(),result.size(),&size);
        DWORD error=GetLastError();
        CloseCompressor(handle);
        if (!ok && error!=ERROR_INSUFFICIENT_BUFFER) { return {}; }
        if (!ok || size>=input.size()) { return input; }
        result.resize(size);
        return result;
    }

    bool Store(size_t id,Bytes data)
    {
        auto& p=parts[id];
        if (data.empty()) { return false; }
        p.offset=outputFile.tellp();
        p.stored=unsigned(data.size());
        if (!cipher.Process(data.data(),p.stored,p.seal)) { return false; }
        outputFile.write(reinterpret_cast<char*>(data.data()),data.size());
        return outputFile.good();
    }

    bool FinishNext()
    {
        auto& item=pending.front();
        bool ok=Store(item.first,item.second.get());
        pending.pop_front();
        return ok;
    }
}

bool PackedFile::Write(const void* data,size_t bytes,size_t stride) const
{
    if (name.empty() || name.size()>=sizeof(Part::name) || !bytes || !stride || bytes%stride) { return false; }
    const auto* p=static_cast<const unsigned char*>(data);
    const bool png=name.ends_with(".png");
    original+=bytes;
    while (bytes)
    {
        const unsigned n=unsigned(std::min(bytes,blockSize/stride*stride));
        if (!n) { return false; }
        size_t id=parts.size();
        Part part{};
        if (n>=4096 && !png)
        {
            // 完整和试玩场景中相同的碰撞、植被、山体及阴影只写一次。
            unsigned char hash[32];
            if (BCryptHash(sha,nullptr,0,const_cast<PUCHAR>(p),n,hash,sizeof(hash))<0) { return false; }
            auto [it,added]=shared.emplace(std::string(reinterpret_cast<char*>(hash),sizeof(hash)),id);
            if (!added)
            {
                while (!parts[it->second].offset) { if (!FinishNext()) { return false; } }
                part=parts[it->second];
                reused+=n;
            }
        }
        strcpy_s(part.name,name.c_str());
        parts.push_back(part);
        if (!part.offset)
        {
            parts[id].raw=n;
            if (n<4096 || png)
            {
                if (!Store(id,Bytes(p,p+n))) { return false; }
            }
            else
            {
                parts[id].stride=unsigned(stride);
                // 最多六个并行压缩块，不把所有山的原始数据留在内存。
                if (pending.size()>=6 && !FinishNext()) { return false; }
                pending.emplace_back(id,std::async(std::launch::async,CompressPart,Bytes(p,p+n),unsigned(stride)));
            }
        }
        bytes-=n;
        p+=n;
    }
    return true;
}

bool BeginResourcePack(const wchar_t* output)
{
    destination=output;
    temporary=destination;
    temporary+=".tmp";
    std::error_code error;
    fs::create_directories(destination.parent_path(),error);
    if (error || BCryptGenRandom(nullptr,secret,sizeof(secret),BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0 ||
        !cipher.Init(secret) || BCryptOpenAlgorithmProvider(&sha,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0) { return false; }
    outputFile.open(temporary,std::ios::binary|std::ios::trunc);
    Header header;
    outputFile.write(reinterpret_cast<const char*>(&header),sizeof(header));
    // 只收集运行资源，授权文件另随包分发，原始 OBJ 只参与场景烘焙。
    for (const auto& file:fs::directory_iterator("."))
    {
        if (!file.is_regular_file()) { continue; }
        auto ext=file.path().extension();
        // 旧版额外放行 file.path().filename()=="servers.ini"。环境配置归服务端，客户端不打包任何 ini。
        if (ext!=".png" && ext!=".frag" && ext!=".vert" && ext!=".ttf" && ext!=".svg" && ext!=".glb") { continue; }
        if (file.path().filename()=="depth.frag") { continue; }
        Bytes data(file.file_size());
        std::ifstream input(file.path(),std::ios::binary);
        if (!input.read(reinterpret_cast<char*>(data.data()),data.size()) ||
            !PackedFile{file.path().filename().string()}.Write(data.data(),data.size())) { return false; }
    }
    return outputFile.good();
}

bool FinishResourcePack(const wchar_t* keyFile)
{
    while (!pending.empty()) { if (!FinishNext()) { return false; } }
    BCryptCloseAlgorithmProvider(sha,0);
    Header header;
    header.indexBytes=unsigned(parts.size()*sizeof(Part));
    if (!header.indexBytes || header.indexBytes>16*1024*1024 || !cipher.Process(parts.data(),header.indexBytes,header.seal)) { return false; }
    outputFile.write(reinterpret_cast<const char*>(parts.data()),header.indexBytes);
    auto size=outputFile.tellp();
    outputFile.seekp(0);
    outputFile.write(reinterpret_cast<const char*>(&header),sizeof(header));
    outputFile.close();
    if (!outputFile) { return false; }
    // 每次发布重新生成密钥，只在构建中间目录生成编译用字节，密钥文件不进分发包。
    std::ofstream key(std::filesystem::path(keyFile),std::ios::trunc);
    for (auto value:secret) { key<<unsigned(value)<<','; }
    key.close();
    SecureZeroMemory(secret,sizeof(secret));
    if (!key) { return false; }
    std::error_code error;
    fs::rename(temporary,destination,error);
    std::printf("SnowMountain.pak: %.2f MiB, shared %.2f MiB of %.2f MiB\n",
        double(std::streamoff(size))/1048576.,reused/1048576.,original/1048576.);
    return !error;
}
#else
namespace
{
    namespace fs=std::filesystem;
    std::ifstream inputFile;
    fs::path gameDirectory;
}

bool PreparePlayerDirectory()
{
    // 读取系统实际的文档位置，兼容中文用户名、OneDrive 和重定向到其他盘的目录。
    PWSTR documents=nullptr;
    HRESULT result=SHGetKnownFolderPath(FOLDERID_Documents,KF_FLAG_CREATE,nullptr,&documents);
    if (FAILED(result))
    {
        CoTaskMemFree(documents);
        MessageBoxW(nullptr,L"无法打开当前用户的“文档”目录，请检查目录位置和访问权限。",L"雪境之巅",MB_ICONERROR);
        return false;
    }
    const fs::path root=fs::path(documents)/L"SnowMountain";
    CoTaskMemFree(documents);
    try
    {
        // 文档里可能已有同名文件夹。以 Saves 为首次迁移依据，保留已有的设置和照片。
        const auto saves=root/"Saves";
        const auto photos=root/photoDirectory;
        fs::create_directories(photos);
        if (!fs::exists(saves))
        {
            // 全部复制完成再启用 Saves，中断后下次启动可继续，旧版原件不动。
            const auto pending=root/"Saves.import";
            fs::create_directory(pending);
            for (const char* name:{"expedition.txt","summits.txt","exploration_01.bin","exploration_02.bin",
                                  "exploration_03.bin","exploration_04.bin","exploration_05.bin"})
            {
                const auto source=gameDirectory/name;
                if (!fs::is_regular_file(source)) { continue; }
                fs::copy_file(source,pending/name,fs::copy_options::overwrite_existing);
            }
            if (!fs::exists(root/settingsFile) && fs::is_regular_file(gameDirectory/settingsFile))
            {
                fs::copy_file(gameDirectory/settingsFile,root/settingsFile,fs::copy_options::skip_existing);
            }
            const auto oldPhotos=gameDirectory/"FieldJournal";
            if (fs::is_directory(oldPhotos))
            {
                for (const auto& file:fs::directory_iterator(oldPhotos))
                {
                    if (!file.is_regular_file() || file.path().extension()!=".png") { continue; }
                    fs::copy_file(file.path(),photos/file.path().filename(),fs::copy_options::skip_existing);
                }
            }
            fs::rename(pending,saves);
        }
        else { fs::create_directories(saves); } // 同名文件占用时按目录错误处理，避免静默丢档。
        // 在加载任何存档、启动照片线程之前切换一次。PAK 已由独立文件句柄打开。
        fs::current_path(root);
        return true;
    }
    catch (const fs::filesystem_error&)
    {
        MessageBoxW(nullptr,L"无法准备“文档\\SnowMountain”或复制旧存档。请检查访问权限和可用空间后重试。原文件已保留。",
                    L"雪境之巅",MB_ICONERROR);
        return false;
    }
}

bool OpenResourcePack()
{
    unsigned char secret[32]={
#include "SnowPackKey.inc"
    };
    bool ready=cipher.Init(secret);
    SecureZeroMemory(secret,sizeof(secret));
    // inputFile.open("SnowMountain.pak",std::ios::binary|std::ios::ate);
    // 资源始终在程序旁，用宽字符路径避免安装目录中的中文被转码。
    std::wstring exe(32768,L'\0');
    DWORD length=GetModuleFileNameW(nullptr,exe.data(),DWORD(exe.size()));
    if (!length || length>=exe.size()) { return false; }
    exe.resize(length);
    gameDirectory=fs::path(exe).parent_path();
    inputFile.open(gameDirectory/"SnowMountain.pak",std::ios::binary|std::ios::ate);
    if (!ready || !inputFile) { return false; }
    const std::uint64_t size=inputFile.tellg();
    inputFile.seekg(0);
    Header header;
    if (!inputFile.read(reinterpret_cast<char*>(&header),sizeof(header)) || header.format!=magic ||
        !header.indexBytes || header.indexBytes>16*1024*1024 || header.indexBytes%sizeof(Part) ||
        header.indexBytes+sizeof(header)>size) { return false; }
    const auto start=size-header.indexBytes;
    inputFile.seekg(start);
    parts.resize(header.indexBytes/sizeof(Part));
    if (!inputFile.read(reinterpret_cast<char*>(parts.data()),header.indexBytes) ||
        !cipher.Process(parts.data(),header.indexBytes,header.seal)) { return false; }
    for (auto& p:parts)
    {
        if (p.name[sizeof(p.name)-1] || !p.raw || p.raw>blockSize || !p.stored || p.stored>p.raw ||
            !p.stride || p.stride>128 || p.raw%p.stride || p.offset<sizeof(header) ||
            p.offset>start || p.stored>start-p.offset) { return false; }
    }
    return true;
}

bool PackedFile::Open(const std::string& name)
{
    length=0;
    next=0;
    while (next<parts.size() && name!=parts[next].name) { ++next; }
    end=next;
    while (end<parts.size() && name==parts[end].name) { length+=parts[end++].raw; }
    return length!=0;
}

bool PackedFile::Read(void* data,size_t bytes)
{
    auto* dst=static_cast<unsigned char*>(data);
    while (bytes)
    {
        if (next>=end) { return false; }
        auto& p=parts[next++];
        if (p.raw>bytes) { return false; }
        Bytes encoded(p.stored);
        inputFile.clear();
        inputFile.seekg(p.offset);
        if (!inputFile.read(reinterpret_cast<char*>(encoded.data()),encoded.size()) ||
            !cipher.Process(encoded.data(),p.stored,p.seal)) { return false; }
        Bytes planes;
        if (p.stride>1) { planes.resize(p.raw); }
        auto* raw=p.stride>1?planes.data():dst;
        if (p.stored==p.raw) { memcpy(raw,encoded.data(),p.raw); }
        else
        {
            DECOMPRESSOR_HANDLE handle=nullptr;
            if (!CreateDecompressor(COMPRESS_ALGORITHM_LZMS,nullptr,&handle)) { return false; }
            SIZE_T size=0;
            BOOL ok=Decompress(handle,encoded.data(),encoded.size(),raw,p.raw,&size);
            CloseDecompressor(handle);
            if (!ok || size!=p.raw) { return false; }
        }
        if (p.stride>1)
        {
            size_t count=p.raw/p.stride;
            for (unsigned i=0;i<p.stride;i++)
            {
                for (size_t j=0;j<count;j++) { dst[j*p.stride+i]=planes[i*count+j]; }
            }
        }
        dst+=p.raw;
        bytes-=p.raw;
    }
    return true;
}

std::vector<unsigned char> ReadResource(const char* name)
{
    PackedFile file;
    if (!file.Open(name) || file.length>INT_MAX) { return {}; }
    Bytes data(size_t(file.length));
    if (!file.Read(data.data(),data.size())) { return {}; }
    return data;
}
#endif
#endif
