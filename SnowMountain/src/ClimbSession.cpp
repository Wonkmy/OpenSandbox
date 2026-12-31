#include "ClimbSession.h"
#include "Multiplayer.h"
#include "BaseShop.h"
#include "Biomes.h"
#include "Climb.h"
#include "Campfire.h"
#include "FieldCamp.h"
#include "SnowNet/RoomClient.h"
#include "Expedition.h"
#include "Gestures.h"
#include "Summit.h"
#include "JournalUI.h"
#include "MountainMap.h"
#include "MountainMesh.h"
#include "MountainScene.h"
#include "MountainUI.h"
#include "Progression.h"
#include "SceneBatch.h"
#include "Settings.h"
#include "Trial.h"
#include "Wildlife.h"
#include "Wind.h"
#include "raymath.h"
#include <algorithm>
#include <chrono>
#include <cmath>

void ClimbSession::Start(int choice)
{
    // if (!MountainUnlocked(choice)) { return; } // 只有补给站的单次确认能进入锁定的山。
    bool confirmed=trialRequest==choice;
    trialRequest=-1;
    if (choice<0 || choice>=5) { return; }
    bool trial=!MountainUnlocked(choice);
    if (trial && (!confirmed || screen!=Menu || coins<trialAreas[choice].price)) { return; }
    const bool retry=multiplayer && screen==Result;
    bool loaded=multiplayer?LoadOnlineMountain(world,choice):world.Load(choice);
    if (!loaded)
    {
        if (multiplayer)
        {
            HandleAction(ClimbAction::ReturnToMenu,choice);
            return;
        }
#ifdef SNOW_PACKED_TERRAIN
        // 发布数据异常时在扣票前退回补给站，避免使用其他山的碰撞或任务区域。
        world.Release();
        terrainLoadFailed=true;
        packing=true;
#else
        quitDemo=true;
#endif
        return;
    }
    run=Climb{};
    if (multiplayer) { StartSummit(); }
    camera.up={0,1,0};
    if (multiplayer && (retry || OnlineClient().RescueOf(OnlineClient().Self())))
    {
        OnlineClient().SendAssist(snow::net::Assist::Restart,OnlineClient().Self());
    }
    if (multiplayer) { run.fireUses=OnlineClient().FireUses(); }
    if (trial)
    {
        // 先加载，再将本次票价写入正式存档。写入失败不放行，也不扣金币。
        coins-=trialAreas[choice].price;
        if (!SaveProgress())
        {
            coins+=trialAreas[choice].price;
            world.Release();
            trialPaymentFailed=true;
            packing=true;
            return;
        }
        run.trial=true;
        CurrentMarks().clear();
        markPage=0;
    }
    // 新一局重新选择委托，照片、金币、标记和背包沿用本地记录。
    run.startCoins=multiplayer?0:coins;
    trip=FieldTrip{};
    hazard={};
    // 地形沿用固定种子。生成结束后才切换到本局的奇遇随机序列。
    SetRandomSeed(unsigned(std::chrono::steady_clock::now().time_since_epoch().count()));
    trip.nextEvent=float(GetRandomValue(35,55));
    restFade=0;
    mapStillTime=1;
    cameraLift=0;
    previewZoom=1;
    /* 原单件扣款改为两件合并结算，避免重复扣款。
    if (coins<guidePrice) { pack[4]=0; }
    if (pack[4])
    {
        coins-=guidePrice;
        if (SaveProgress()) { run.items[4]=1; }
        else { coins+=guidePrice; pack[4]=0; NotifyClimb("扣款失败，未携带引导仪"); }
    }
    */
    /* 基地交易已结清，出发与重试不再收费。
    int cost=GearCost();
    if (cost>coins) { pack[4]=pack[5]=0; cost=0; }
    if (cost>0)
    {
        coins-=cost;
        if (!SaveProgress())
        {
            coins+=cost;
            pack[4]=pack[5]=0;
            NotifyClimb("扣款失败，未携带付费装备");
        }
    }
    */
    // 同房重试沿用准备时的选择，消耗只发生在本次攀登的副本里。
    const int* loadout=multiplayer?onlinePack:pack;
    run.items[4]=loadout[4];
    run.items[5]=loadout[5];
    if (run.items[5]) { run.battery=multiplayer?lampSeconds:float(LampCapacity()); }
    for (int i=0;i<4;i++)
    {
        run.items[i]=loadout[i];
        run.equipped[i]=loadout[i]>0;
    }
    run.coatOn=run.equipped[3];
    z=startZ; x=Trail(z);
    // 营地被雕出洞口时，优先在附近可站立的地面出生，避免直接掉进竖井。
    float spawnY;
    if (!InWater(x,z) && MarkerGround({x,z,0},spawnY)) { run.footY=spawnY; }
    else
    {
        bool found=false;
        for (float r=.5f;r<=12 && !found;r+=.5f)
        {
            for (int i=0;i<24;i++)
            {
                float px=x+r*cosf(i*PI/12),pz=z+r*sinf(i*PI/12);
                if (InTrialArea(px,pz) || InWater(px,pz) || !MarkerGround({px,pz,0},spawnY)) { continue; }
                x=px; z=pz; run.footY=spawnY; found=true;
                break;
            }
        }
        if (!found) { run.footY=Height(x,z); TraceLog(LOG_WARNING,"No clear ground near base camp"); }
    }
    baseElevation=run.footY;
    if (multiplayer)
    {
        StartFieldCamp();
        // 以原营地为海拔基准。后加入的队友错开站位，避开水面、树石与悬崖。
        int slot=OnlineSpawnSlot();
        for (int i=0;slot>0 && i<8;i++)
        {
            int spot=slot-1+i;
            float px=x+(spot%3-1)*1.25f,pz=z+1.8f+(spot/3)*1.25f;
            // 扩容房间向营地四周展开，避免排成一条长队。
            if (spot>=6)
            {
                float angle=spot*2.4f,radius=1.2f*sqrtf(spot+7.f);
                px=x+cosf(angle)*radius; pz=z+sinf(angle)*radius;
            }
            if (!InWater(px,pz) && MarkerGround({px,pz,0,baseElevation},spawnY) && fabsf(spawnY-baseElevation)<.7f)
            {
                x=px; z=pz; run.footY=spawnY;
                break;
            }
        }
        ++segment;
        moving=false;
    }
    y=run.footY+eyeHeight;
    // 首次入山在试玩状态确定后读取；原山重试沿用刚探索的区域。
    if (screen==Menu) { BeginMapExploration(); }
    ExploreMap(x,z);
    floraTrail={x,z};
    ResetWildlife(time);
    // yaw=atan2f(Trail(z-8)-x,8); pitch=.06f;
    yaw=atan2f(Trail(z-8)-x,8); pitch=mountain==0?-.086f:.06f;
    // 出发时让岩柱、左岸秋林与右侧冰舌进入视野，之后方向完全由玩家控制。
    if (mountain==2) { pitch=.17f; }
    if (mountain==3) { yaw=-.19f; pitch=.015f; }
    if (mountain==4) { yaw=.14f; pitch=.16f; }
    // 旧版每局强制自动天气，现使用出发前的选择，重试也保持一致。
    // stride=cycle=0; manual=-1; climate=climates[0];
    stride=cycle=0; manual=multiplayer?-1:departureWeather;
    climate=climates[manual<0?0:manual];
    daylight=adapted=world.SunlightAt(x,z);
    hud=locked=true;
    // 淡入时先绘制实景，结束后才接受移动输入并开始计算体力。
    screen=world.entrance.id?Entering:Climbing;
    guide=false;
    // NotifyClimb("穿过木门，沿方向针前往橙色峰旗");
    if (run.trial) { NotifyClimb(TextFormat("靠近橙色围栏的路牌，按 %s 查看",Shortcut(ActUse))); }
    // else if (multiplayer) { NotifyClimb(TextFormat("已加入房间，按 %s 查看同房名单",Shortcut(ActBack))); }
    else if (multiplayer) { NotifyClimb(TextFormat("%s 同房名单    长按 %s 打开手势轮盘",Shortcut(ActBack),Shortcut(ActGesture))); }
    else if (!run.notice) { NotifyClimb(marks[mountain].empty()?TextFormat("%s 标记落脚点，避开陡崖",Shortcut(ActMark)):TextFormat("按 %s 查看本山标记并传送",Shortcut(ActTravel))); }
    DisableCursor();
}

