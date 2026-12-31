#include "FieldCamp.h"
#include "Climb.h"
#include "ClimbSession.h"
#include "Expedition.h"
#include "MountainUI.h"
#include "MountainScene.h"
#include "Multiplayer.h"
#include "ResourcePack.h"
#include "SceneBatch.h"
#include "Settings.h"
#include "SnowNet/RoomClient.h"
#include "raymath.h"
#include "rlgl.h"
#include <cmath>
#include <cstring>

using snow::net::hutX;
using snow::net::hutZ;

// 只在进多人山脉时加载这一座山的两种外观和公共坡道，换址与修好都不再读盘。
static Model lodgeModels[3]{};
static Shader lodgeShader{};

void LoadLodgeArt(int id)
{
    lodgeShader=SceneryShader("refuge.vert","refuge.frag");
    if (!lodgeShader.id || lodgeShader.id==rlGetShaderIdDefault()) { lodgeShader={}; return; }
    for (int i=0;i<3;++i)
    {
        lodgeShader.locs[SHADER_LOC_MAP_DIFFUSE+i]=GetShaderLocation(lodgeShader,TextFormat("texture%d",i));
    }
#ifdef SNOW_PACKED_TERRAIN
    // GLB 内嵌所有几何信息。只在这三次同步读取中转接到资源包，不写出临时模型。
    SetLoadFileDataCallback([](const char* name,int* size)->unsigned char*
    {
        auto data=ReadResource(name);
        *size=0;
        if (data.empty()) { return nullptr; }
        auto* result=static_cast<unsigned char*>(MemAlloc(unsigned(data.size())));
        if (!result) { return nullptr; }
        std::memcpy(result,data.data(),data.size());
        *size=int(data.size());
        return result;
    });
#endif
    lodgeModels[0]=LoadModel(TextFormat("refuge_%d_broken.glb",id+1));
    lodgeModels[1]=LoadModel(TextFormat("refuge_%d_ready.glb",id+1));
    lodgeModels[2]=LoadModel("refuge_ramp.glb");
#ifdef SNOW_PACKED_TERRAIN
    SetLoadFileDataCallback(nullptr);
#endif
    for (auto& model:lodgeModels)
    {
        if (!IsModelValid(model)) { TraceLog(LOG_WARNING,"Missing shelter model on mountain %d",id+1); continue; }
        for (int i=0;i<model.materialCount;++i) { model.materials[i].shader=lodgeShader; }
    }
}

void UnloadLodgeArt()
{
    for (auto& model:lodgeModels)
    {
        if (model.meshes || model.materials) { UnloadModel(model); }
        model={};
    }
    if (lodgeShader.id) { UnloadShader(lodgeShader); lodgeShader={}; }
}

