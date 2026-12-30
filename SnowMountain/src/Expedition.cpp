#include "Expedition.h"
#include "Controls.h"
#include "Summit.h"
#include "Climb.h"
#include "Multiplayer.h"
#include "ResourcePack.h"
#include "Landscape.h"
#include "MountainMesh.h"
#include "MountainUI.h"
#include "Progression.h"
#include "SceneBatch.h"
#include "TerrainCache.h"
#include "Trial.h"
#include "Wind.h"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <future>
#include <string>
#include <utility>

const FieldJob jobs[5][4]={
    {
        {VisitSite,1,5,"初入雨林","沿溪潭上溯，走到瀑布下的浅滩"},
        {WildlifeShot,1,6,"林间来客","用相机拍到任意一种野生动物"},
        {HighMarker,1500,8,"探险记录","在 1500 m 以上按 F 新建标记"},
        {FireRest,5,6,"荒野求生","生火，在火边连续休息 5 秒"}
    },{
        {VisitSite,1,5,"冰斗湖畔","穿过草甸，抵达开阔的湖岸"},
        {FindSupplies,2,7,"牧人的行囊","在林线下两处不同地点搜寻"},
        {WildlifeShot,2,9,"高山生灵","拍下两种不同的野生动物"},
        {CampNight,5,7,"草甸营地","找一片缓坡，搭帐篷休息 5 秒"}
    },{
        {FindSupplies,2,7,"峡谷遗物","在两处不同的岩石旁搜寻"},
        {HighMarker,2500,8,"岩壁测绘","在 2500 m 以上按 F 新建标记"},
        {VistaShot,1800,6,"峡谷长镜","在 1800 m 以上拍一张照片"},
        {CampNight,5,6,"避风之处","在干燥的缓坡搭帐篷休息 5 秒"}
    },{
        {VisitSite,1,6,"湿地足迹","沿溪流找到上游芦苇湿地"},
        {WildlifeShot,2,9,"秋林物语","拍下两种不同的野生动物"},
        {CampNight,5,7,"秋林小憩","在干燥的缓坡搭帐篷休息 5 秒"},
        {HighMarker,3000,9,"山腰手记","在 3000 m 以上按 F 新建标记"}
    },{
        {WildlifeShot,1,6,"极地来客","在林带或岩坡拍到野生动物"},
        {FindSupplies,1,8,"高山补给","在 2700 m 以上停步搜寻物资"},
        {CampNight,5,10,"雪线营地","在 3200 m 以上搭帐篷休息 5 秒"},
        {HighMarker,6000,12,"最后的路标","在 6000 m 以上按 F 新建标记"}
    }
};

FieldTrip trip;

enum class VisitArea { Landmark,Shore,Dry };
static VisitArea visits[5]{};
static bool rockSitesAvailable=true;

#ifdef SNOW_TERRAIN_IO
bool TransferVisitSite(TerrainIO& io)
{
    // 这里只保留地形对应的任务类型，不保存任何一局的完成情况。
    if (mountain==2)
    {
        int available=rockSitesAvailable?1:0;
        if (!io.Field(available)) { return false; }
        rockSitesAvailable=available!=0;
        return true;
    }
    return io.Field(visits[mountain]);
}
#endif

static bool AtWaterLandmark(float z,WaterSection w)
{
    if (mountain==0)
    {
        // 在跌水下方的浅滩触发，随瀑布位置移动。
        auto upstream=WaterAt(z-9);
        return upstream.width>0 && upstream.level-w.level>4.f;
    }
    if (mountain==1) { return w.width>9; }
    return mountain==3 && w.marsh>.46f;
}