void ClimbSession::Resume()
{
    // 用 Tab 释放鼠标后打开地图，收起时保持原状态。
    bool freeCursor=screen==RegionMap && !locked;
    screen=Climbing;
    if (freeCursor) { return; }
    locked=true;
    DisableCursor();
}

void ClimbSession::TravelTo(int index)
{
    Marker p=CurrentMarks()[index];
    if (InTrialArea(p.x,p.z)) { NotifyClimb("这里尚未开放"); return; }
    float cost=TravelCost(x,z,p);
    // 地形变化后，旧标记可能已落入深谷。保留记录，不让一次传送直接判负。
    float ground;
    if (run.energy>cost && MarkerGround(p,ground))
    {
        // 仅转移位置和朝向，不补给、不重置天气或本局计时。
        run.energy-=cost;
        run.teleported=true;
        run.sprint=0;
        run.resting=false;
        run.camping=false;
        trip.campTime=trip.fireTime=0;
        trip.tripodActive=false;
        // 单机原地点的灾害不跟随传送。联机仍从房间取落点，保留本次受击记录。
        if (!multiplayer) { hazard={}; }
        trip.event=-1;
        trip.atEvent=false;
        restFade=0;
        x=p.x; z=p.z; yaw=p.yaw; pitch=.06f;
        if (multiplayer) { ++segment; moving=false; }
        mapStillTime=0;
        ExploreMap(x,z);
        run.footY=ground;
        y=ground+eyeHeight;
        daylight=adapted=world.SunlightAt(x,z);
        NotifyClimb("已抵达标记位置");
    }
    else { NotifyClimb("无法抵达此处"); }
}