// 保留原来由几何体拼出的木屋，模型或着色器缺失时仍能看到实体和门口。
static void DrawFallbackLodge(const FieldLodge& f,float day,int& triangles)
{
    const auto& h=f.hut;
    const bool ready=h.repair==100,lit=f.seconds>0;
    const Vector3 origin{h.x,h.y,h.z};
    // 屋檐高 3.6 米，双坡屋脊挑高至 5.4 米。侧面开长窗，门前留双人宽的坡道。
    constexpr Color timber{119,78,54,255},oak{82,54,43,255},beam{64,46,40,255};
    constexpr Color roofs[]={{65,104,91,255},{148,58,37,255},{95,88,80,255},{119,60,40,255},{169,73,39,255}};
    float glow=lit?.49f+.04f*sinf(float(OnlineSeconds())*10):0;
    auto shade=[&](Color c,Vector3 p){
        float warm=glow*(1-Smooth(0,7,hypotf(p.x,p.z+2.25f)));
        float factor=.36f+.64f*day;
        return Color{(unsigned char)fminf(255,c.r*(factor+warm)),(unsigned char)(c.g*(factor+.54f*warm)),
                     (unsigned char)(c.b*(factor+.16f*(1-day)+.15f*warm)),255};
    };
    auto box=[&](Vector3 p,float w,float height,float d,Color c,float roll=0.f,float pitch=0.f)
    {
        rlPushMatrix();
        rlTranslatef(h.x+p.x,h.y+p.y,h.z+p.z);
        if (roll) { rlRotatef(roll,0,0,1); }
        if (pitch) { rlRotatef(pitch,1,0,0); }
        DrawCube({},w,height,d,shade(c,p));
        rlPopMatrix();
        triangles+=12;
    };
    box({0,-3.91f,0},10.45f,7.76f,8.46f,{77,74,66,255});
    for (int i=0;i<14;++i)
    {
        box({0,-.055f,(i-6.5f)*.6f},10.4f,.11f,.594f,i%3?timber:Color{133,92,67,255});
    }
    float rise=h.y-f.rampEnd;
    float pitch=atan2f(rise,rampLength)*RAD2DEG;
    float length=hypotf(rise,rampLength);
    box({0,-rise*.5f-.09f,hutZ+rampLength*.5f},doorWidth*2,.18f,length,oak,0,pitch);
    for (int i=0;i<13;++i)
    {
        float u=(i+.5f)/13;
        box({0,-rise*u,hutZ+rampLength*u},doorWidth*2,.038f,length/13-.035f,timber,0,pitch);
    }
    for (float side:{-1.f,1.f})
    {
        // 木板、窗台、屋架和积雪同批绘制，分段封好受损的墙面。
        for (int j=0;j<10;++j)
        {
            float y=.18f+j*.36f;
            Color c=j%3?timber:Color{138,92,62,255};
            float width=hutX-doorWidth;
            box({side*(hutX-width*.5f),y,hutZ},width,.361f,.22f,c);
            box({side*2.6f,y,-hutZ},5.2f,.361f,.22f,c);
            if (j<3 || j>=7) { box({side*hutX,y,0},.22f,.361f,8.4f,c); }
            else
            {
                for (float dir:{-1.f,1.f}) { box({side*hutX,y,dir*3.24f},.22f,.361f,1.92f,c); }
            }
        }
        for (float dir:{-1.f,1.f})
        {
            box({side*hutX,1.84f,dir*hutZ},.4f,3.75f,.4f,beam);
            box({side*hutX,1.82f,dir*2.31f},.29f,3.64f,.23f,oak);
            box({side*hutX,1.8f,dir*.78f},.12f,1.48f,.1f,beam);
        }
        box({side*hutX,1.08f,0},.45f,.12f,5,beam);
        box({side*doorWidth,1.55f,hutZ},.24f,3.1f,.4f,beam);
        for (int k=0;k<5;++k)
        {
            float z=(k-2)*2.32f;
            box({side*2.79f,4.36f,z},5.94f,.21f,.19f,beam,-18.f*side);
            if (k==0 || k==4) { box({0,3.5f,z},11.54f,.24f,.21f,oak); }
        }
        // 逐段补回屋顶的缺口，最后一击撤去门板。
        for (int k=0;k<6;++k)
        {
            if ((k==1 || k==4) && h.repair<((side<0?0:40)+k*10)) { continue; }
            float z=(k-2.5f)*1.64f;
            box({side*2.79f,4.52f,z},5.95f,.17f,1.655f,roofs[mountain],-18.f*side);
            if (mountain==4 || (mountain==1 && k%3!=0))
            { box({side*2.8f,4.64f,z},5.84f,.11f,1.64f,{210,225,233,255},-18.f*side); }
        }
        // 山墙两面都可见。
        Vector3 a=origin+Vector3{-hutX,3.54f,side*hutZ},b=a+Vector3{hutX*2,0,0};
        Vector3 c=origin+Vector3{0,5.34f,side*hutZ};
        DrawTriangle3D(a,b,c,shade(timber,{}));
        DrawTriangle3D(a,c,b,shade(oak,{}));
        triangles+=2;
        if (!ready) { box({0,1.36f,hutZ+.32f+(side>0?.14f:0)},4.05f,.23f,.12f,{205,116,46,255},side*37); }
    }
    box({0,3.23f,hutZ},3.06f,.78f,.29f,oak);
    box({0,5.46f,0},.24f,.22f,10,beam);
    box({0,3.62f,hutZ+.26f},2.1f,1.34f,.14f,{33,57,60,255});
    Color cross=ready?teal:gold;
    DrawCube(origin+Vector3{0,3.62f,hutZ+.35f},.89f,.23f,.08f,cross);
    DrawCube(origin+Vector3{0,3.62f,hutZ+.35f},.23f,.89f,.08f,cross);
    triangles+=24;
    if (!ready)
    {
        for (int j=0;j<6;++j) { box({0,.25f+j*.47f,hutZ},2.96f,.43f,.16f,j%2?oak:timber); }
    }
    // 铸铁炉膛、排烟管和炉门。火光随房间剩余时间熄灭。
    Color iron{50,54,56,255};
    box({0,.13f,-2.25f},1.51f,.26f,1.46f,iron);
    box({0,.79f,-2.25f},1.22f,1.08f,1.1f,iron);
    box({0,1.36f,-2.25f},1.36f,.10f,1.24f,beam);
    box({0,3.86f,-2.56f},.31f,5.f,.31f,iron);
    box({0,6.4f,-2.56f},.55f,.1f,.55f,iron);
    box({0,.76f,-1.68f},.91f,.78f,.09f,{24,25,26,255});
    if (lit)
    {
        DrawFire(float(OnlineSeconds()),origin+Vector3{0,.42f,-1.59f},.95f);
        triangles+=288;
    }
    for (int j=-2;j<=2;j++) { box({j*.17f,.73f,-1.38f},.038f,.76f,.04f,iron); }
}

