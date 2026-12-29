#include "Trial.h"
#include "Controls.h"
#include "Climb.h"
#include "Landscape.h"
#include "MountainUI.h"
#include "raymath.h"
#include "rlgl.h"
#include <cmath>

const TrialArea trialAreas[5]={
    {},{},
    {10,"双岩跌水谷","沿溪观察岩柱间的两级跌水和觅食的旱獭。",0,19,34,60,2.4f},
    {15,"沉月湖湾","从东岸看秋林倒影、薄冰和湖畔的白鹭。",-32,1,30,63,-1.5f},
    {20,"悬冰川前缘","隔着融池观察蓝冰塔、冰裂缝与岩羊。",1,66,47,112,2.6f}
};
int trialRequest=-1;
bool trialPaymentFailed=false;
Vector3 trialSign{};
static RenderTexture2D board{};

bool DrawTrialConfirm(int id,bool& open)
{
    const auto& area=trialAreas[id];
    DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),{4,13,23,187});
    MenuPanel(338,151,604,418,Banner::Summit,90,0);
    DrawPrint(id,RectUI(345,158,590,79),Fade(ivory,.22f));
    SymbolUI(PeakIcon,377,188,35,gold);
    Label(429,188,TextFormat("%s    /    单次试玩",routes[id].name),30,paper);
    Label(378,249,area.view,20,teal);
    Label(378,291,TextFormat("可自由漫游，%s仅可在围栏外观察。",area.name),18,paper);
    Label(378,324,"试玩不计委托、图鉴、登顶和解锁进度，不发放奖励。",18,muted);
    Label(378,356,"山中物资变化和标记仅本局有效，再次试玩需重新购票。",17,muted);
    Box(378,397,524,1,Fade(muted,.32f));
    GoldCoin(392,433,12);
    Label(418,420,TextFormat("试玩票  %d 金币",area.price),21,gold);
    Label(678,422,TextFormat("支付后剩余  %d 金币",coins-area.price),19,paper);
    if (Button(378,477,192,54,"取消") || MenuBack()) { open=false; }
    else if (Button(585,477,317,54,"确认支付并试玩",true,coins>=area.price))
    {
        // 这里只提交本次请求，加载成功后才扣费。
        trialRequest=id;
        open=false;
        return true;
    }
    return false;
}

bool InTrialArea(float x,float z)
{
    if (!run.trial) { return false; }
    const auto& a=trialAreas[mountain];
    float s=startZ-z;
    return x>=a.left && x<=a.right && s>=a.entry && s<=a.end;
}

bool TrialLookout(float x,float z,float radius)
{
    // 场景生成时还没扣票，以永久解锁状态判断。只留出路牌到水边的视线。
    if (MountainUnlocked(mountain)) { return false; }
    const auto& a=trialAreas[mountain];
    float distance=startZ-z-a.entry;
    if (distance< -8-radius || distance>16+radius) { return false; }
    float center=Lerp(a.signX,WaterAt(startZ-a.entry-14).x,Smooth(0,14,distance));
    return fabsf(x-center)<2.6f+radius;
}

bool NearTrialSign(float x,float z)
{
    return run.trial && hypotf(x-trialSign.x,z-trialSign.z)<3.7f &&
           fabsf(LayerHeight(x,z,run.footY)+1.4f-trialSign.y)<2.8f;
}

static Vector3 FenceFoot(float x,float s)
{
    float z=startZ-s;
    Vector3 slope;
    float y=SurfaceAt(x,z,slope);
    if (InWater(x,z)) { y=fmaxf(y,WaterAt(z).level); }
    return {x,y,z};
}