// 先处理窗口与弹窗，再决定本帧是否推进时间。
void ClimbSession::HandleScreens()
{
    // 遥控时保持无界面，T 收架后再打开背包等面板。Esc 仍可收架并暂停。
    if (screen==Climbing && trip.tripodActive && !Pressed(ActBack) && !Pressed(ActPause)) { return; }
    // 防止切出窗口、误按重开或返回键时直接损失进度。
    if (screen==Climbing && trip.camera && Pressed(ActBack) && IsWindowFocused())
    {
        trip.camera=false;
    }
    // 原 IsKeyPressed(KEY_M) || IsKeyPressed(KEY_R) 都暂停，M 改为查看本山地图。
    else if (screen==Climbing && (!IsWindowFocused() || Pressed(ActBack) || Pressed(ActPause)))
    {
        screen=Paused;
        EnableCursor();
    }
    else if (screen==Paused && !guide && !settingsOpen && (Pressed(ActBack) || Pressed(ActPause))) { Resume(); }
    else if (screen==Climbing && Pressed(ActMap))
    {
        // 以前按 M 直接暂停开图。先检查本帧的移动键，避免起步和开图同时按下。
        bool moving=Vector2LengthSqr(MoveInput())>0;
        if (run.falling || moving || mapStillTime<1)
        {
            NotifyClimb(TextFormat("请停下 1 秒后按 %s 查看地图",Shortcut(ActMap)));
        }
        else
        {
            SaveMapExploration();
            screen=RegionMap;
            EnableCursor();
        }
    }
    else if (screen==RegionMap && Pressed(ActMap) && IsWindowFocused()) { Resume(); }
    else if (screen==Climbing && !run.falling && Pressed(ActJournal))
    {
        screen=Journal;
        albumTab=trip.camera;
        EnableCursor();
    }
    else if (screen==Journal && Pressed(ActJournal)) { CloseAlbum(); Resume(); }
    else if (multiplayer && screen==Climbing && locked && !trip.camera && !run.falling &&
             !run.aid.nearby && NearSummitBoard(*this) && Pressed(ActUse))
    {
        screen=SummitBoard;
        EnableCursor();
    }
    else if (screen==Climbing && !run.falling && !trip.camera && locked && NearTrialSign(x,z) && Pressed(ActUse))
    {
        screen=TrialSign;
        EnableCursor();
    }
    else if (screen==Climbing && trip.atEvent && !run.falling && !run.resting &&
             locked && !trip.camera && Pressed(ActUse))
    {
        screen=Encounter;
        EnableCursor();
    }
    else if (screen==Climbing && !run.falling && (Pressed(ActTravel) || run.usedSlot==SlotTravel))
    {
        screen=Markers;
        markPage=0;
        EnableCursor();
    }
    else if (screen==Markers && Pressed(ActTravel)) { Resume(); }
    else if (screen==Climbing && !run.falling && (Pressed(ActBag) || run.usedSlot==SlotBag))
    {
        OpenClimbBackpack();
    }
    else if (screen==Backpack && Pressed(ActBag) && IsWindowFocused())
    {
        screen=Climbing;
        if (locked) { DisableCursor(); }
    }
    if (screen!=Climbing) { trip.camera=false; trip.search=0; trip.tripodActive=false; }
}