static void DrawLodge(const ClimbSession& play,const FieldLodge& lodge,Vector3 eye,Vector3 beam,
                      int& triangles,int& vertices,int& meshCount)
{
    const auto& h=lodge.hut;
    Model& house=lodgeModels[h.repair==100?1:0];
    Model& ramp=lodgeModels[2];
    if (!lodgeShader.id || !IsModelValid(house) || !IsModelValid(ramp))
    {
        DrawFallbackLodge(lodge,play.daylightFactor,triangles);
        return;
    }
    rlDrawRenderBatchActive();
    const auto& world=play.world;
    const auto shader=lodgeShader;
    float grove=mountain==0?1-Smooth(14,51,eye.y):0.f;
    Vector4 climate{play.daylightFactor,play.weather.y,play.weather.z,grove};
    Vector4 stove{h.x,h.y+.76f,h.z-1.60f,lodge.seconds>0?.95f+.06f*sinf(float(OnlineSeconds())*11):0.f};
    SetShaderValue(shader,GetShaderLocation(shader,"eye"),&eye,SHADER_UNIFORM_VEC3);
    SetShaderValue(shader,GetShaderLocation(shader,"lamp"),&beam,SHADER_UNIFORM_VEC3);
    SetShaderValue(shader,GetShaderLocation(shader,"sun"),&play.skySun,SHADER_UNIFORM_VEC3);
    SetShaderValue(shader,GetShaderLocation(shader,"climate"),&climate,SHADER_UNIFORM_VEC4);
    SetShaderValue(shader,GetShaderLocation(shader,"stove"),&stove,SHADER_UNIFORM_VEC4);
    for (Model* model:{&house,&ramp})
    {
        for (int i=0;i<model->materialCount;++i)
        {
            auto* maps=model->materials[i].maps;
            maps[0].texture=world.scenicMaps[2];
            maps[1].texture=world.surface.maps[2].texture;
            maps[2].texture=world.surface.maps[0].texture;
        }
        meshCount+=model->meshCount;
        for (int i=0;i<model->meshCount;++i)
        {
            triangles+=model->meshes[i].triangleCount;
            vertices+=model->meshes[i].vertexCount;
        }
    }
    DrawModel(house,{h.x,h.y,h.z},1,WHITE);
    // 坡道以门槛为轴旋转，补偿斜长，最末一块踏板始终落在真实地表。
    float rise=h.y-lodge.rampEnd;
    DrawModelEx(ramp,{h.x,h.y,h.z+hutZ},{1,0,0},atan2f(rise,rampLength)*RAD2DEG,
                {1,1,hypotf(rise,rampLength)/rampLength},WHITE);
    if (lodge.seconds>0)
    {
        DrawFire(float(OnlineSeconds()),{h.x,h.y+.42f,h.z-1.59f},.95f);
        triangles+=288;
    }
}