void LocateVisitSite()
{
    if (mountain==2)
    {
        // 山体削平后若没有两处相隔足够远的碎石，改在两处干地寻找。
        rockSitesAvailable=false;
        for (size_t i=1;i<mapRockCount;i++)
        {
            if (hypotf(rocks[i].x-rocks[0].x,rocks[i].z-rocks[0].z)>=14)
            {
                rockSitesAvailable=true;
                break;
            }
        }
        return;
    }
    if (mountain==4) { return; }
    auto& area=visits[mountain];
    area=VisitArea::Dry;
    // 树石生成后检查两岸是否有可站立的位置，避免在已消失的水域保留任务触发区。
    for (float s=20;s<springDistance[mountain];s+=waterStep)
    {
        float z=startZ-s;
        auto w=WaterAt(z);
        if (!w.width) { continue; }
        bool landmark=AtWaterLandmark(z,w);
        if (!landmark && area==VisitArea::Shore) { continue; }
        for (float side:{-1.f,1.f})
        {
            for (float offset:{.6f,1.8f,3.f})
            {
                float x=w.x+side*(w.width+offset);
                Vector3 slope;
                float y=SurfaceAt(x,z,slope);
                if (fabsf(y-w.level)>=4 || Vector3LengthSqr(slope)>1.8f ||
                    !CanWalk(x,z,y) || !MeshClear(x,z,y)) { continue; }
                area=landmark?VisitArea::Landmark:VisitArea::Shore;
                if (landmark) { return; }
                break;
            }
        }
    }
}

FieldJob SceneJob(int id,int index)
{
    FieldJob job=jobs[id][index];
    if (job.kind==HighMarker) { job.hint=TextFormat("在 %d m 以上按 %s 新建标记",job.target,Shortcut(ActMark)); }
    if (id==2 && job.kind==FindSupplies && !rockSitesAvailable) { job.hint="在两处不同的干地搜寻"; }
    if (job.kind==VisitSite && visits[id]==VisitArea::Shore)
    {
        job.title="水岸调查";
        job.hint="走到溪流或湖边";
    }
    else if (job.kind==VisitSite && visits[id]==VisitArea::Dry)
    {
        job.title="山地探险";
        job.hint="本局徒步行走 40 米";
    }
    return job;
}

void FieldMessage(const char* text)
{
    // TextFormat 使用循环缓冲，跨帧提示要复制到本局内存。
    std::snprintf(trip.message,sizeof(trip.message),"%s",text);
    trip.messageTime=3;
}

int JobProgress(const FieldJob& job)
{
    switch (job.kind)
    {
        case WildlifeShot: return trip.species;
        case HighMarker: return int(trip.marked);
        case FireRest: return int(trip.fireTime);
        case CampNight: return int(trip.campTime);
        case FindSupplies: return trip.finds;
        case VistaShot: return int(trip.shotHeight);
        default: return 0;
    }
}

static void CheckJobs(float x,float z)
{
    // 摄影和徒步都可能触发检查。试玩中只展示委托内容。
    if (multiplayer || run.trial || run.falling || run.jobsDone==4) { return; }
    // 直接取实际水面横断面。瀑顶与下方潭边不可互相触发。
    for (int i=0;i<4;i++)
    {
        if (trip.done[i]) { continue; }
        auto job=SceneJob(mountain,i);
        bool complete=JobProgress(job)>=job.target;
        // 只为尚未完成的到访委托查询水面，离开溪谷后不再每帧取地形高度。
        if (job.kind==VisitSite)
        {
            // 原瀑布判定 s>38 && s<46.7f 绑定旧山体，改用实际水位差。
            if (visits[mountain]==VisitArea::Dry) { complete=run.distance>=40; }
            else
            {
                WaterSection w=WaterAt(z);
                bool nearWater=w.width>0 && fabsf(x-w.x)<w.width+4.5f && fabsf(run.footY-w.level)<4 &&
                               fabsf(Height(x,z)-run.footY)<.1f;
                complete=nearWater && (visits[mountain]==VisitArea::Shore || AtWaterLandmark(z,w));
            }
        }
        if (!complete) { continue; }
        // 本局只发一次。结算、打开手记和读图鉴都不会再次发放。
        trip.done[i]=true;
        run.jobsDone++;
        // 旧版每次发放 job.reward。先计算首笔奖励，再写入历史，重试仍须重新完成。
        bool first=!(research[mountain].jobs&(1<<i));
        trip.paid[i]=JobPay(mountain,i);
        research[mountain].jobs|=1<<i;
        run.jobGold+=trip.paid[i];
        coins+=trip.paid[i];
        if (SaveProgress()) { FieldMessage(TextFormat("%s    %s    +%d 金币",first?"首次完成":"委托完成",job.title,trip.paid[i])); }
        else { FieldMessage("委托完成，奖励仅本次有效，请检查存档目录"); }
        if (trip.tracked==i)
        {
            trip.tracked=0;
            while (trip.tracked<4 && trip.done[trip.tracked]) { trip.tracked++; }
        }
    }
}