void ClimbSession::HandleControls()
{
    // if (screen==Climbing && IsKeyPressed(KEY_M)) { screen=Menu; EnableCursor(); }
    // if (screen==Climbing && !run.falling && IsKeyPressed(settings.keys[5])) { run.resting=!run.resting; }
    if (screen==Climbing && multiplayer)
    {
        if (Pressed(ActTripod))
        {
            if (trip.tripodActive)
            {
                trip.tripodActive=false;
                trip.zoom=1;
                return;
            }
            // if (locked && !run.falling && trip.camera) // 原来必须先举起相机才能架设。
            if (locked && !run.falling)
            {
                // 手持取景时保留构图和倍率。直接架设时只取角色朝向，不带入俯仰和走路晃动。
                trip.tripod=camera;
                if (!trip.camera)
                {
                    trip.zoom=1;
                    trip.tripod.fovy=float(settings.fov);
                    trip.tripod.position={x,run.footY+eyeHeight,z};
                    trip.tripod.target=trip.tripod.position+Vector3{sinf(yaw),0,-cosf(yaw)};
                }
                // trip.shutterAt=OnlineSeconds()+10; // 改为左键手动快门，可在原地连拍多张。
                trip.tripodActive=true;
                trip.nextPreview=0;
                trip.flash=0;
                trip.camera=false;
                cameraLift=0;
                return; // 架设当帧保留初始构图，从下一帧开始接收变焦。
            }
        }
        if (trip.tripodActive)
        {
            float wheel=ZoomInput();
            if (wheel!=0)
            {
                trip.zoom=Clamp(trip.zoom+wheel*.5f,1,4);
                trip.nextPreview=0;
            }
            trip.tripod.fovy=2*RAD2DEG*atanf(tanf(settings.fov*DEG2RAD*.5f)/trip.zoom);
            return; // 移动和转身仍由 MovePlayer 更新。
        }
    }
    if (screen==Climbing && !run.falling)
    {
        if (!multiplayer && Pressed(ActTrack)) { trip.folded=!trip.folded; }
        if (!multiplayer && (Pressed(ActRest) || run.usedSlot==SlotSignal))
        {
            run.resting=!run.resting;
            run.camping=trip.camera=false;
        }
        else if (Pressed(ActCamera))
        {
            if (run.resting || !locked) { NotifyClimb("请先继续攀登并锁定鼠标"); }
            else { trip.camera=!trip.camera; trip.zoom=1; }
        }
        if (trip.camera) { trip.zoom=Clamp(trip.zoom+ZoomInput()*.5f,1,4); }
    }
    if (screen==Climbing && !run.falling && (Pressed(ActMark) || run.usedSlot==SlotMark))
    {
        auto& list=CurrentMarks();
        bool duplicate=false;
        for (Marker p:list)
        {
            if (hypotf(x-p.x,z-p.z)<.1f && fabsf(run.footY-p.y)<.5f) { duplicate=true; break; }
        }
        if (duplicate) { NotifyClimb("此处已有标记"); }
        else
        {
            list.push_back({x,z,yaw,run.footY});
            if (multiplayer) { NotifyClimb("已标记，仅本房间有效"); }
            else if (run.trial) { NotifyClimb("已标记，仅本次试玩有效"); }
            else
            {
                trip.marked=fmaxf(trip.marked,AltitudeAt(x,z,run.footY)*routes[mountain].peak);
                NotifyClimb(SaveProgress()?TextFormat("已标记，按 %s 查看",Shortcut(ActTravel)):"标记仅本次有效");
            }
        }
    }
    // 原 Pressed(ActGuide) 改为使用选中格，保留原有开启条件。
    if (screen==Climbing && run.usedSlot==SlotGuide)
    {
        if (!run.items[4]) { NotifyClimb("未携带引导仪"); }
        else if (!settings.groundGuide || settings.transparency==100) { NotifyClimb("请在设置中开启地面引导并降低透明度"); }
        else if (run.resting) { NotifyClimb("继续攀登后可操作引导仪"); }
        else
        {
            run.guiding=!run.guiding;
            NotifyClimb(run.guiding?"仅指示峰顶方位，注意陡崖":"引导仪已关闭");
        }
    }
    if (screen==Climbing && Pressed(ActCursor))
    {
        locked=!locked;
        trip.camera=false;
        if (locked) { DisableCursor(); } else { EnableCursor(); }
    }
    if (screen==Climbing && Pressed(ActHUD)) { hud=!hud; }
    /* 天气改在配装页选择，数字键留给快捷物资。
    if (screen==Climbing && IsKeyPressed(KEY_ZERO)) { manual=-1; cycle=0; }
    for (int i=0;screen==Climbing && i<4;i++)
    {
        if (IsKeyPressed(KEY_ONE+i)) { manual=i; }
    }
    */
    /* 直接重开改到暂停面板，保留重置逻辑。
    if (screen==Climbing && IsKeyPressed(KEY_R))
    {
        // 原来仅重置坐标，现同时重置本局体力、体温和物资。
        // z=startZ; x=Trail(z); y=Height(x,z)+eyeHeight; yaw=.05f; pitch=.19f;
        startClimb();
    }
    */
}

