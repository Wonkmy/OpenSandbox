#include "Climb.h"
#include "Landscape.h"
#include "FieldCamp.h"
#include "Summit.h"
#include "Multiplayer.h"
#include "ResourcePack.h"
#include "MountainMesh.h"
#include "SceneBatch.h"
#include "Progression.h"
#include "Settings.h"
#include "Trial.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

const char* supplies[]={"能量棒","热饮","生火包","保暖衣","引导仪","头灯"};
const Mountain routes[]={
    {"雾杉峰",3500,"雾林缓坡"},{"银脊山",4650,"高山草甸"},{"星落峰",5820,"岩柱峡谷"},
    {"沉月岭",7210,"秋林冰湖"},{"天穹峰",8848,"冰川刃脊"}
};
const float kg[]={.45f,.7f,1.6f,2.4f,.8f,.35f};
const int limit[]={6,5,4,1,1,1};
// 取消独立仓库，购买、售出和使用均直接更新背包。
// static int owned[]={2,1,1,0,0,0};
int pack[]={2,1,1,0,0,0};
int coins=100;
int departureWeather=-1;

float Weight(const int* items)
{
    float total=0;
    for (int i=0;i<6;i++) { total+=kg[i]*items[i]; }
    return total;
}

ScreenState screen=Menu;
Climb run;

// 每局从上午九点出发，八分钟走完一天。暂停、背包和标记界面冻结游戏时间。
float GameHour()
{
    // 多人只看房间时钟，run.seconds 继续记录个人用时。
    if (multiplayer) { return float(std::fmod(9.+OnlineSeconds()*(24./480.),24.)); }
    return fmodf(9.f + run.seconds * (24.f / 480.f), 24.f);
}
float AirTemperature(float altitude,float cloud,float snow,float night)
{
    return Lerp(16.f-mountain,profiles[mountain].topTemp,altitude)-2*cloud-3*snow-7.f*night;
}
int bestTimes[5]={};
bool reached[5]={};
bool hasBestEnd[5]={};
bool recordSaved=true;

bool MountainUnlocked(int id)
{
    if (id<0 || id>=5) { return false; }
    if (multiplayer || id<2) { return true; }
    // 前两山可按任意顺序完成，第三山起依次检查前置最佳结局。
    for (int i=0;i<id;i++)
    {
        if (!hasBestEnd[i]) { return false; }
    }
    return true;
}

std::vector<Marker> marks[5];
std::vector<Marker>& CurrentMarks()
{
    // 试玩只能访问本次放置的标记，不能利用旧存档传送进限制区域。
    static std::vector<Marker> temporary;
    return (run.trial || multiplayer)?temporary:marks[mountain];
}
int markPage=0;

bool MarkerGround(const Marker& p,float& y)
{
    // 没有记录高度的旧标记落到露天表面。已记录楼层的标记禁止跳到洞顶。
    y=p.y==unknownMarkerY?Height(p.x,p.z):LayerHeight(p.x,p.z,p.y);
    if (multiplayer) { y=ShelterFloor(p.x,p.z,y); }
    if (y<-55 || (p.y!=unknownMarkerY && fabsf(y-p.y)>1.f)) { return false; }
    return CanWalk(p.x,p.z,y) && MeshClear(p.x,p.z,y);
}