// 露营沿用休息和生火。检查帐篷四角，在玩家侧前方的干地搭建，不改动山道或碰撞表。
void ToggleCamp(float x,float z,Vector3 forward)
{
    if (run.camping) { run.camping=false; run.resting=false; return; }
    if (InWater(x,z) && fabsf(Height(x,z)-run.footY)<.1f) { NotifyClimb("离开水面再搭帐篷"); return; }
    Vector3 right{-forward.z,0,forward.x};
    for (float side:{1.f,-1.f})
    {
        Vector3 p=Vector3{x,0,z}+forward*1.65f+right*(1.85f*side);
        p.y=LayerHeight(p.x,p.z,run.footY);
        if (fabsf(p.y-run.footY)>1.05f) { continue; }
        bool clear=true;
        for (float dx:{-.79f,0.f,.79f})
        {
            for (float dz:{-1.f,0.f,1.f})
            {
                Vector3 v=p+right*dx+forward*dz;
                v.y=LayerHeight(v.x,v.z,p.y);
                if (InTrialArea(v.x,v.z) || fabsf(v.y-p.y)>.54f || !CanWalk(v.x,v.z,v.y) ||
                    (InWater(v.x,v.z) && fabsf(Height(v.x,v.z)-v.y)<.1f) || !MeshClear(v.x,v.z,v.y,.23f,1.45f) ||
                    (run.fuel>0 && Vector3Distance(v,run.fire)<.62f)) { clear=false; }
            }
        }
        if (!clear) { continue; }
        trip.tent=p; trip.across=right;
        run.camping=true; run.resting=true;
        NotifyClimb(TextFormat("已扎营，按 %s 收起帐篷",Shortcut(ActCamp)));
        return;
    }
    NotifyClimb("前方太陡或有障碍，换个方向扎营");
}

void DrawTent(float daylight,int& triangles)
{
    if (!run.camping) { return; }
    Vector3 p=trip.tent,r=trip.across,f{r.z,0,-r.x};
    Vector3 extent{1.6f,1.6f,1.6f};
    triangles+=12;
    if (!InFrustum({p-extent,p+extent})) { return; }
    // 同一批三角形画双面篷布，门帘朝向玩家。
    auto face=[&](Vector3 a,Vector3 b,Vector3 c,Color color)
    {
        Color tint=ColorBrightness(color,-.57f*(1-daylight));
        DrawTriangle3D(a,b,c,tint);
        DrawTriangle3D(c,b,a,tint);
    };
    Vector3 front=p-f,back=p+f;
    Vector3 a=front+Vector3{0,1.22f,0},b=back+Vector3{0,1.22f,0};
    Vector3 base[4];
    for (int i=0;i<4;i++)
    {
        Vector3 v=(i<2?front:back)+r*(i%2?.79f:-.79f);
        v.y=LayerHeight(v.x,v.z,p.y)-.08f;
        base[i]=v;
    }
    for (int i=0;i<2;i++)
    {
        Color fabric=i?Color{193,101,40,255}:Color{230,148,62,255};
        face(a,b,base[i],fabric); face(b,base[i+2],base[i],fabric);
    }
    face(a,base[0],base[1],{50,62,61,255});
    face(b,base[2],base[3],{164,87,42,255});
}

static bool ByRock(float x,float z)
{
    // 碰撞表前段是真实散石，后段是建筑和树。只在完成搜寻时查一次。
    for (size_t i=0;i<mapRockCount;i++)
    {
        auto& rock=rocks[i];
        if (hypotf(x-rock.x,z-rock.z)<rock.r+4 && fabsf(rock.base-run.footY)<4) { return true; }
    }
    return false;
}

bool CanCollect(int i)
{
    return run.items[i]<limit[i] && Weight(run.items)+kg[i]<=10.001f;
}