void ClimbSession::UpdateWeather(float dt)
{
    // 单机沿用个人计时。多人进入、重试或暂停时都直接读房间时钟。
    if (multiplayer) { cycle=float(OnlineSeconds()); }
    else { cycle+=dt; }
    const int order[]={0,1,2,3,1};
    mode=manual>=0?manual:order[int(cycle/26)%5];
    // float altitude=screen==Menu?.77f:AltitudeFraction(z);
    altitude=screen==Menu?.77f:AltitudeAt(x,z,run.footY);
    float snowline=profiles[mountain].snow;
    snowAmount=Smooth(snowline-.15f,snowline+.12f,altitude);
    // 日照与天气独立。先计算当前日照，保证雨雪过渡也使用同一时刻的气温。
    float phase=((screen==Menu?12.f:GameHour())-6.f)*PI/12.f;
    daylightFactor=Smooth(-.24f,.28f,sinf(phase));
    Vector3 front=climates[mode];
    rainfall=0;
    if (multiplayer)
    {
        // 切换天气时按同一时间曲线渐变，不依赖本机帧率和加入时间。
        int stage=int(cycle/26);
        int previous=stage?order[(stage-1)%5]:mode;
        front=Vector3Lerp(climates[previous],front,Smooth(0,7,fmodf(cycle,26.f)));
        // 先确定同房的云层，再计算个人海拔带来的雨雪差异，山顶和山脚看同一片云。
        world.clouds.Update(cycle,front,daylightFactor,OnlineClient().RealmId(),OnlineClient().Room());
        float shower=Smooth(.16f,.84f,front.y);
        float air=AirTemperature(altitude,front.x,0,1-daylightFactor);
        snowAmount=fmaxf(snowAmount,shower*(1-Smooth(-1,2,air)));
        rainfall=shower*(1-Smooth(0,.1f,snowAmount));
        cloudDrift=cycle*.11f;
    }
    Vector3 targetClimate=front;
    if (manual<0)
    {
        // 天气周期保留短时变化，海拔决定基础风力、低云和降雪。
        float summit=Smooth(snowline-.09f,1,altitude);
        float woodsFog=mountain==0?.061f:.009f;
        targetClimate.x=Clamp(.08f+.31f*front.x+.57f*summit+.28f*rainfall,0,1);
        targetClimate.y=(1-snowAmount)*(woodsFog+.045f*front.y)
            +snowAmount*(.045f+.17f*front.y+.35f*summit);
        targetClimate.z=.036f+.19f*altitude+.13f*front.z+.61f*summit;
    }
    // else { snowAmount=1; } // 旧版手动选晴天在溪边也会飘雪，任意海拔预览仅留给暴风雪。
    else if (manual==3) { snowAmount=1; }
    climate=multiplayer?targetClimate:Vector3Lerp(climate,targetClimate,1-expf(-dt*(manual<0?.29f:1.25f)));
    float skyTime=multiplayer?cycle:time;
    float gust=.86f+.1f*sinf(skyTime*1.54f)+.04f*sinf(skyTime*3.81f);
    wind=climate.z*gust;
    // 雪线以下的阵雨不套用暴雪惩罚，山顶持续大风时也按实际风雪降温。
    if (multiplayer) { run.blizzard=snowAmount*fmaxf(Smooth(.24f,.97f,front.z),Smooth(.52f,.85f,wind)); }
    weather={skyTime,climate.x,climate.y,wind*snowAmount};
    skySun=sun*sinf(phase)+Vector3{-.43f,0,.62f}*(cosf(phase)/hypotf(.43f,.62f));
    // 原先只在攀登时计算气温；多人切窗口、读图时也显示当前环境。
    if (multiplayer) { run.air=AirTemperature(altitude,climate.x,weather.w,1-daylightFactor); }
}

// 每次只走一小步。脚下取可达的最高面，身体另查岩壁和洞顶，不能从洞底吸到上层。
static void StepOnTerrain(float& x,float& z,float dx,float dz)
{
    float distance=fabsf(dx)+fabsf(dz);
    if (distance==0 || run.drop>=6) { return; }
    float tx=x+dx,tz=z+dz;
    if (InTrialArea(tx,tz)) { return; }
    float ground;
    Vector3 slope;
    // 先查到头顶，再判断坡度。若直接按最大爬升截断，陡坡可能误选下方的洞底。
    if (!FloorAt(tx,tz,run.footY+1.85f,ground,slope))
    {
        // 真正没有下层支撑的竖井沿用坠谷结算。
        if (!MeshClear(tx,tz,run.footY) || !CanWalk(tx,tz,run.footY)) { return; }
        run.falling=true;
        run.drop=6;
        return;
    }
    if (multiplayer) { ground=ShelterFloor(tx,tz,ground); }
    if (ground-run.footY>1.65f*distance+.0001f || !CanWalk(tx,tz,ground)) { return; }
    if (ground<run.footY-.36f)
    {
        if (!MeshClear(tx,tz,run.footY)) { return; }
        // 脚掌尚搭在悬崖边缘时暂时维持原高度，避免下落时被身后的崖面卡住。
        if (!MeshClear(tx,tz,ground))
        {
            float support=LayerHeight(tx-dx*.2f/distance,tz-dz*.2f/distance,run.footY);
            if (fabsf(support-run.footY)>.36f) { return; }
            ground=run.footY;
        }
    }
    else if (!MeshClear(tx,tz,ground)) { return; }
    x=tx; z=tz;
    run.footY=ground;
}

