#include "Summit.h"
#include "Expedition.h"
#include "Landscape.h"
#include "Multiplayer.h"
#include "SnowNet/RoomClient.h"
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <future>
#include <utility>

// 仅本文件启用随 raylib 附带的 JPEG 编解码。工作线程不接触窗口、显存或网络。
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_NO_SIMD
#define STBI_MAX_DIMENSIONS 1600
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#include "external/stb_image.h"
#define STBI_WRITE_NO_STDIO
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "external/stb_image_write.h"

using snow::net::Peak;

namespace
{
using namespace snow::net;
std::future<Bytes> encoding;
std::future<bool> saving;
unsigned encoderToken=0,saverToken=0,encoderId=0,saverId=0;

void Append(void* context,void* data,int size)
{
    auto& bytes=*static_cast<Bytes*>(context);
    auto ptr=static_cast<unsigned char*>(data);
    bytes.insert(bytes.end(),ptr,ptr+size);
}

Bytes EncodePhoto(Image shot,const std::vector<PhotoTag>& tags)
{
    // 只同步编号和归一化坐标，昵称和“自己”标识在每台电脑按名单还原。
    Bytes bytes;
    auto put=[&](unsigned value,int n)
    {
        while (n--) { bytes.push_back(static_cast<unsigned char>(value>>(8*n))); }
    };
    put(unsigned(tags.size()),1);
    for (const auto& tag:tags)
    {
        put(tag.id,4);
        put(unsigned(std::clamp(tag.x,0.f,1.f)*65535+.5f),2);
        put(unsigned(std::clamp(tag.y,0.f,1.f)*65535+.5f),2);
    }
    auto header=bytes.size();
    ImageFormat(&shot,PIXELFORMAT_UNCOMPRESSED_R8G8B8);
    for (int limit:{1600,1280,960,640})
    {
        int longest=std::max(shot.width,shot.height);
        if (longest>limit)
        {
            ImageResize(&shot,std::max(1,shot.width*limit/longest),std::max(1,shot.height*limit/longest));
        }
        bytes.resize(header);
        if (!IsImageValid(shot) || !stbi_write_jpg_to_func(Append,&bytes,shot.width,shot.height,3,shot.data,limit>=1280?88:78))
        { bytes.clear(); break; }
        if (bytes.size()<=printLimit) { break; }
    }
    UnloadImage(shot);
    if (bytes.size()>printLimit) { return {}; }
    return bytes;
}

bool SavePrint(const Bytes& bytes,const std::vector<Member>& members,unsigned self,const std::string& path)
{
    if (bytes.empty() || bytes[0]<2 || bytes[0]>maxRoomPlayers || bytes.size()<=1u+8u*bytes[0]) { return false; }
    std::size_t pos=1;
    auto get=[&](int n)
    {
        unsigned value=0;
        while (n--) { value=(value<<8)|bytes[pos++]; }
        return value;
    };
    std::vector<PhotoTag> tags;
    bool included=false;
    for (int i=0;i<bytes[0];++i)
    {
        unsigned id=get(4);
        float x=get(2)/65535.f,y=get(2)/65535.f;
        auto it=std::find_if(members.begin(),members.end(),[&](const auto& m){ return m.id==id; });
        if (it==members.end()) { continue; }
        tags.push_back({id,it->name,x,y,id==self});
        included|=id==self;
    }
    if (!included) { return false; }
    const auto* jpg=bytes.data()+pos;
    int length=int(bytes.size()-pos),w=0,h=0,channels=0;
    if (!stbi_info_from_memory(jpg,length,&w,&h,&channels) || w<1 || h<1 || w>1600 || h>1600) { return false; }
    auto pixels=stbi_load_from_memory(jpg,length,&w,&h,&channels,3);
    if (!pixels) { return false; }
    Bytes png;
    bool ok=stbi_write_png_to_func(Append,&png,w,h,3,pixels,w*3)!=0;
    stbi_image_free(pixels);
    if (!ok || png.empty()) { return false; }
    // 网络数据永远不能指定文件名。先写临时文件，成功后再让相册看到完整 PNG。
    std::error_code error;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(),error);
    if (error) { return false; }
    std::ofstream file(path+".tmp",std::ios::binary);
    file.write(reinterpret_cast<const char*>(png.data()),std::streamsize(png.size()));
    file.close();
    if (file.fail()) { return false; }
    std::filesystem::rename(path+".tmp",path,error);
    return !error && SavePhotoTags(path,tags);
}
}

bool SubmitSummitPhoto(Image shot,const std::vector<PhotoTag>& tags,std::packaged_task<void()> preview)
{
    auto& c=OnlineClient();
    // 快门帧已通过深度查询过滤遮挡，避免把有人缺席的照片发给全房。
    bool complete=c.PhotoGroup().size()>=2;
    for (const auto& player:c.PhotoGroup())
    {
        if (player.summitMs && std::none_of(tags.begin(),tags.end(),[&](const PhotoTag& t){ return t.id==player.id; }))
        { complete=false; }
    }
    if (!complete || !IsImageValid(shot) || encoding.valid())
    {
        if (shot.data) { UnloadImage(shot); }
        c.SendPeak(complete?Peak::Cancel:Peak::Missed);
        return false;
    }
    encoderToken=c.PeakState().token;
    encoderId=c.Self();
    encoding=std::async(std::launch::async,[shot,tags,preview=std::move(preview)]() mutable
    {
        if (preview.valid()) { preview(); }
        return EncodePhoto(shot,tags);
    });
    return true;
}

void UpdateSummitPhoto()
{
    auto& c=OnlineClient();
    const auto& e=c.PeakState();
    if (encoding.valid() && encoding.wait_for(std::chrono::seconds(0))==std::future_status::ready)
    {
        auto image=encoding.get();
        if (e.kind==Peak::Cheer && encoderToken==e.token && encoderId==c.Self())
        {
            if (image.empty()) { c.SendPeak(Peak::Cancel); }
            else { c.UploadPrint(std::move(image)); }
        }
    }
    if (saving.valid() && saving.wait_for(std::chrono::seconds(0))==std::future_status::ready)
    {
        bool saved=saving.get();
        if (e.kind==Peak::Sharing && saverToken==e.token && saverId==c.Self())
        {
            if (!saved) { FieldMessage("照片保存失败，请检查目录写入权限"); }
            c.SendPeak(saved?Peak::Saved:Peak::Missed);
        }
    }
    if (e.kind!=Peak::Sharing || saving.valid() || c.PrintSaved()) { return; }
    auto image=c.TakePrint();
    if (image.empty()) { return; }
    saverToken=e.token;
    saverId=c.Self();
    auto stamp=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    albumTopic=landscapeTopic+mountain;
    std::string path=std::string(PhotoFolder())+"/"+std::to_string(stamp)+"_"+std::to_string(albumTopic)+"_"+
        std::to_string(mountain)+"_summit_"+std::to_string(e.token)+"_p"+std::to_string(OnlineSpawnSlot()+1)+".png";
    saving=std::async(std::launch::async,SavePrint,std::move(image),c.PhotoGroup(),saverId,path);
}

void FinishSummitPhoto()
{
    if (encoding.valid()) { encoding.wait(); encoding={}; }
    if (saving.valid()) { saving.wait(); saving={}; }
}