static void CollectSupply(int i)
{
    // 拾取与委托分别提示，避免同一帧完成委托盖住实际获得的物资。
    static char found[96];
    if (!CanCollect(i))
    {
        if (run.trial) { NotifyClimb("背包已满，试玩不折算金币"); return; }
        coins+=2;
        NotifyClimb("携带量已满，带回 2 枚金币");
    }
    else
    {
        if (!run.items[i]) { run.equipped[i]=true; }
        run.items[i]++;
        if (!run.trial) { pack[i]++; }
        std::snprintf(found,sizeof(found),"找到 %s x1    +%.2f kg",supplies[i],kg[i]);
        NotifyClimb(found);
    }
    if (!run.trial && !SaveProgress()) { NotifyClimb("拾取记录仅本次有效，请检查存档目录"); }
}

static void SearchSpot(float x,float z)
{
    trip.spots.push_back({x,z});
    bool shore=InWater(x,z,4);
    bool stone=mountain==2 && (!rockSitesAvailable || ByRock(x,z));
    bool meadow=run.alt<profiles[mountain].woods*routes[mountain].peak;
    if (!run.trial && ((mountain==1 && meadow) || (mountain==2 && stone) || (mountain==4 && run.alt>=2700))) { trip.finds++; }
    // 沿水可找引火物，林下更常找到食物，高处以暖饮为主。
    int supply=shore?2:meadow?0:1;
    if (GetRandomValue(0,3)==0) { supply=GetRandomValue(0,2); }
    CollectSupply(supply);
    if (run.trial) { return; }
    if (mountain==2 && !stone) { FieldMessage("靠近岩石搜寻才计入委托"); }
    if (mountain==1 && !meadow) { FieldMessage("林线下的搜寻才计入委托"); }
}

void UpdateField(float x,float z,float moved,float dt,bool locked,Vector3 forward)
{
    trip.messageTime=fmaxf(0,trip.messageTime-dt);
    trip.flash=fmaxf(0,trip.flash-dt);
    if (run.falling) { run.camping=run.resting=false; trip.camera=false; }
    // 联机不触发单机搜寻、奇遇和委托，摄影快门与消息倒计时仍正常刷新。
    if (multiplayer) { return; }
    trip.fireTime=!run.trial && run.resting && run.warm?trip.fireTime+dt:0;
    trip.campTime=!run.trial && run.camping && (mountain!=4 || run.alt>=3200)?trip.campTime+dt:0;
    bool available=locked && !run.falling && !run.resting && !trip.camera;
    // 奇遇按实际徒步距离出现，传送不刷事件。路过可以不理会。
    if (trip.event>=0 && hypotf(x-trip.eventPlace.x,z-trip.eventPlace.z)>12) { trip.event=-1; }
    if (available && moved>0 && trip.event<0 && run.distance>=trip.nextEvent && trip.search==0)
    {
        // 只在视线前方有落脚点时出现实物，绕过水面、陡坡和树石。
        Vector3 spot=Vector3{x,0,z}+forward*9.f+Vector3{-forward.z,0,forward.x}*.75f,slope;
        if (FloorAt(spot.x,spot.z,run.footY+6,spot.y,slope) && !InTrialArea(spot.x,spot.z) &&
            !NearTrialSign(spot.x,spot.z) && CanWalk(spot.x,spot.z,spot.y) && !InWater(spot.x,spot.z,.45f) &&
            Vector3LengthSqr(slope)<.29f && fabsf(spot.y-run.footY)<6 && MeshClear(spot.x,spot.z,spot.y))
        {
            int event=GetRandomValue(0,2);
            if (event==trip.lastEvent) { event=(event+1)%3; }
            trip.event=trip.lastEvent=event;
            trip.eventPlace=spot;
            trip.nextEvent=run.distance+GetRandomValue(63,105);
        }
        else { trip.nextEvent=run.distance+2; }
    }
    trip.atEvent=trip.event>=0 && hypotf(x-trip.eventPlace.x,z-trip.eventPlace.z)<4 &&
        fabsf(run.footY-trip.eventPlace.y)<2;
    if (!available || trip.atEvent || NearTrialSign(x,z) || moved>.0001f || !Held(ActUse)) { trip.search=0; }
    else
    {
        if (trip.search==0)
        {
            bool searched=false;
            for (Vector2 p:trip.spots)
            {
                if (hypotf(p.x-x,p.y-z)<14) { searched=true; break; }
            }
            if (searched || hypotf(x,startZ-z)<10 || hypotf(x,CampZ()-z)<8 || InWater(x,z))
            {
                if (Pressed(ActUse)) { NotifyClimb(searched?"此处已搜过，换个地方":"请在营地外的干地搜寻"); }
                CheckJobs(x,z);
                return;
            }
        }
        trip.search+=dt;
        if (trip.search>=2) { SearchSpot(x,z); trip.search=0; }
    }
    CheckJobs(x,z);
}