void BuildTrialArea(std::vector<Mesh>& meshes,std::vector<int>& kinds)
{
    const auto& a=trialAreas[mountain];
    // 低绳与碰撞共用边界，四周都能看进景区，外侧保留绕行路线。
    std::vector<Vector3> posts;
    auto edge=[&](float x,float s,float dx,float ds)
    {
        int count=int(ceilf(hypotf(dx,ds)/1.65f));
        for (int i=0;i<count;i++)
        {
            float t=float(i)/count;
            Vector3 p=FenceFoot(x+dx*t,s+ds*t);
            posts.push_back(p);
            Block(p-Vector3{0,1.1f,0},.055f,2.05f,.055f);
        }
    };
    edge(a.left,a.entry,a.right-a.left,0);
    edge(a.right,a.entry,0,a.end-a.entry);
    edge(a.right,a.end,a.left-a.right,0);
    edge(a.left,a.end,0,a.entry-a.end);
    Vector3 foot=FenceFoot(a.signX,a.entry-.45f);
    trialSign=foot+Vector3{0,1.41f,0};
    Block(foot-Vector3{0,.52f,0},.086f,1.97f,.086f);
    Block(trialSign-Vector3{0,.42f,0},.98f,.84f,.09f);
    rocks.push_back({foot.x,foot.z,.36f});
    meshes.push_back(FinishMesh()); kinds.push_back(2);
    for (size_t i=0;i<posts.size();i++)
    {
        Vector3 p=posts[i]+Vector3{0,.74f,0},q=posts[(i+1)%posts.size()]+Vector3{0,.74f,0};
        Vector3 strip{0,.072f,0};
        Face(p,q,p+strip); Face(p+strip,q,q+strip);
        Face(p+strip,q,p); Face(q+strip,q,p+strip);
        Block(posts[i]+Vector3{0,.85f,0},.06f,.085f,.06f);
    }
    meshes.push_back(FinishMesh()); kinds.push_back(3);
#ifndef SNOW_TERRAIN_BAKER
    // 预计算只生成路牌位置和围栏，文字纹理由玩家端使用本地字体绘制。
    PrepareTrialBoard();
#endif
}

void PrepareTrialBoard()
{
    const auto& a=trialAreas[mountain];
    // 路牌文字在加载时绘制一次，进山后作为贴在木板上的实体标识参与深度测试。
    board=LoadRenderTexture(576,240);
    if (!IsRenderTextureValid(board)) { return; }
    BeginTextureMode(board);
    ClearBackground({20,37,43,255});
    DrawRectangleLinesEx({7,7,562,226},5,gold);
    DrawRectangle(9,9,558,17,gold);
    auto line=[](const char* s,float y,float size,Color color)
    {
        float width=MeasureTextEx(uiFont,s,size,2).x;
        DrawTextEx(uiFont,s,{288-width*.5f,y},size,2,color);
    };
    line(a.name,45,53,paper);
    line("未解锁   /   请勿进入",130,44,gold);
    EndTextureMode();
    SetTextureFilter(board.texture,TEXTURE_FILTER_BILINEAR);
}

void DrawTrialSign(int& triangles,float daylight)
{
    if (!run.trial || !IsRenderTextureValid(board)) { return; }
    Vector3 extent{1,.5f,.2f};
    triangles+=2;
    if (!InFrustum({trialSign-extent,trialSign+extent})) { return; }
    Vector3 p=trialSign+Vector3{0,0,.102f};
    unsigned char light=(unsigned char)(131+124*daylight);
    rlSetTexture(board.texture.id);
    rlBegin(RL_QUADS);
    rlColor4ub(light,light,light,255);
    rlTexCoord2f(0,1); rlVertex3f(p.x-.94f,p.y+.39f,p.z);
    rlTexCoord2f(0,0); rlVertex3f(p.x-.94f,p.y-.39f,p.z);
    rlTexCoord2f(1,0); rlVertex3f(p.x+.94f,p.y-.39f,p.z);
    rlTexCoord2f(1,1); rlVertex3f(p.x+.94f,p.y+.39f,p.z);
    rlEnd();
    rlSetTexture(0);
}

void ReleaseTrialSign()
{
    if (board.id) { UnloadRenderTexture(board); board={}; }
}

bool DrawTrialNotice()
{
    DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),{4,13,23,157});
    MenuPanel(365,199,550,322,Banner::Survey,96,.11f);
    SymbolUI(LockIcon,412,240,40,gold);
    Label(468,241,trialAreas[mountain].name,30,paper);
    Label(412,309,"场景暂未解锁，试玩期间无法进入此区域。",20,paper);
    const char* condition=mountain==2?"雾杉峰和银脊山均达成 BEST END 后开放":
        TextFormat("%s达成 BEST END 后开放",routes[mountain-1].name);
    Label(412,353,condition,18,teal);
    return Button(476,422,328,54,"继续漫游",true) || MenuBack() || Pressed(ActConfirm);
}