static void DrawDrops(Camera3D view,int& triangles)
{
    const auto& client=OnlineClient();
    if (client.Drops().empty()) { return; }
    Texture2D sheet=EmblemAtlas();
    if (!sheet.id) { return; }
    double now=client.WorldSeconds();
    Vector3 forward=Vector3Normalize(view.target-view.position);
    Vector3 right=Vector3Normalize(Vector3CrossProduct(forward,view.up));
    Vector3 up=Vector3CrossProduct(right,forward);
    // 两批透明四边形，先画柔光，再画图集。深度测试保留，穿墙看不到掉落物。
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    rlDisableBackfaceCulling();
    for (int pass=0;pass<2;pass++)
    {
        Texture2D tex=pass?sheet:fieldCamp.glow;
        if (!tex.id) { continue; }
        rlSetTexture(tex.id);
        rlBegin(RL_QUADS);
        for (const auto& p:client.Drops())
        {
            float age=float(now-p.ms*.001);
            if (age>=snow::net::dropLifeMs*.001f) { continue; }
            float t=p.airborne?Clamp(age*1000/snow::net::dropFlightMs,0,1):1.f;
            float angle=age*2.3f+float(p.id%120);
            Vector3 pos{p.x,p.y+.42f+.047f*sinf(angle*1.8f),p.z};
            if (t<1)
            {
                pos=Vector3Lerp({p.fromX,p.fromY,p.fromZ},pos,t);
                pos.y+=1.66f*t*(1-t);
            }
            float distance=Vector3Distance(pos,view.position);
            if (distance>38 || Vector3DotProduct(pos-view.position,forward)<0) { continue; }
            constexpr float lifetime=snow::net::dropLifeMs*.001f;
            float alpha=(1-Smooth(25,38,distance))*(1-Smooth(lifetime-3,lifetime,age));
            float size=(pass?.29f:.51f+.053f*sinf(age*4))*Lerp(.32f,1,t);
            // 用相机的局部竖轴转动卡片。背面保持可读，侧转时保留发光轮廓。
            Vector3 xAxis=pass?(right*fabsf(cosf(angle))+forward*sinf(angle))*size:right*size;
            Vector3 yAxis=up*size;
            float cell=pass?tex.width*.25f:float(tex.width);
            float u=pass?(p.item%4)*cell:0,v=pass?(p.item/4)*cell:0;
            Color tint=Fade(pass?ivory:accents[p.item],alpha*(pass?1.f:.84f));
            rlColor4ub(tint.r,tint.g,tint.b,tint.a);
            auto vertex=[&](Vector3 vtx,float s,float t0)
            {
                rlTexCoord2f((u+s*cell)/tex.width,(v+t0*cell)/tex.height);
                rlVertex3f(vtx.x,vtx.y,vtx.z);
            };
            vertex(pos-xAxis+yAxis,0,0); vertex(pos-xAxis-yAxis,0,1);
            vertex(pos+xAxis-yAxis,1,1); vertex(pos+xAxis+yAxis,1,0);
            triangles+=2;
        }
        rlEnd();
        rlSetTexture(0);
    }
    rlDrawRenderBatchActive();
    rlEnableBackfaceCulling();
    rlEnableDepthMask();
}

void DrawFieldCamp(const ClimbSession& play,Camera3D view,Vector3 beam,int& triangles,int& vertices,int& meshCount)
{
    for (const auto& lodge:fieldCamp.lodges)
    {
        const auto& h=lodge.hut;
        if (!h.placed) { continue; }
        Vector3 p{h.x,h.y,h.z};
        if (Vector3DistanceSqr(view.position,p)<210*210 &&
            InFrustum({p-Vector3{6.6f,8,5.7f},p+Vector3{6.6f,7.7f,10}}))
        {
            DrawLodge(play,lodge,view.position,beam,triangles,vertices,meshCount);
        }
        float t=float(GetTime()-lodge.impact);
        if (t>=0 && t<.38f && Vector3DistanceSqr(view.position,p)<30*30)
        {
            Vector3 side=Vector3Normalize(Vector3CrossProduct(view.target-view.position,view.up));
            for (int i=0;i<settings.particles/8;++i)
            {
                float a=i*2.4f;
                Vector3 chip=lodge.hitPoint+Vector3{cosf(a)*t,t*(1.1f+.38f*(i%5)-6*t),sinf(a)*t};
                DrawTriangle3D(chip-side*.024f,chip+side*.024f,chip+Vector3{0,.058f,0},i%2?apricot:ivory);
                ++triangles;
            }
        }
    }
    DrawDrops(view,triangles);
}

// 与篝火相同，进度条只在近处可见。锚点随玩家所在的墙面变化，不透过山体指路。
static void DrawRepairBar(const ClimbSession& play,const FieldLodge& lodge,bool targeted)
{
    const auto& h=lodge.hut;
    const float since=float(GetTime()-lodge.impact);
    if (!h.placed || (h.repair==100 && since>=2.f)) { return; }
    const auto& cam=play.camera;
    const Vector3 eye=cam.position;
    float dx=eye.x-h.x,dz=eye.z-h.z;
    float side=fmaxf(1.f,fmaxf(fabsf(dx)/(hutX+.45f),fabsf(dz)/(hutZ+.45f)));
    Vector3 wall{h.x+dx/side,h.y+2.45f,h.z+dz/side};
    int width=GetScreenWidth(),height=GetScreenHeight();
    // 紧贴墙面时墙顶会出画，瞄准修理仍能看见进度，最后一次敲击也显示 100%。
    float x=548,y=283;
    if (!targeted)
    {
        if (Vector3DotProduct(wall-eye,cam.target-eye)<=.15f) { return; }
        Vector2 pin=GetWorldToScreenEx(wall,cam,width,height);
        if (pin.x<0 || pin.x>width || pin.y<0 || pin.y>height || !ClearSight(eye,wall)) { return; }
        x=Clamp((pin.x-ox)/scaleUI-92,4-ox/scaleUI,1092+ox/scaleUI);
        y=Clamp((pin.y-oy)/scaleUI-46,6-oy/scaleUI,550+oy/scaleUI);
    }
    float alpha=h.repair<100?1.f:1-Smooth(1.45f,2.f,since);
    Color fill=h.repair==100?teal:gold;
    Box(x,y,184,38,Fade(ink,.91f*alpha));
    Label(x+8,y+2,h.repair==100?"庇护所已修好":"庇护所修理度",16,Fade(paper,alpha));
    Label(x+135,y+2,TextFormat("%d%%",int(h.repair)),16,Fade(fill,alpha));
    Box(x+7,y+24,170,8,Fade({79,83,87,255},alpha));
    float widthDone=1.7f*lodge.displayRepair;
    if (widthDone>0) { Box(x+7,y+24,widthDone,8,Fade(fill,alpha)); }
    if (since<.52f)
    {
        float last=fmaxf(0,1.7f*(int(h.repair)-10));
        if (widthDone>last) { Box(x+7+last,y+24,widthDone-last,8,Fade(ivory,1-Smooth(.12f,.52f,since))); }
    }
    for (int i=1;i<10;++i) { Box(x+7+i*17,y+24,1,8,Fade(ink,.72f*alpha)); }
}