void DrawFind(float daylight,int& triangles)
{
    if (trip.event<0) { return; }
    Vector3 p=trip.eventPlace,extent{.55f,.85f,.55f};
    triangles+=60;
    if (!InFrustum({p-extent,p+extent})) { return; }
    // 补给箱、背包和信袋共用扣带，形状与帆布色区分。
    const Color fabric[]={{84,109,77,255},{184,79,37,255},{156,120,75,255}};
    float h=trip.event==0?.38f:trip.event==1?.61f:.31f;
    float w=trip.event==0?.78f:trip.event==1?.46f:.57f;
    float shade=-.59f*(1-daylight);
    Color strap=ColorBrightness({57,48,40,255},shade);
    DrawCube(p+Vector3{0,h*.4f,0},w,h,.38f,ColorBrightness(fabric[trip.event],shade));
    for (float side:{-1.f,1.f}) { DrawCube(p+Vector3{side*w*.31f,h*.4f,0},.049f,h+.015f,.396f,strap); }
    DrawCube(p+Vector3{0,h*.9f+.03f,0},w*.32f,.067f,.065f,strap);
    DrawCube(p+Vector3{0,h*.56f,0},w*.3f,.073f,.41f,ColorBrightness(gold,shade));
}

// 只有主动按 X 才停下来调查。放弃奇遇不扣资源，体力不足时也可安全离开。
const char* encounterNames[]={"封住的补给箱","遗落的登山包","巡护员的信袋"};
const char* encounterStory[]={
    "石缝里卡着一只补给箱，撬开箱盖要花点力气。",
    "一只旧背包挂在坡边。用力拉回它，或只取下外袋的食物。",
    "信袋里有一张求助条。留下些口粮，巡护站会支付报酬。"
};
void ResolveEncounter(int option)
{
    // 保留奇遇和临时生存补给，金币交易只允许正式攀登。
    if (run.trial && option==0 && trip.event!=0) { return; }
    if (option==0)
    {
        if (trip.event==0) { run.energy-=8; CollectSupply(2); }
        if (trip.event==1) { run.energy-=12; coins+=8; FieldMessage("找回登山包    +8 金币"); }
        if (trip.event==2)
        {
            run.items[0]--; pack[0]--; coins+=10;
            FieldMessage("留下口粮    +10 金币");
        }
        if (trip.event!=0 && !SaveProgress()) { FieldMessage("奇遇记录仅本次有效"); }
    }
    else if (option==1)
    {
        if (trip.event==0) { CollectSupply(1); run.energy-=4; }
        if (trip.event==1) { CollectSupply(0); }
        if (trip.event==2) { run.temp=fminf(37,run.temp+.5f); FieldMessage("在巡护点避风    体温回升"); }
    }
    trip.event=-1;
    trip.atEvent=false;
}

const char* subjects[topicCount]={
    "赤松鼠","野兔","旱獭","赤狐","岩羊幼崽","山鸟","蜥蜴","蝴蝶","林蛙","山蛇","白鹭","鹿","狼",
    "雾杉峰","银脊山","星落峰","沉月岭","天穹峰"
};
int albumTopic=-1;
static std::future<bool> photoWrite;
struct PhotoThumbnail
{
    int width=0,height=0;
    std::vector<Color> pixels;
};
static std::future<PhotoThumbnail> thumbnailJob;