float ClimbSession::MovePlayer(float dt)
{
    flat={sinf(yaw),0,-cosf(yaw)};
    float moved=0;
    if (screen==Climbing && locked && IsWindowFocused())
    {
        // LookInput 分别处理鼠标位移与右摇杆转速，二者共用镜头反转和变焦。
        // 轮盘只接管视角，脚步、体力和房间时钟照常更新。
        Vector2 mouse=multiplayer && GestureInputActive()?Vector2{}:LookInput(dt);
        float sensitivity=1;
        if (trip.camera) { sensitivity/=trip.zoom; }
        yaw+=mouse.x*sensitivity;
        pitch=Clamp(pitch-mouse.y*sensitivity*(settings.invert?-1:1),-1.42f,1.42f);
        flat={sinf(yaw),0,-cosf(yaw)};
    }
    if (screen==Climbing)
    {
        if (!multiplayer && !run.falling && !trip.camera && locked && Pressed(ActCamp)) { ToggleCamp(x,z,flat); }
        // 直接采用画面中的风力、降雪和雾量，手动天气与自动天气规则一致。
        PrepareClimb(x,z,dt,flat,altitude,wind,weather.w,climate,1-daylightFactor);
        if (!multiplayer) { ApplyExposure(hazard); }
    }
    if (screen==Climbing && (run.falling || (locked && IsWindowFocused())))
    {
        Vector2 move=MoveInput();
        Vector3 delta=flat*move.y+Vector3{-flat.z,0,flat.x}*move.x;
        // 旧风速减成已计入综合步速，不再重复计算。
        // delta=Vector3Normalize(delta)*((IsKeyDown(KEY_LEFT_SHIFT)?4.2f:2.18f)*dt*(1-.27f*wind));
        // delta=Vector3Normalize(delta)*((IsKeyDown(k[4])?4.2f:2.18f)*dt*run.pace);
        // 原 Vector3Normalize(delta) 会让轻推摇杆也全速移动，输入端已经限制斜向速度。
        delta=delta*(Lerp(walkSpeed,sprintSpeed,run.sprint)*dt*run.pace);
        if (run.resting) { delta={}; }
        // 连续陡降时沿下坡方向滑落，缓坡或实体可截停短距离滑动。
        float h=run.footY;
        if (run.falling)
        {
            float speed=fminf(8.f,3.f+run.drop);
            delta={run.slide.x*speed*dt,0,run.slide.y*speed*dt};
        }
        float px=x,pz=z;
        // 只限制实际陡壁的上攀，沿岩壁横移仍可绕行；下坡交给滑坠逻辑。
        // if (CanWalk(x+delta.x,z)) { x+=delta.x; }
        // if (CanWalk(x,z+delta.z)) { z+=delta.z; }
#if 0
        // 旧版用露天最高点判断横移，不能区分洞内外。
        constexpr float maxRise=1.65f;
        if (delta.x!=0 && !InTrialArea(x+delta.x,z) && CanWalk(x+delta.x,z) && Height(x+delta.x,z)-h<=fabsf(delta.x)*maxRise)
        {
            x+=delta.x;
        }
        if (delta.z!=0 && !InTrialArea(x,z+delta.z) && CanWalk(x,z+delta.z) && Height(x,z+delta.z)-Height(x,z)<=fabsf(delta.z)*maxRise)
        {
            z+=delta.z;
        }
        float descent=h-Height(x,z);
#endif
        int steps=std::max(1,int(ceilf(Vector3Length(delta)/.10f)));
        for (int i=0;i<steps;i++)
        {
            StepOnTerrain(x,z,delta.x/steps,0);
            StepOnTerrain(x,z,0,delta.z/steps);
        }
        moved=hypotf(x-px,z-pz);
        float descent=h-run.footY;
        if (run.drop>=6) { run.falling=true; }
        else if (dt>0 && moved>.00001f && descent>moved*(run.falling?.85f:1.65f))
        {
            run.falling=true;
            run.drop+=descent;
            Vector3 slope{};
            float level;
            FloorAt(x,z,run.footY+.01f,level,slope);
            run.slide=Vector2Normalize({-slope.x,-slope.z});
        }
        else if (dt>0) { run.falling=false; run.drop=0; }
    }
    if (multiplayer && run.summitMs && (run.drop>=6 || run.footY<-55))
    {
        ReturnToSummit(*this);
        moved=0;
        NotifyClimb("已安全返回峰顶");
    }
    if (screen==Climbing) { UpdateClimb(x,z,moved,dt); }
    if (screen==Climbing && !run.aid.down) { UpdateField(x,z,moved,dt,locked,flat); }
    return moved;
}

