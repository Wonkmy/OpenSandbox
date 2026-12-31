#include "FieldCamp.h"
#include "Climb.h"
#include "ClimbSession.h"
#include "Expedition.h"
#include "MountainMesh.h"
#include "Multiplayer.h"
#include "SceneBatch.h"
#include "Settings.h"
#include "Summit.h"
#include "SnowNet/RoomClient.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>

using namespace snow::net;
FieldCampState fieldCamp;

// 不重烘山体或挪走原有树石。沿山腰搜索可容纳木屋、门廊及下坡缓台的开阔地。
static std::vector<ShelterSite> FindSites()
{
    // 原来只取最低分的一处。保留地形检查，在两个海拔段各留几处互不重叠的候选地。
    struct Candidate { ShelterSite site; float cost; };
    std::vector<ShelterSite> sites;
    const float length=profiles[mountain].length;
    unsigned counts[2]{};
    for (int pass=0;pass<2;++pass)
    {
        std::vector<Candidate> candidates;
        const float spread=pass?155.f:56.f;
        for (float s=length*.065f;s<length*(pass?.78f:.65f);s+=pass?3.f:4.f)
        for (float offset=-spread;offset<=spread;offset+=pass?3.f:4.f)
        {
            float z=startZ-s,x=Trail(z)+offset;
            if (NearBuilding(x,z,8) || hypotf(x-summitPoint.x,z-summitPoint.z)<19 ||
                !ClearFootprint(x,z,hutX+.95f,hutZ+.85f) ||
                !ClearFootprint(x,z+hutZ+3.3f,doorWidth+.4f,3.6f)) { continue; }
            float mid=Height(x,z);
            float altitude=AltitudeAt(x,z,mid);
            bool foot=altitude<.26f;
            if (mid<=baseElevation+.5f || altitude>.67f || counts[foot]>=maxSites/2 || InWater(x,z,.6f)) { continue; }
            // 先看四角和门口的高差。排好次序后才逐米检查，已凑齐的海拔段直接跳过。
            float cost=fabsf(offset)*.038f+fabsf(altitude-(foot?.13f:.46f))*11.f;
            float low=mid,high=mid;
            for (float px:{x-hutX,x+hutX})
            for (float pz:{z-hutZ,z+hutZ})
            {
                float y=Height(px,pz);
                low=fminf(low,y); high=fmaxf(high,y);
            }
            float end=Height(x,z+hutZ+rampLength);
            if (high-low>(pass?6.5f:3.8f) || high+.32f-end>rampLength*1.08f) { continue; }
            cost+=high-low+fabsf(end-high-.32f)*.75f;
            candidates.push_back({{x,mid,z,foot},cost});
        }
        std::sort(candidates.begin(),candidates.end(),[](const Candidate& a,const Candidate& b){ return a.cost<b.cost; });
        for (const auto& choice:candidates)
        {
            const auto& p=choice.site;
            if (counts[p.low]>=maxSites/2 || std::any_of(sites.begin(),sites.end(),[&](const ShelterSite& other)
                { return hypotf(p.x-other.x,p.z-other.z)<23.f; })) { continue; }
            float x=p.x,z=p.z,mid=p.y;
            float low=mid,high=mid;
            bool valid=true;
            for (int j=-4;j<=4 && valid;++j)
            for (int i=-5;i<=5;++i)
            {
                float px=x+i*hutX/5,pz=z+j*hutZ/4;
                float y=Height(px,pz);
                low=fminf(low,y); high=fmaxf(high,y);
                if (low<-50 || high-low>(pass?6.5f:3.8f) || InWater(px,pz,.5f)) { valid=false; break; }
            }
            if (!valid) { continue; }
            float floor=high+.32f;
            float end=Height(x,z+hutZ+rampLength);
            float approach=Height(x,z+hutZ+rampLength+1.2f);
            if (fabsf(end-floor)>rampLength*1.08f || fabsf(approach-end)>1.25f ||
                InWater(x,z+hutZ+rampLength+1.2f,.75f)) { continue; }
            for (int j=0;j<=10 && valid;++j)
            for (int i=-1;i<=1;++i)
            {
                float px=x+i*1.2f,pz=z+hutZ+j*.5f;
                float y=Height(px,pz);
                if (y<-50 || InWater(px,pz,.5f) || y>Lerp(floor,end,j*.1f)+.26f ||
                    (j==10 && end-y>.34f)) { valid=false; break; }
            }
            if (!valid || !MeshClear(x,z,floor,.35f,5.8f)) { continue; }
            sites.push_back({x,floor,z,p.low});
            ++counts[p.low];
        }
        if (counts[0]>=2 && counts[1]>=2) { break; }
    }
    return sites;
}