// 仅在备用路径执行。直接采样读回的 RGBA 原图，不复制整张大图，不修改 PNG 的像素。
static PhotoThumbnail MakePhotoThumbnail(Image shot)
{
    PhotoThumbnail thumb;
    float scale=std::min(.5f,640.f/std::max(shot.width,shot.height));
    thumb.width=std::max(1,int(roundf(shot.width*scale)));
    thumb.height=std::max(1,int(roundf(shot.height*scale)));
    thumb.pixels.resize(thumb.width*thumb.height);
    const auto* pixels=static_cast<const Color*>(shot.data);
    for (int y=0;y<thumb.height;++y)
    {
        int sy=(2*y+1)*shot.height/(2*thumb.height);
        const auto* row=pixels+sy*shot.width;
        const auto* above=pixels+std::max(0,sy-1)*shot.width;
        for (int x=0;x<thumb.width;++x)
        {
            int sx=(2*x+1)*shot.width/(2*thumb.width),left=std::max(0,sx-1);
            Color a=row[left],b=row[sx],c=above[left],d=above[sx];
            thumb.pixels[y*thumb.width+x]={
                static_cast<unsigned char>((a.r+b.r+c.r+d.r)/4),
                static_cast<unsigned char>((a.g+b.g+c.g+d.g)/4),
                static_cast<unsigned char>((a.b+b.b+c.b+d.b)/4),255};
        }
    }
    return thumb;
}

// 只在渲染线程上传小图，优先复用上一张的纹理。PNG 压缩仍可在后台继续。
bool UpdatePhotoThumbnail(Texture2D& texture)
{
    if (!thumbnailJob.valid()) { return IsTextureValid(texture); }
    if (thumbnailJob.wait_for(std::chrono::seconds(0))!=std::future_status::ready) { return false; }
    auto thumb=thumbnailJob.get();
    if (IsTextureValid(texture) && texture.width==thumb.width && texture.height==thumb.height)
    {
        UpdateTexture(texture,thumb.pixels.data());
    }
    else
    {
        if (texture.id) { UnloadTexture(texture); }
        texture=LoadTextureFromImage({thumb.pixels.data(),thumb.width,thumb.height,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8});
        if (IsTextureValid(texture)) { SetTextureFilter(texture,TEXTURE_FILTER_BILINEAR); }
    }
    return IsTextureValid(texture);
}
// 同时最多一张在写。工作线程不接触金币、存档或界面。
static int pendingTopic=-1,pendingMountain=-1,photoJobGold=0;
const char* PhotoFolder()
{
    static const std::string online=std::string(photoDirectory)+"/Multiplayer";
    return multiplayer?online.c_str():photoDirectory;
}

bool PhotoReady(bool wait)
{
    // 试玩没有写盘任务，退出时也要回收其备用缩图。正常拍摄期间只轮询，不阻塞。
    if (thumbnailJob.valid())
    {
        if (wait) { thumbnailJob.wait(); thumbnailJob={}; }
        else if (thumbnailJob.wait_for(std::chrono::seconds(0))!=std::future_status::ready) { return false; }
    }
    if (!photoWrite.valid()) { return true; }
    if (!wait && photoWrite.wait_for(std::chrono::seconds(0))!=std::future_status::ready) { return false; }
    if (!photoWrite.get()) { FieldMessage("照片保存失败，请检查目录写入权限"); return true; }
    if (multiplayer) { return true; }
    int reward=PhotoPay(pendingMountain,pendingTopic);
    if (reward>0 && !run.trial)
    {
        research[pendingMountain].photos|=1<<pendingTopic;
        coins+=reward;
        if (!SaveProgress()) { FieldMessage("图鉴奖励仅本次有效，请检查存档目录"); }
        else if (photoJobGold>0)
        {
            FieldMessage(TextFormat("委托 +%d    首次收录 %s +%d 金币",photoJobGold,subjects[pendingTopic],reward));
        }
        else { FieldMessage(TextFormat("首次收录    %s    +%d 金币",subjects[pendingTopic],reward)); }
    }
    return true;
}