void DrawFieldCampHUD(const ClimbSession& play)
{
    const auto& f=fieldCamp;
    const auto& lodge=f.lodges[f.focus];
    const auto& h=lodge.hut;
    if (!play.locked || run.falling || run.aid.nearby || play.cameraLift>.05f) { return; }
    bool pick=run.selectedSlot==SlotPick;
    if (f.nearHut && !run.sheltered)
    {
        bool finishing=pick && h.repair==100 && GetTime()-lodge.impact<2. &&
            Vector3DotProduct(lodge.hitPoint-play.camera.position,play.camera.target-play.camera.position)>0;
        DrawRepairBar(play,lodge,f.repair || finishing);
    }
    bool fuel=run.selectedSlot==SlotFire || run.selectedSlot==SlotWood;
    if (pick || (run.sheltered && run.selectedSlot==SlotFire))
    {
        Vector2 center=UIPos(640,360);
        Color tint=f.repair || f.stove?gold:paper;
        DrawCircleV(center,4*scaleUI,ink);
        DrawCircleV(center,2.4f*scaleUI,tint);
        DrawRing(center,9*scaleUI,10.5f*scaleUI,0,360,28,tint);
    }
    const char* hint=nullptr;
    Color color=teal;
    if (f.pickup>=0 && f.pickup<int(OnlineClient().Drops().size()) && !f.repair && !(f.stove && fuel))
    {
        auto item=OnlineClient().Drops()[f.pickup].item;
        bool full=run.items[item]>=limit[item];
        hint=full?TextFormat("%s   已达上限",supplies[item]):TextFormat("%s   拾取 %s",Shortcut(ActUse),supplies[item]);
        if (full) { color=muted; }
    }
    else if (run.sheltered)
    {
        if (GetTime()-lodge.refuel<1.65) { hint="炉火 +45 秒    全员取暖"; color=gold; }
        else if (f.stove)
        {
            hint=fuel?TextFormat("%s  添加燃料    生火包 -1",Shortcut(ActUseSlot)):"选中生火包或添柴，对准炉子";
            color=gold;
        }
        else if (lodge.seconds<=0 && fuel) { hint="瞄准炉子添加燃料"; }
    }
    else if (f.nearHut)
    {
        Vector3 sign{h.x,h.y+2,h.z};
        Vector3 view=Vector3Normalize(play.camera.target-play.camera.position);
        if (Vector3DotProduct(view,Vector3Normalize(sign-play.camera.position))>.38f || f.repair)
        {
            if (h.repair<100)
            {
                hint=f.repair?TextFormat("长按 %s 修理",Shortcut(ActUseSlot)):
                    (pick?"靠近并瞄准庇护所":"选中镐子修理");
                color=GetTime()-lodge.impact<.22?paper:gold;
            }
            else { hint="庇护所已开放   进屋避风雪"; }
        }
    }
    if (!hint) { return; }
    float w=MeasureTextEx(uiFont,hint,18,1).x+38;
    Tile(640-w*.5f,410,w,41);
    CenterText(640,420,hint,18,color);
    // 旧提示下的细条改成屋前独立的十格进度条，避免重复显示。
    // if (f.nearHut && h.repair<100 && (f.repair || f.pickup<0))
    //     Meter(640-w*.5f+8,445,w-16,float(h.repair)*.01f,color);
}