float AltitudeAt(float x,float z,float footY)
{
    // float end=WorldZ(-106),base=Height(Trail(startZ),startZ); // 改模后统一使用本局实际高差。
    // 旧版 Height(x,z) 总取最上层，洞里也会获得山顶海拔。
    if (footY==unknownMarkerY) { footY=Height(x,z); }
    return Clamp((footY-baseElevation)/fmaxf(1.f,summitPoint.y-baseElevation),0,1);
}
float TravelCost(float x,float z,Marker p)
{
    // 远距离费用逐渐趋缓，满体力时仍能返回高海拔标记。
    float distance=hypotf(x-p.x,z-p.z);
    float alt=AltitudeAt(p.x,p.z,p.y)*routes[mountain].peak;
    float effort=(distance*.085f+alt*.004f+fabsf(alt-run.alt)*.003f)*(multiplayer?1.f:1+loadCost*Weight(run.items));
    return ceilf(5+90*effort/(80+effort));
}
bool SaveProgress()
{
    // 入场费在切换到试玩状态前结算，漫游期间禁止覆盖正式存档。
    if (run.trial || multiplayer) { return false; }
    // 先完成临时文件，再替换存档，避免交易写入失败丢掉原库存。
    // std::ofstream file("../../expedition.txt");
    std::ofstream file(SNOW_SAVE("expedition.tmp"));
    file.precision(9);
    // 标记使用新版宽山体坐标，旧存档读取时只迁移一次。
    // file<<"Wide2 "<<coins<<'\n';
    // file<<"Wide3 "<<coins<<'\n';
    // for (int i=0;i<6;i++) { file<<owned[i]<<' '<<pack[i]<<'\n'; }
    file<<"Wide4 "<<coins<<'\n';
    for (int count:pack) { file<<count<<' '; }
    file<<'\n';
    for (bool done:reached) { file<<int(done)<<' '; }
    file<<'\n';
    for (int i=0;i<5;i++)
    {
        for (Marker p:marks[i]) { file<<i<<' '<<p.x<<' '<<p.z<<' '<<p.yaw<<'\n'; }
    }
    // 追加独立记录，保持 Wide4 的金币、背包、登顶和标记布局不变。
    file<<"BestEnd";
    for (bool done:hasBestEnd) { file<<' '<<int(done); }
    file<<'\n';
    WriteProgression(file);
    // 追加高度段，不改变旧版标记、调查进度的读取顺序。
    file<<"MarkerY1";
    for (const auto& list:marks) { for (const Marker& p:list) { file<<' '<<p.y; } }
    file<<'\n';
    file.close();
    if (file.fail()) { return false; }
    std::error_code error;
    std::filesystem::rename(SNOW_SAVE("expedition.tmp"),SNOW_SAVE("expedition.txt"),error);
    return !error;
}
void LoadProgress()
{
    // 旧存档无法区分普通登顶和最佳结局，不能用最快用时推断。
    for (bool& done:hasBestEnd) { done=false; }
    for (int i=0;i<5;i++) { reached[i]=bestTimes[i]>0; }
    std::ifstream file(SNOW_SAVE("expedition.txt"));
    if (!file) { ReadProgression(file); return; }
    int balance,id;
    bool wide=file.peek()=='W',hasStock=false,oldWarehouse=false;
    if (wide)
    {
        std::string header;
        // 旧存档沿用金币、标记和登顶记录。
        // if (!(file>>header) || header!="Wide2") { return; }
        // if (!(file>>header) || (header!="Wide2" && header!="Wide3")) { return; }
        // hasStock=header=="Wide3";
        if (!(file>>header) || (header!="Wide2" && header!="Wide3" && header!="Wide4")) { return; }
        oldWarehouse=header=="Wide3";
        hasStock=oldWarehouse || header=="Wide4";
    }
    if (!(file>>balance) || balance<0 || balance>100000000) { return; }
    coins=balance;
    if (hasStock)
    {
        for (int i=0;i<6;i++)
        {
            int count,carried;
            /* 原仓库总数已含携带量，合并时只取总数，超限物资仍可售出。
            if (!(file>>count>>carried)) { return; }
            owned[i]=std::clamp(count,0,i<3?99:1);
            pack[i]=std::clamp(carried,0,std::min(owned[i],limit[i]));
            if (Weight(pack)>10.001f) { pack[i]=0; }
            */
            if (!(file>>count) || (oldWarehouse && !(file>>carried))) { return; }
            pack[i]=std::clamp(count,0,i<3?99:1);
        }
    }
    for (bool& done:reached)
    {
        int value;
        if (!(file>>value)) { return; }
        done=done || value==1;
    }
    Marker p;
    // while (file>>id>>p.x>>p.z>>p.yaw) // 旧格式在最后一个坐标结束。
    while (file>>std::ws && file.peek()!='B' && file>>id>>p.x>>p.z>>p.yaw)
    {
        if (id>=0 && id<5 && fabsf(p.x)<6000 && fabsf(p.z)<13000 && std::isfinite(p.yaw))
        {
            if (!wide) { p.x+=MassifOffset(id,p.z); }
            marks[id].push_back(p);
        }
    }
    std::string section;
    if (file>>section && section=="BestEnd")
    {
        for (int i=0;i<5;i++)
        {
            int value;
            if (!(file>>value)) { break; }
            hasBestEnd[i]=reached[i] && value==1;
        }
    }
    ReadProgression(file);
    if (file>>section && section=="MarkerY1")
    {
        for (auto& list:marks)
        {
            for (Marker& mark:list)
            {
                float y;
                if (!(file>>y) || !std::isfinite(y)) { return; }
                mark.y=y;
            }
        }
    }
}