bool Photograph(float x,float z,std::vector<PhotoTag> tags,Image shot)
{
    // rlDrawRenderBatchActive(); // 提交绘制和读屏移至两种机位共用的 FinishShot。
    // 试玩保留取景、变焦、快门和物种识别，不写相册或收集进度。
    if (run.trial)
    {
        if (trip.printFromImage && !IsImageValid(shot)) { FieldMessage("未能读取照片"); return false; }
        if (IsImageValid(shot))
        {
            thumbnailJob=std::async(std::launch::async,[shot]()
            {
                auto thumb=MakePhotoThumbnail(shot);
                UnloadImage(shot);
                return thumb;
            });
        }
        int topic=picturedAnimal<0?landscapeTopic+mountain:picturedAnimal==WildMammal?mountain:4+picturedAnimal;
        // trip.flash=.15f; uiClick.store(true); // 改为两种机位共用的快门反馈。
        FieldMessage(TextFormat("取景    %s    /    试玩照片不保存",subjects[topic]));
        return true;
    }
    // Image shot=LoadImageFromScreen(); // 复用唯一一次读回，避免在快门帧再次等待 GPU。
    if (SummitExposing())
    {
        // 在编码线程转换原图前生成备用预览，避免快门帧额外复制整张高分辨率图像。
        std::packaged_task<void()> preview;
        if (trip.printFromImage && IsImageValid(shot))
        {
            std::packaged_task<PhotoThumbnail()> thumb([shot]{ return MakePhotoThumbnail(shot); });
            thumbnailJob=thumb.get_future();
            preview=std::packaged_task<void()>(std::move(thumb));
        }
        if (SubmitSummitPhoto(shot,tags,std::move(preview))) { return true; }
        thumbnailJob={};
        return false;
    }
    if (!IsImageValid(shot)) { FieldMessage("未能读取照片"); return false; }
    int topic=landscapeTopic+mountain;
    if (picturedAnimal>=0)
    {
        topic=picturedAnimal==WildMammal?mountain:4+picturedAnimal;
        int bit=1<<picturedAnimal;
        if (!(trip.seen&bit)) { trip.seen|=bit; trip.species++; }
    }
    albumTopic=topic;
    trip.shotHeight=fmaxf(trip.shotHeight,run.alt);
    // trip.flash=.15f; uiClick.store(true); // 成功取到图像后统一触发机械快门声。
    FieldMessage(TextFormat(multiplayer?"拍摄    %s    /    %s 查看相册":"拍摄    %s    /    %s 查看图鉴",subjects[topic],Shortcut(ActJournal)));
    pendingTopic=topic;
    pendingMountain=mountain;
    int before=run.jobGold;
    CheckJobs(x,z);
    photoJobGold=run.jobGold-before;
    // 只让工作线程处理已读回的 CPU 图像，压缩和写盘不占用渲染线程。
    auto stamp=std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    // 旧版用 SNOW_SAVE("FieldJournal/")，正式版照片和存档现已分目录。
    // 同机多开时，同房机位号唯一，防止同一毫秒的照片、临时文件与身份记录相互覆盖。
    std::string suffix=multiplayer?"_p"+std::to_string(OnlineSpawnSlot()+1):"";
    std::string path=std::string(PhotoFolder())+"/"+std::to_string(stamp)+"_"+std::to_string(topic)+"_"+std::to_string(mountain)+suffix+".png";
    // 备用缩图和 PNG 共用同一份像素及工作线程。先交付缩图，再编码 PNG。
    std::packaged_task<PhotoThumbnail()> thumbnail;
    if (trip.printFromImage)
    {
        thumbnail=std::packaged_task<PhotoThumbnail()>([shot]{ return MakePhotoThumbnail(shot); });
        thumbnailJob=thumbnail.get_future();
    }
    photoWrite=std::async(std::launch::async,[shot,path,tags=std::move(tags),thumbnail=std::move(thumbnail)]() mutable
    {
        if (thumbnail.valid()) { thumbnail(); }
        std::error_code error;
        // std::filesystem::create_directories(SNOW_SAVE("FieldJournal"),error);
        std::filesystem::create_directories(std::filesystem::path(path).parent_path(),error);
        int size=0;
        auto bytes=ExportImageToMemory(shot,".png",&size);
        UnloadImage(shot);
        if (!bytes || size<=0) { MemFree(bytes); return false; }
        std::ofstream file(path+".tmp",std::ios::binary);
        file.write(reinterpret_cast<const char*>(bytes),size);
        file.close();
        MemFree(bytes);
        if (file.fail()) { return false; }
        std::filesystem::rename(path+".tmp",path,error);
        return !error && SavePhotoTags(path,tags);
    });
    return true;
}