void ClearFieldCamp()
{
    UnloadLodgeArt();
    if (fieldCamp.glow.id) { UnloadTexture(fieldCamp.glow); }
    fieldCamp={};
}

void StartFieldCamp()
{
    ClearFieldCamp();
    auto& c=OnlineClient();
    LoadLodgeArt(mountain);
    // 只有房间还没选址时才扫描。后来加入、重连都沿用服务器已经确定的坐标。
    if (!c.Huts()[0].placed)
    {
        fieldCamp.sites=FindSites();
        if (fieldCamp.sites.size()<2) { TraceLog(LOG_WARNING,"Too few separate shelter sites on mountain %d",mountain); }
        c.SendSites(fieldCamp.sites);
        fieldCamp.nextSite=GetTime()+2;
    }
    Image glow=GenImageGradientRadial(64,64,0.f,WHITE,{255,255,255,0});
    fieldCamp.glow=LoadTextureFromImage(glow);
    UnloadImage(glow);
    SetTextureFilter(fieldCamp.glow,TEXTURE_FILTER_BILINEAR);
}

// 查询点可能来自队友、动物或异地标记，不能只用本机玩家选中的那座。
static int ClosestLodge(float x,float z)
{
    const auto& a=fieldCamp.lodges[0].hut;
    const auto& b=fieldCamp.lodges[1].hut;
    if (!b.placed) { return 0; }
    return (x-b.x)*(x-b.x)+(z-b.z)*(z-b.z)<(x-a.x)*(x-a.x)+(z-a.z)*(z-a.z)?1:0;
}

bool UnderRoof(Vector3 p)
{
    const auto& h=fieldCamp.lodges[ClosestLodge(p.x,p.z)].hut;
    return h.placed && h.repair==100 && fabsf(p.x-h.x)<hutX && fabsf(p.z-h.z)<hutZ &&
           p.y>=h.y-.25f && p.y<h.y+3.8f;
}

bool ShelterBlocks(float x,float z,float feet)
{
    const auto& h=fieldCamp.lodges[ClosestLodge(x,z)].hut;
    if (!h.placed) { return false; }
    float dx=fabsf(x-h.x),dz=z-h.z;
    if (dx>hutX+.3f || (feet!=1e30f && (feet>h.y+5.5f || feet<h.y-8))) { return false; }
    if (dz>hutZ+.3f) { return h.repair==100 && dz<hutZ+1.42f && fabsf(dx-1.66f)<.34f; }
    if (dz<-hutZ-.3f) { return false; }
    if (h.repair<100 || dx>hutX-.32f || dz<-hutZ+.32f) { return true; }
    if (dz>hutZ-.32f && dx>doorWidth-.22f) { return true; }
    if ((dx>3.98f && fabsf(dz)<2.86f) || (dz<-3.12f && dx>1.4f)) { return true; } // 长凳和货架
    return dx<.78f && fabsf(dz+2.25f)<.76f && feet<h.y+1.42f;
}

// 在同一层的地面上叠加木地板和斜坡，洞穴里仍使用原地面。
float ShelterFloor(float x,float z,float ground)
{
    const auto& lodge=fieldCamp.lodges[ClosestLodge(x,z)];
    const auto& h=lodge.hut;
    if (!h.placed || ground<h.y-8 || ground>h.y+.45f) { return ground; }
    float dx=fabsf(x-h.x),dz=z-h.z;
    if (dx<hutX && fabsf(dz)<=hutZ && h.repair==100) { return h.y; }
    if (dx<=doorWidth && dz>hutZ && dz<hutZ+rampLength)
    {
        return fmaxf(ground,Lerp(h.y,lodge.rampEnd,(dz-hutZ)/rampLength));
    }
    return ground;
}

int TransferItem(int slot)
{
    constexpr int index[]={0,1,2,-1,3,5,4};
    return slot>=SlotFood && slot<=SlotGuide?index[slot]:-1;
}

void ConsumeOnline(int item)
{
    if (run.energy>=100 && (!item || run.temp>=37))
    {
        NotifyClimb(item?"体力和体温已满":"体力已满");
        return;
    }
    GroundItem p{};
    p.item=static_cast<std::uint8_t>(item);
    if (!OnlineClient().SendSupply(Supply::Consume,p)) { NotifyClimb("请稍后再试"); }
}