// 最快登顶秒数和探险进度共用同一存档目录。
void LoadTimes()
{
    if (!FileExists(SNOW_SAVE("summits.txt"))) { return; }
    char* data=LoadFileText(SNOW_SAVE("summits.txt"));
    if (!data) { return; }
    std::sscanf(data,"%d %d %d %d %d",&bestTimes[0],&bestTimes[1],&bestTimes[2],&bestTimes[3],&bestTimes[4]);
    UnloadFileText(data);
    for (int& t:bestTimes) { if (t<0 || t>86400) { t=0; } }
}

void NotifyClimb(const char* text)
{
    // 原 run.notice=text 只适用于常量。动态键名使用的 TextFormat 缓冲会被下一帧覆盖。
    static char notice[256];
    std::snprintf(notice,sizeof(notice),"%s",text);
    run.notice=notice;
    run.noticeTime=2.4f;
}

// 先结算物资，使用热饮、食物或生火后，本帧就按新的状态与重量计算。
void PrepareClimb(float x,float z,float dt,Vector3 forward,float altitude,
                         float wind,float snow,Vector3 climate,float night)
{
    run.noticeTime=fmaxf(0,run.noticeTime-dt);
    // 只在实际开灯时耗电，暂停、背包和传送列表不会调用本段。
    // 原 Pressed(ActLamp) 与 Pressed(ActFood+i) 统一由本帧使用的格子触发。
    if (run.usedSlot==SlotLamp)
    {
        if (!run.items[5]) { NotifyClimb("未携带头灯"); }
        else if (run.battery<=0) { NotifyClimb("头灯电量已耗尽"); }
        else { run.lampOn=!run.lampOn; }
    }
    if (run.lampOn && !multiplayer)
    {
        float before=run.battery;
        run.battery=fmaxf(0,run.battery-dt);
        if (run.battery<=0)
        {
            run.lampOn=false;
            NotifyClimb("头灯电量已耗尽");
        }
        else if (before>30 && run.battery<=30) { NotifyClimb("头灯仅剩 30 秒电量"); }
    }
    bool use[4]={};
    for (int i=0;i<4;i++)
    {
        // if (run.usedSlot!=i) { continue; } // 添柴是联机操作，不额外占用背包格。
        if (run.usedSlot!=(i==3?SlotCoat:i) || (multiplayer && i==SlotFire)) { continue; }
        if (!run.items[i]) { NotifyClimb("没有剩余物资"); }
        else if (!run.equipped[i]) { NotifyClimb(TextFormat("按 %s 打开背包，选择携带",Shortcut(ActBag))); }
        else { use[i]=true; }
    }
    if (multiplayer && (use[0] || use[1]))
    {
        // 丢弃、拾取和食用共用同一份库存，在服务端确认后才恢复数值。
        ConsumeOnline(use[1]?1:0);
        use[0]=use[1]=false;
    }
    if (use[0]) { NotifyClimb(run.energy>=100?"体力已满":"已补充能量"); }
    /* 旧版联机热饮只补体力。新逻辑见 FieldCamp 的消耗回执。
    if (use[1] && multiplayer)
    {
        // 多人没有失温，热饮改为小份体力补给。
        NotifyClimb(run.energy>=100?"体力已满":"已补充能量");
        if (run.energy<100) { run.items[1]--; run.energy=fminf(100,run.energy+18); }
        use[1]=false;
    }
    */
    if (use[1]) { NotifyClimb(run.temp>=37?"体温已达上限":"喝下热饮，体温回升"); }
    if (use[3])
    {
        run.coatOn=!run.coatOn;
        NotifyClimb(run.coatOn?"已穿上保暖衣":"已脱下保暖衣");
    }
    if (use[0] && run.energy<100)
    {
        run.items[0]--; run.energy=fminf(100,run.energy+32);
    }
    if (use[1] && run.temp<37)
    {
        run.items[1]--; run.temp=fminf(37,run.temp+1.4f);
    }
    run.fuel=fmaxf(0,run.fuel-dt);
    bool nearby=hypotf(x-run.fire.x,z-run.fire.z)<3.5f && fabsf(run.footY-run.fire.y)<1.85f;
    if (use[2] && InTrialArea(x+forward.x*1.35f,z+forward.z*1.35f))
    {
        use[2]=false;
        NotifyClimb("请在围栏外生火");
    }
    // 旧版 multiplayer?"已生火，附近体力恢复加快" 在本地提前报成功。多人改由房间回执确认。
    if (use[2]) { NotifyClimb(nearby && run.fuel>0?"火堆仍在燃烧":"已生火，靠近火堆取暖"); }
    if (use[2] && (!nearby || run.fuel<=0))
    {
        run.items[2]--;
        run.fire=Vector3{x,0,z}+forward*1.35f;
        run.fire.y=LayerHeight(run.fire.x,run.fire.z,run.footY);
        if (fabsf(run.fire.y-run.footY)>1.f || !MeshClear(run.fire.x,run.fire.z,run.fire.y,.2f,.8f))
        {
            run.fire={x,run.footY,z};
        }
        run.fuel=24;
        nearby=true;
    }
    // 仅同步实际消耗，满体力或火堆尚未熄灭时不扣库存。
    bool consumed=false;
    for (int i=0;i<3;i++)
    {
        if (!multiplayer && !run.trial && run.items[i]<pack[i])
        {
            // owned[i]-=pack[i]-run.items[i]; // 现只扣一次背包数量。
            pack[i]=run.items[i];
            consumed=true;
        }
    }
    if (consumed && !SaveProgress()) { NotifyClimb("消耗记录未保存，请检查存档目录"); }
    // 联机在本帧移动前已根据房间内所有篝火判断取暖，单人继续使用个人火堆。
    if (!multiplayer) { run.warm=nearby && run.fuel>0; }
    // 背包升级只降低徒步惩罚，背包界面和传送仍按实际千克数计算。
    float weight=multiplayer?0.f:LoadPenalty(Weight(run.items));
    float tired=1-Smooth(0,40,run.energy);
    float chilled=1-Smooth(32,36,run.temp);
    float storm=Clamp(.55f*wind+.30f*snow+.15f*climate.y,0,1);
    // 原气温公式移到 AirTemperature，方便后台窗口同样刷新气温而不处理输入。
    run.air=AirTemperature(altitude,climate.x,snow,night);

    // 低体力、失温与风雪共同影响行进。限制叠加惩罚，仍能慢走到火堆。
    run.pace=fmaxf(.45f,(1-loadSlow*weight)*(1-.19f*tired-.21f*chilled)
        *(1-.22f*storm-.07f*climate.y));
    run.cost=(.53f+.06f*mountain+.15f*altitude)*(1+loadCost*weight)
        *(1+.20f*storm+.19f*chilled+.08f*tired);
    if (multiplayer)
    {
        // 保留多人无负重；失温和暴雪增加消耗，但不会新增独立的死亡条件。
        run.pace=1-.12f*tired;
        run.cost=.53f+.06f*mountain+.15f*altitude;
        float exposure=run.sheltered?0.f:run.blizzard;
        run.pace*=1-.15f*chilled-.10f*exposure;
        run.cost*=1+.23f*chilled+.18f*exposure;
        float cold=Smooth(8.f, -18.f,run.air);
        run.cooling=run.sheltered?0.f:(.014f*cold+.005f*night+.012f*storm+.115f*exposure)
                    *(run.coatOn?.62f:1.f);
    }
    // 原快跑瞬间切换且始终消耗 1.42 倍体力。速度与体力消耗同步过渡，松开方向键立即停步。
    // if (IsKeyDown(settings.keys[4])) { run.cost*=1.42f; }
    // 原先只查四个键。开图、体力和移动统一使用摇杆死区后的位移。
    if (run.resting || run.falling || Vector2LengthSqr(MoveInput())==0)
    {
        run.sprint=0;
    }
    else
    {
        float target=Held(ActSprint)?Smooth(5,20,run.energy):0.f;
        run.sprint+=Clamp(target-run.sprint,-9.f*dt,6.f*dt);
    }
    run.cost*=1+.42f*run.sprint;
    if (multiplayer)
    {
        // run.recovery=run.warm?8.f:5.f; // 有炉火的室内整间共享。
        run.recovery=run.stoveWarm?10.f:run.warm?8.f:5.f*(1-.34f*chilled)*(run.sheltered?1.f:1-.23f*run.blizzard);
        return;
    }

    // 行进可以产热，疲劳时产热减少。保暖衣减缓散热，火堆抵消露天休息的惩罚。
    // 夜间即使在较暖的山脚也会多散热，保暖衣与火堆仍有效。
    float cold=.001f+.00065f*fmaxf(0,10-run.air)+.009f*storm+.0035f*night;
    // 原本背包里有衣服就生效，改为实际穿着时生效。
    // run.cooling=cold*(run.items[3]?.62f:1.f)*(1+.20f*tired);
    // run.cooling=cold*(run.coatOn?.62f:1.f)*(1+.20f*tired); // 0 级仍为 38%。
    run.cooling=cold*(run.coatOn?1-CoatProtection()*.01f:1.f)*(1+.20f*tired);
    // 帐篷挡风但不发热，严寒中仍要留意体温。
    if (run.camping) { run.cooling*=.36f; }
    // 站立与主动休息共用体温、风雪和火堆修正，只区分基础恢复速度。
    float baseRecovery=run.resting?5.5f:1.5f;
    run.recovery=baseRecovery*(1-.28f*chilled)*(run.warm?1.18f:1-.18f*storm);
    if (run.camping) { run.recovery*=TentRecovery(); }
}