void ClimbSession::UpdateFootstepsAndCamera(float dt,float moved)
{
    float old=stride;
    stride+=moved*3.85f;
    if (int(old/PI)!=int(stride/PI))
    {
        footstep++;
        bool wading=InWater(x,z) && run.footY<WaterAt(z).level && fabsf(run.footY-Height(x,z))<.1f;
        if (wading) { splash.store(true); }
        // 只在落脚时判断是否擦过植被，避免在空地和积雪上发出草叶声。
        if (!wading && settings.grass && altitude<profiles[mountain].snow)
        {
            Vector3 foot{x,y-eyeHeight,z};
            // 旧版每次落脚遍历全山草丛。现在只检查脚边的窄带，保留原接触半径。
            // for (const Vector3& root:plantRoots)
            auto first=std::lower_bound(plantRoots.begin(),plantRoots.end(),z-1.15f,
                [](const Vector3& p,float edge){ return p.z<edge; });
            for (auto it=first;it!=plantRoots.end() && it->z<=z+1.15f;++it)
            {
                const auto& root=*it;
                if (Vector3DistanceSqr(root,foot)<1.3f)
                {
                    WildlifeSound(0,0);
                    break;
                }
            }
        }
    }
    float move=Clamp(moved/fmaxf(.001f,dt*2),0,1);
    walking.store(move);
    windLevel.store(screen==Paused?.035f:(.115f+.68f*wind+.08f*climate.x)*(run.sheltered?.24f:1.f));
    auto brook=WaterAt(z);
    float bankDistance=fabsf(x-brook.x)-brook.width;
    // 静水比急流更安静，山崖上方按垂直距离衰减。
    float waterVolume=0;
    if (brook.width>0 && startZ-z>=18 && startZ-z<=springDistance[mountain] && screen==Climbing)
    {
        float distance=hypotf(fmaxf(0,bankDistance),y-eyeHeight-brook.level);
        auto up=WaterAt(z-2),down=WaterAt(z+2);
        float flow=up.width && down.width?fabsf(up.level-down.level):0.f;
        float quiet=Smooth(3,11,brook.width)*(1-Smooth(.1f,.8f,flow));
        waterVolume=(1-Smooth(0,10,distance))*(1-.65f*brook.marsh)*(1-.69f*quiet);
        waterVolume*=.84f+.52f*Smooth(.3f,3,flow);
    }
    brookGain.store(waterVolume);
    // 限制平滑滞后，尤其是下坡穿过低矮洞口时不能把镜头带到顶板内。
    y=Clamp(Lerp(y,run.footY+eyeHeight,1-expf(-dt*14)),run.footY+1.3f,run.footY+1.74f);
    camera.fovy=float(settings.fov);
    if (trip.camera) { camera.fovy=2*RAD2DEG*atanf(tanf(camera.fovy*.5f*DEG2RAD)/trip.zoom); }
    camera.position={x,y+.025f*sinf(stride*2)*move*settings.bob*.01f,z};
    camera.target=camera.position+flat*cosf(pitch)+Vector3{0,sinf(pitch),0};
    camera.up={0,1,0};
    if (multiplayer && screen==Climbing)
    {
        if (run.aid.down)
        {
            moving=false;
            cameraLift=0;
            if (!locked) { locked=true; DisableCursor(); }
        }
        ApplyRescueCamera(*this);
    }
    /* 纯二维菜单不再使用原来的远山演示相机。
    if (screen==Menu)
    {
        camera.position={-20,47*Stretch(),WorldZ(-48)};
        camera.target={-180+18*sinf(time*.07f),93*Stretch(),WorldZ(-48)-230};
    }
    */
    // 仅由暗转亮时短暂提亮。入阴影后逐渐适应，减少连续穿过碎影时的反复触发。
    daylight=Lerp(daylight,world.SunlightAt(x,z),1-expf(-dt*10.f));
    adapted=Lerp(adapted,daylight,1-expf(-dt*(daylight>adapted?1.35f:.75f)));
    // 短暂保留上一段脚步压过的草，传送时直接重置，避免隔空拨草。
    Vector2 feet{x,z};
    if (Vector2DistanceSqr(feet,floraTrail)>9) { floraTrail=feet; }
    floraTrail=Vector2Lerp(floraTrail,feet,1-expf(-dt*5));
}