void UpdateFieldCamp(const ClimbSession& play)
{
    auto& c=OnlineClient();
    auto& f=fieldCamp;
    f.pickup=-1;
    f.stove=f.repair=f.nearHut=false;
    const double now=GetTime();
    bool relocated=false;
    for (size_t i=0;i<f.lodges.size();++i)
    {
        auto& lodge=f.lodges[i];
        const auto& h=c.Huts()[i];
        const auto& old=lodge.hut;
        if (old.placed!=h.placed || old.x!=h.x || old.z!=h.z || old.y!=h.y)
        {
            relocated|=old.placed && h.placed;
            lodge={};
            if (h.placed) { lodge.rampEnd=Height(h.x,h.z+hutZ+rampLength); }
            lodge.displayRepair=float(h.repair);
        }
        else if (h.endMs>old.endMs) { lodge.refuel=now; }
        lodge.hut=h;
        lodge.seconds=fmaxf(0.f,float(h.endMs*.001-c.WorldSeconds()));
        // 数值以回执为准，只有血条填充做短过渡。
        lodge.displayRepair=fminf(float(h.repair),lodge.displayRepair+GetFrameTime()*85);
    }
    if (relocated) { NotifyClimb("全员登顶，庇护所已换址"); }
    // 读图时如果断线，恢复连接后再上报选址。
    if (!c.Huts()[0].placed && now>=f.nextSite && c.Status()==snow::net::State::InRoom)
    {
        c.SendSites(f.sites);
        f.nextSite=now+2;
    }
    f.focus=ClosestLodge(play.x,play.z);
    run.sheltered=UnderRoof({play.x,run.footY,play.z});
    run.stoveWarm=run.sheltered && f.lodges[f.focus].seconds>0;
    // 服务端回执和重连名单都是当前库存。已穿的衣物或正在用的设备交给别人时立即停用。
    for (int i=0;i<6;++i)
    {
        int count=c.Items()[i];
        if (i<4 && (!count || !run.items[i])) { run.equipped[i]=count>0; }
        run.items[i]=count;
    }
    if (!run.items[3]) { run.coatOn=false; }
    if (!run.items[4]) { run.guiding=false; }
    if (!run.items[5]) { run.lampOn=false; }
    run.battery=run.items[5]?lampSeconds:0;
    run.fireUses=c.FireUses();
    for (const auto& event:c.TakeSupplies())
    {
        int item=event.point.item;
        switch (event.error)
        {
        case SupplyError::Gone: NotifyClimb("物资已被拾取或已消失"); continue;
        case SupplyError::Full: NotifyClimb(event.action==Supply::Drop?"地面物资已满":"背包中该物资已达上限"); continue;
        case SupplyError::Empty: NotifyClimb("没有剩余物资"); continue;
        case SupplyError::Finished: NotifyClimb("庇护所已修好"); continue;
        case SupplyError::Range: NotifyClimb("请靠近后重试"); continue;
        case SupplyError::Busy: NotifyClimb("请稍后再试"); continue;
        default: break;
        }
        if (event.action==Supply::Repair && event.point.id<f.lodges.size())
        {
            auto& lodge=f.lodges[event.point.id];
            if (fabsf(event.point.x-lodge.hut.x)>hutX+.5f || fabsf(event.point.z-lodge.hut.z)>hutZ+.5f) { continue; }
            lodge.impact=now;
            lodge.hitPoint={event.point.x,event.point.y,event.point.z};
        }
        if (event.action==Supply::Consume && !run.aid.down)
        {
            run.energy=fminf(100,run.energy+(item?18:32));
            if (item) { run.temp=fminf(37,run.temp+1.4f); }
            NotifyClimb(item?"喝下热饮，恢复体力和体温":"已补充能量");
        }
        if (event.action==Supply::Drop) { NotifyClimb(TextFormat("已丢出  %s x1",supplies[item])); }
        if (event.action==Supply::Take) { NotifyClimb(TextFormat("已拾取  %s x1",supplies[item])); }
    }
}

bool StoveTargeted() { return fieldCamp.stove; }
bool RepairTargeted() { return fieldCamp.repair; }

// 连续丢出时先看正前方，再向两侧错开。只在按下丢出键时查地形和遮挡。
static bool DropSpot(const ClimbSession& play,Vector3& result)
{
    const auto& c=OnlineClient();
    const double now=c.WorldSeconds()*1000;
    Vector3 right{-play.flat.z,0,play.flat.x};
    for (float reach:{1.48f,2.1f,.86f})
    for (float offset:{0.f,-.62f,.62f,-1.24f,1.24f})
    {
        Vector3 p=Vector3{play.x,0,play.z}+play.flat*reach+right*offset;
        p.y=ShelterFloor(p.x,p.z,LayerHeight(p.x,p.z,run.footY));
        if (fabsf(p.y-run.footY)>1.25f || !CanWalk(p.x,p.z,p.y) ||
            (InWater(p.x,p.z) && p.y<WaterAt(p.z).level)) { continue; }
        bool taken=std::any_of(c.Drops().begin(),c.Drops().end(),[&](const GroundItem& d)
        {
            return now-d.ms<dropLifeMs && Vector3DistanceSqr(p,{d.x,d.y,d.z})<.32f;
        });
        if (taken || !MeshClear(p.x,p.z,p.y,.17f,.6f) ||
            !ClearSight(play.camera.position,p+Vector3{0,.38f,0})) { continue; }
        result=p;
        return true;
    }
    return false;
}