void UpdateClimb(float x,float z,float moved,float dt)
{
    if (!run.summitMs) { run.seconds+=dt; }
    run.distance+=moved;
    // float end=WorldZ(-106); // 峰顶可以向任意方向移动。
    // 短场景按主山脊的实际起伏换算游戏海拔，横向走动不重复累计高度。
    /* 旧海拔只取山路中心高度，离开山道后无法反映真实起伏。
    float base=Height(Trail(startZ),startZ);
    float rise=Height(Trail(end),end)-base;
    float ratio=Clamp((Height(Trail(z),z)-base)/rise,0,1);
    */
    float ratio=AltitudeAt(x,z,run.footY);
    int peak=routes[mountain].peak;
    run.alt=std::min(float(run.summitMs?peak:peak-1),ratio*peak);
    run.best=fmaxf(run.best,run.alt);
    int stage=ratio>.9f?3:ratio>profiles[mountain].snow?2:ratio>profiles[mountain].woods?1:0;
    if (stage>run.stage)
    {
        run.stage=stage;
        if (!multiplayer && run.noticeTime<=0) { NotifyClimb(stage==1?"越过林线，注意风力":stage==2?"进入雪线，留意体温":"最后一段，靠近橙色峰旗"); }
    }
    /* 旧版独立计算温度、固定恢复与每米消耗，改为共用本帧的攀登状态。
    float progress=Clamp((startZ-z)/(startZ-end),0,1);
    // 原先按路程直接扣体温。长路线改为按环境气温和风力计算，低处减缓失温。
    // float cold=(.009f+.021f*wind+.0035f*mountain+.013f*progress)*(run.items[3]?.62f:1.f);
    run.air=Lerp(16.f-mountain,profiles[mountain].topTemp,ratio);
    float cold=(.001f+.00077f*fmaxf(0,10-run.air)+.009f*wind)*(run.items[3]?.62f:1.f);
    if (run.resting)
    {
        run.energy=fminf(100,run.energy+dt*5.5f);
        cold*=3.6f;
    }
    else
    {
        // 负重和海拔提高每米的消耗，快跑额外耗费体力。
        float cost=(.53f+.06f*mountain+.15f*progress)*(1+.044f*Weight(run.items));
        run.energy=fmaxf(0,run.energy-moved*cost*(IsKeyDown(KEY_LEFT_SHIFT)?1.42f:1.f));
    }
    run.temp=Clamp(run.temp+dt*(run.warm?.26f:-cold),32,37);
    */
    // 原先仅主动休息恢复。现在以实际位移判断，原地转动视角也能恢复。
    // if (run.resting) { run.energy=fminf(100,run.energy+dt*run.recovery); }
    // 多人被落石击至零体力时先结算倒地，避免原地或火堆恢复把零点覆盖。
    if (!run.falling && (run.resting || moved==0) && (!multiplayer || run.energy>0)) { run.energy=fminf(100,run.energy+dt*run.recovery); }
    else
    {
        run.recovery=0;
        run.energy=fmaxf(0,run.energy-moved*run.cost);
    }
    // 以实际位移判断运动量，撞墙或只按住快跑键不会减少散热。
    float activity=Clamp(moved/fmaxf(.001f,dt*3),0,1);
    float loss=run.cooling*(run.resting?2.65f:1.12f-.32f*activity);
    if (!multiplayer) { run.temp=Clamp(run.temp+dt*(run.warm?.26f:-loss),32,37); }
    else
    {
        float heat=run.stoveWarm?.40f:run.warm?.26f:run.sheltered?0.f:run.air>8.f?.04f:0.f;
        run.temp=Clamp(run.temp+dt*(heat-loss),32.f,37.f);
    }
    if (multiplayer && run.summitMs)
    {
        // 继续消耗原有物资。疲劳仍减速，但不能再次倒地或触发失败结算。
        run.energy=fmaxf(1,run.energy);
        return;
    }
    if (run.drop>=6 || run.footY<-55) { run.falling=true; run.outcome="坠入山谷"; }
    // else if (run.energy<=0) { run.outcome="体力耗尽"; } // 同房首次耗尽时允许同伴救援。
    else if (run.energy<=0)
    {
        if (multiplayer && !run.falling && TryDown()) { return; }
        run.outcome="体力耗尽";
    }
    else if (!multiplayer && run.temp<=32) { run.outcome="严重失温"; }
    // 从任何方向靠近峰顶均可登顶，越过山背不能隔空触发。
    // else if (z<=end+1.4f && fabsf(x-Trail(end))<2.8f)
    else if (!run.falling && hypotf(x-summitPoint.x,z-summitPoint.z)<2.5f &&
             fabsf(run.footY-Height(x,z))<.1f && fabsf(run.footY-summitPoint.y)<4.f)
    {
        run.best=run.alt=float(peak);
        if (multiplayer) { ReachSummit(); return; }
        run.outcome="成功登顶";
        // if (run.trial || multiplayer) // 多人现在主动结束才进入结算。
        if (run.trial)
        {
            // 试玩与多人均不结算单机奖励、用时纪录或解锁。
            screen=Result;
            EnableCursor();
            return;
        }
        // coins+=summitReward; // 徒步全额，传送后按实际行进距离计算。
        run.summitGold=SummitPay(mountain);
        coins+=run.summitGold;
        reached[mountain]=true;
        // 同一局四项委托全部完成并登顶。使用标记传送仍只影响徒步计时。
        run.bestEnding=run.jobsDone==4;
        if (run.bestEnding && !hasBestEnd[mountain])
        {
            int next=mountain<2?2:mountain+1;
            hasBestEnd[mountain]=true;
            if (MountainUnlocked(next)) { run.unlockedMountain=next; }
        }
        recordSaved=SaveProgress();
        int seconds=int(ceilf(run.seconds));
        // 使用传送的挑战不参与徒步计时。
        if (!run.teleported && (!bestTimes[mountain] || seconds<bestTimes[mountain]))
        {
            bestTimes[mountain]=seconds;
            run.newBest=true;
            char times[96];
            std::snprintf(times,sizeof(times),"%d %d %d %d %d",bestTimes[0],bestTimes[1],bestTimes[2],bestTimes[3],bestTimes[4]);
            recordSaved=SaveFileText(SNOW_SAVE("summits.txt"),times) && recordSaved;
        }
    }
    if (run.outcome) { screen=Result; EnableCursor(); }
}

void DrawFire(float time,Vector3 p,float strength)
{
    // 原来只绘制 run.fuel>0 时的 run.fire。现在由调用处筛选仍在燃烧的火堆。
    // if (run.fuel<=0) { return; }
    // Vector3 p=run.fire;
    DrawCylinder(p,.34f,.39f,.14f,9,{63,39,24,255});
    for (int i=0;i<9;i++)
    {
        float h=(.38f+.16f*sinf(time*8+i*5))*strength;
        Vector3 b=p+Vector3{.21f*cosf(i*2.4f),.1f,.21f*sinf(i*2.4f)};
        DrawCylinderEx(b,b+Vector3{.09f,h,0},.145f,.008f,7,
            i%2?Color{255,127,32,255}:Color{255,211,99,255});
    }
}