float ClimbSession::Update()
{
    run.usedSlot=-1;
    // 已主动离房，保留结束时的景色，不再从空房间读取天气。
    if (multiplayer && screen==Result && run.summitMs) { return 0; }
    float dt=fminf(GetFrameTime(),.05f);
    if (multiplayer) { UpdateCampfires(*this); UpdateFieldCamp(*this); }
    if (multiplayer && UpdateSummit(*this))
    {
        // 传送及同步曝光只锁定操作，房间网络与天气继续推进。
        moving=false;
        time+=dt;
        UpdateWeather(dt);
        flat={sinf(yaw),0,-cosf(yaw)};
        UpdateFootstepsAndCamera(dt,0);
        return dt;
    }
    // 倒地、起身和长按救援期间继续房间天气与计时，跳过走动、物资、传送和原地回体。
    if (multiplayer && screen==Climbing && UpdateRescue(*this,dt))
    {
        CancelGestureWheel();
        time+=dt;
        moving=false;
        flat={sinf(yaw),0,-cosf(yaw)};
        UpdateWeather(dt);
        UpdateHazard(*this,run.aid.down?0:dt);
        driftTime+=dt*wind;
        if (screen==Climbing && run.aid.target && run.energy<=0)
        {
            StopHelping();
            UpdateClimb(x,z,0,dt);
        }
        else if (screen==Climbing && !run.summitMs) { run.seconds+=dt; }
        UpdateFootstepsAndCamera(dt,0);
        return dt;
    }
    // 本机多开切换窗口时，后台角色停步，保留视野观察同伴，不弹出暂停面板。
    if (multiplayer && screen==Climbing && !IsWindowFocused())
    {
        CancelGestureWheel();
        moving=false;
        UpdateWeather(0);
        UpdateHazard(*this,0);
        flat={sinf(yaw),0,-cosf(yaw)};
        UpdateFootstepsAndCamera(0,0);
        return 0;
    }
    if (multiplayer) { UpdateGestureWheel(*this); }
    bool selecting=multiplayer && GestureInputActive();
    // 在打开背包、传送等面板之前读一次输入。关图的右键不会穿透到物品栏。
    if (!selecting && screen==Climbing && locked && IsWindowFocused() && !run.falling &&
        !trip.camera && !trip.tripodActive && cameraLift<.05f && !Pressed(ActCamera) &&
        !(multiplayer && Pressed(ActTripod)))
    {
        float step=SlotInput();
        // 触控板可分多帧滚完一格，反向时丢弃之前未满一格的余量。
        if (step*run.wheelRemainder<0) { run.wheelRemainder=0; }
        run.wheelRemainder+=step;
        int steps=int(run.wheelRemainder);
        run.wheelRemainder-=steps;
        // 单人滚轮跨过添柴格，正反向循环和手柄共用相同的显示顺序。
        // run.selectedSlot=(run.selectedSlot+steps%SlotCount+SlotCount)%SlotCount;
        // int count=multiplayer?SlotCount:SlotCount-1; // 单人还需跳过末尾的镐子。
        int count=multiplayer?SlotCount:SlotCount-2;
        int slot=run.selectedSlot-(!multiplayer && run.selectedSlot>SlotWood);
        slot=(slot+steps%count+count)%count;
        run.selectedSlot=slot+(!multiplayer && slot>=SlotWood);
        if (Pressed(ActUseSlot)) { run.usedSlot=run.selectedSlot; }
        if (multiplayer && Pressed(ActDrop)) { run.usedSlot=-1; }
    }
    else { run.wheelRemainder=0; }
    if (!selecting) { HandleScreens(); }
    if (screen==Journal || screen==Encounter || screen==TrialSign || screen==RegionMap) { dt=0; }
    if (screen==Paused || screen==Backpack || screen==Markers || screen==Result || screen==SummitBoard) { dt=0; }
    time+=dt;
    if (!selecting) { HandleControls(); }
    UpdateWeather(dt);
    // 多人同步灾害发生时间，室内遮蔽和体温由本地角色所在位置决定。
    // if (!multiplayer) { UpdateHazard(*this,dt); }
    UpdateHazard(*this,dt);
    driftTime+=dt*wind;
    if (!multiplayer) { cloudDrift+=dt*weather.w; }
    float moved=MovePlayer(dt);
    if (selecting && (run.falling || run.aid.down || screen!=Climbing)) { CancelGestureWheel(); }
    moving=moved>.00001f;
    // 探索跟随实际落脚点，不依赖玩家是否打开地图。滑坠途中不揭开沿途地形。
    if (moved>0 && !run.falling) { ExploreMap(x,z); }
    if (screen==Result && dt>0) { SaveMapExploration(); }
    if (screen==Climbing)
    {
        mapStillTime=(run.falling || moved>0)?0.f:fminf(1.f,mapStillTime+dt);
    }
    UpdateFootstepsAndCamera(dt,moved);
    if (multiplayer && screen==Climbing && !run.aid.down)
    {
        AimFieldCamp(*this,!selecting);
        AimCampfire(*this);
    }
    return dt;
}

// 弹窗动作在当前帧绘制结束后处理，避免重试或返回选山时提前释放资源。
void ClimbSession::HandleAction(ClimbAction action,int choice)
{
    if (action==ClimbAction::FinishSummit && multiplayer && run.summitMs && !SummitBusy())
    {
        run.outcome="成功登顶";
        run.alt=run.best;
        screen=Result;
        LeaveOnlineRoom();
        EnableCursor();
        return;
    }
    // 切局前结清最后一张照片的奖励，避免把旧山的照片计入下一局或试玩。
    if (action==ClimbAction::Retry || action==ClimbAction::ReturnToMenu) { PhotoReady(true); }
    if (action==ClimbAction::Retry && run.trial) { action=ClimbAction::ReturnToMenu; }
    if (action==ClimbAction::Retry) { Start(choice); }
    // 商店已购买的装备保留在背包中。
    // if (action==2) { screen=Menu; guide=false; manual=-1; pack[4]=pack[5]=0; EnableCursor(); }
    if (action==ClimbAction::ReturnToMenu)
    {
        EndMapExploration();
        if (multiplayer)
        {
            LeaveOnlineRoom(screen==Menu);
            cloudDrift=0; // 房间的云层位置不带回单机。
            markPage=0;
            shutter=segment=0;
            hazard={};
            moving=false;
            cameraLift=0;
            previewZoom=1;
        }
        if (run.trial || multiplayer)
        {
            CurrentMarks().clear();
            trip=FieldTrip{};
            run=Climb{};
        }
        screen=Menu; guide=false; manual=-1; EnableCursor();
        walking.store(0); windLevel.store(0);
        WildernessSound(0,0,0,0);
        world.Release();
    }
    if (action==ClimbAction::Resume) { Resume(); }
    // 从背包返回时沿用打开前的鼠标锁定状态。
    if (action==ClimbAction::CloseBackpack)
    {
        screen=Climbing;
        if (locked) { DisableCursor(); }
    }
}