void AimFieldCamp(const ClimbSession& play,bool controls)
{
    if (!controls || run.falling || !play.locked || !IsWindowFocused() || trip.camera ||
        trip.tripodActive || play.cameraLift>.05f || run.aid.nearby) { return; }
    auto& c=OnlineClient();
    auto& f=fieldCamp;
    const auto& hut=f.lodges[f.focus].hut;
    auto index=static_cast<std::uint32_t>(f.focus);
    Vector3 eye=play.camera.position;
    Ray ray{eye,Vector3Normalize(play.camera.target-eye)};
    Vector3 base{hut.x,hut.y,hut.z};
    if (hut.placed && Vector3DistanceSqr(base,eye)<18*18)
    {
        f.nearHut=true;
        if (hut.repair<100 && run.selectedSlot==SlotPick)
        {
            RayCollision hit=GetRayCollisionBox(ray,{base-Vector3{hutX,5,hutZ},base+Vector3{hutX,3.65f,hutZ}});
            f.repair=hit.hit && hit.distance<4.1f && ClearSight(eye,hit.point-ray.direction*.56f);
            if (f.repair && (Held(ActUseSlot) || run.usedSlot==SlotPick))
            {
                Vector3 at=hit.point+hit.normal*.29f;
                c.SendSupply(Supply::Repair,{at.x,at.y,at.z,index});
            }
            else if (run.usedSlot==SlotPick) { NotifyClimb("靠近并瞄准庇护所"); }
        }
        if (run.sheltered)
        {
            Vector3 center=base+Vector3{0,.68f,-2.25f};
            auto hit=GetRayCollisionBox(ray,{center-Vector3{.68f,.72f,.63f},center+Vector3{.68f,.8f,.63f}});
            f.stove=hit.hit && hit.distance<=2.9f;
            if (f.stove && (run.usedSlot==SlotWood || run.usedSlot==SlotFire))
            {
                if (!run.items[2]) { NotifyClimb("没有剩余生火包"); }
                else if (!run.equipped[2]) { NotifyClimb("请先在背包中携带生火包"); }
                else if (!c.SendSupply(Supply::Fuel,{hut.x,hut.y,hut.z,index})) { NotifyClimb("请稍后再试"); }
            }
        }
    }
    else if (run.usedSlot==SlotPick) { NotifyClimb("靠近并瞄准庇护所"); }

    if (Pressed(ActDrop))
    {
        int item=TransferItem(run.selectedSlot);
        if (item<0) { NotifyClimb("仅可丢出背包物资"); return; }
        if (!run.items[item]) { NotifyClimb("没有剩余物资"); return; }
        // 取前方实际落脚层，避免物资穿过洞顶、木墙或掉到悬崖下。
        Vector3 p{};
        if (!DropSpot(play,p))
        { NotifyClimb("请朝前方空地丢出物资"); return; }
        GroundItem request{p.x,p.y,p.z};
        request.groundY=LayerHeight(p.x,p.z,run.footY);
        request.item=static_cast<std::uint8_t>(item);
        if (!c.SendSupply(Supply::Drop,request)) { NotifyClimb("请稍后再试"); }
        return;
    }
    if (NearSummitBoard(play)) { return; } // 与纪念牌共用交互键，避免一次输入触发两项操作。
    const auto& drops=c.Drops();
    double now=c.WorldSeconds();
    float closest=100.f;
    for (int i=0;i<int(drops.size());++i)
    {
        const auto& p=drops[i];
        if (now*1000-p.ms<dropFlightMs) { continue; }
        Vector3 point{p.x,p.y+.38f,p.z};
        float distance=Vector3Distance(point,eye);
        if (distance>2.95f || fabsf(run.footY-p.y)>1.65f || now*1000-p.ms>=dropLifeMs) { continue; }
        // 靠近即可拾取。多件叠在附近时优先选正看着且背包还能放下的物资。
        float score=distance-Vector3DotProduct(ray.direction,Vector3Normalize(point-eye))*1.6f;
        if (run.items[p.item]>=limit[p.item]) { score+=6; }
        if (score<closest && ClearSight(eye,point)) { closest=score; f.pickup=i; }
    }
    if (f.pickup>=0 && Pressed(ActUse))
    {
        const auto& p=drops[f.pickup];
        if (run.items[p.item]>=limit[p.item]) { NotifyClimb("背包中该物资已达上限"); }
        else if (!c.SendSupply(Supply::Take,p)) { NotifyClimb("请稍后再试"); }
    }
}
