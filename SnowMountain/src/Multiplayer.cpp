#include "Multiplayer.h"
#include "BaseShop.h"
#include "Climb.h"
#include "Climbers.h"
#include "Outfit.h"
#include "MountainScene.h"
#include "Settings.h"
#include "Wind.h"
#include "SnowNet/RoomClient.h"
#include <algorithm>
#include <chrono>
#include <string>
#include <thread>
#include <vector>

bool multiplayer=false;
int onlinePack[6]={};
const char* onlineEffects[]={"体力 +32","体力 +18","火堆附近加快体力恢复","可穿脱，不计算失温","V  指示峰顶方位","L  照明，不耗电"};

namespace
{
using snow::net::State;
snow::net::RoomClient client;
enum class Page { Server, Mountains, Rooms, Name, Kit };
Page page=Page::Server;
int singleChoice=0,room=0,roomPage=0,memberPage=0;
snow::net::Appearance savedLook,draftLook;
std::string draftName;
std::string address="127.0.0.1:27850",nickname,notice;
constexpr int roomsPerPage=20,membersPerPage=6;
bool reconnectPanel=false,relockMouse=false;
double restoredUntil=0;

// 随包字体是单机文案的子集。仅在联机时加载系统字库，原字体保留到切回单机。
Font soloFont{};
unsigned char* fontBytes=nullptr;
int fontSize=0;
void UseFont(Font font)
{
    uiFont=font;
    auto atlas=font.texture;
    if (atlas.id && atlas.id!=GetFontDefault().texture.id)
    {
        SetTextureFilter(atlas,TEXTURE_FILTER_BILINEAR);
        SetShapesTexture(atlas,{atlas.width-2.f,atlas.height-2.f,1,1});
    }
}

void LoadOnlineFont()
{
    for (auto file:{"C:/Windows/Fonts/Deng.ttf","C:/Windows/Fonts/simhei.ttf","C:/Windows/Fonts/msyh.ttc"})
    {
        if (FileExists(file)) { fontBytes=LoadFileData(file,&fontSize); }
        if (fontBytes) { break; }
    }
    if (!fontBytes) { return; }
    std::vector<int> chars;
    for (int i=0;i<uiFont.glyphCount;++i) { chars.push_back(uiFont.glyphs[i].value); }
    for (char32_t ch:U"房号闲彼名免好务器址端昵称符粘者己申其他据联致同步岸阵雨登山者造型头部冲锋衣裤子鞋短发侧分髻卷络腮胡轻量拼色连帽绗缝长款直筒工装束脚护膝宽松越野靴高帮雪地徒步一键随机恢复上次独立选择和颜眉须五官成套切换拖动旋转身全细节填写仅限保存继续取消修改确认无法写入三脚架定时合影进入镜头站位剩余秒原图带导出显示隐藏自己失败成功本机没有标签照昵称本次键使用镜头队友正在请走入画幅内外定时合影文件夹份到人部多请确认拍摄我的机位附近合影已在画幅内架设收回预览创建网络连接中断恢复等待原地保留席位尝试次立即重试放弃重连退出本局剩余秒正在高延迟稳定失效关闭超时重新选房异常稍后服务器数据无效或版本致响应可用名额已满离开断线位置背包地图标记不变当前进度自动第将较有为与检查场景加载请选择山脉存在更换有效字符作为")
    {
        if (ch && std::find(chars.begin(),chars.end(),int(ch))==chars.end()) { chars.push_back(int(ch)); }
    }
    Font font=LoadFontFromMemory(".ttf",fontBytes,fontSize,54,chars.data(),int(chars.size()));
    if (!font.texture.id || font.texture.id==GetFontDefault().texture.id) { return; }
    soloFont=uiFont;
    UseFont(font);
}

// 昵称按当前输入或同房名单取字，避免加载整套中文字库。
Font nameFont{};
std::string visibleNames;
void PrepareNames(const std::string& names)
{
    if (names==visibleNames) { return; }
    visibleNames=names;
    if (nameFont.texture.id) { UnloadFont(nameFont); nameFont={}; }
    if (names.empty()) { return; }
    nameFont=MakeNicknameFont(names);
}
}

Font MakeNicknameFont(const std::string& names)
{
    if (!fontBytes || names.empty()) { return {}; }
    int count=0;
    int* codes=LoadCodepoints(names.c_str(),&count);
    std::vector<int> chars={'?'};
    for (int i=0;i<count;i++)
    {
        if (std::find(chars.begin(),chars.end(),codes[i])==chars.end()) { chars.push_back(codes[i]); }
    }
    UnloadCodepoints(codes);
    Font font=LoadFontFromMemory(".ttf",fontBytes,fontSize,42,chars.data(),int(chars.size()));
    if (font.texture.id==GetFontDefault().texture.id) { return {}; }
    if (font.texture.id) { SetTextureFilter(font.texture,TEXTURE_FILTER_BILINEAR); }
    return font;
}

namespace
{
void DrawName(float x,float y,const std::string& name,float size)
{
    DrawTextEx(nameFont.texture.id?nameFont:uiFont,name.c_str(),UIPos(x,y),size*scaleUI,scaleUI,paper);
}

void Connect()
{
    auto split=address.find(':');
    auto port=split==std::string::npos?snow::net::defaultPort:snow::net::ParsePort(address.substr(split+1));
    page=Page::Server;
    notice.clear();
    if (!client.Connect(address.substr(0,split).c_str(),port)) { notice=client.Error(); }
}

// 单行输入，退格按 UTF-8 字符删除。中文昵称也可以直接从输入法粘贴。
void ReadInput(std::string& value,bool server)
{
    bool ctrl=IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
    if (IsKeyPressed(KEY_DELETE)) { value.clear(); }
    if (!value.empty() && (IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)))
    {
        size_t last=value.size()-1;
        while (last && (value[last]&0xc0)==0x80) { --last; }
        value.resize(last);
    }
    auto append=[&](int ch)
    {
        if (ch<32 || ch==127 || ch>0x10ffff) { return; }
        if (server && (value.size()>=21 || !((ch>='0' && ch<='9') || ch=='.' || ch==':'))) { return; }
        if (!server && GetCodepointCount(value.c_str())>=12) { return; }
        int length=0;
        const char* bytes=CodepointToUTF8(ch,&length);
        value.append(bytes,length);
    };
    if (ctrl && IsKeyPressed(KEY_V))
    {
        const char* p=GetClipboardText();
        if (p && *p)
        {
            value.clear();
            for (int i=0;*p && i<64;i++)
            {
                int bytes=0;
                append(GetCodepointNext(p,&bytes));
                p+=bytes;
            }
        }
    }
    for (int ch=GetCharPressed();ch;ch=GetCharPressed()) { if (!ctrl) { append(ch); } }
}

bool Full(int choice)
{
    const auto& list=client.Rooms()[choice];
    return room>=int(list.size()) || list[room].Full();
}

void DrawRooms(int choice)
{
    const auto& list=client.Rooms()[choice];
    int pages=std::max(1,(int(list.size())+roomsPerPage-1)/roomsPerPage);
    roomPage=std::clamp(roomPage-int(GetMouseWheelMove()),0,pages-1);
    if (Button(70,56,148,48,"返回选山") || IsKeyPressed(KEY_ESCAPE))
    {
        notice.clear();
        page=Page::Mountains;
        return;
    }
    Label(255,37,routes[choice].name,42);
    Label(258,92,TextFormat("多人模式    /    %s",MountainPopulation(choice)),20,teal);
    Label(70,138,notice.empty()?"选择房间，准备完成后加入":notice.c_str(),20,notice.empty()?paper:gold);
    const int first=roomPage*roomsPerPage;
    for (int i=0;i<roomsPerPage && first+i<int(list.size());++i)
    {
        const auto info=list[first+i];
        bool full=info.Full();
        float x=70.f+289*(i%4),y=181.f+84*(i/4);
        Rectangle card=RectUI(x,y,273,72);
        bool hover=!full && UIHit(card);
        Color tint=full?muted:info.players?gold:teal;
        Tile(x,y,273,72);
        if (hover) { DrawRectangleRoundedLinesEx(card,.12f,8,2*scaleUI,paper); }
        Label(x+16,y+10,TextFormat("%02d 号房",first+i+1),23,full?muted:paper);
        const char* status=full?"已满":info.players?"攀登中":"空闲";
        if (info.held) { status=TextFormat(full?"已满  保留 %d":"保留 %d 席",info.held); }
        Label(x+16,y+40,status,16,tint);
        CenterText(x+205,y+14,TextFormat("%d / %d",info.players,info.capacity),21,tint);
        Box(x+156,y+47,98,4,panel);
        if (info.held) { Box(x+156,y+47,98.f*(info.players+info.held)/info.capacity,4,Fade(gold,.48f)); }
        if (info.players) { Box(x+156,y+47,98.f*info.players/info.capacity,4,tint); }
        if (hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        {
            uiClick.store(true);
            room=first+i;
            // 原先选房后再填昵称。现在进入多人时已经确认，选房直接配装。
            // page=Page::Name;
            page=Page::Kit;
            notice.clear();
        }
    }
    if (pages>1)
    {
        if (Button(416,623,128,46,"上一页",false,roomPage>0)) { --roomPage; }
        CenterText(640,633,TextFormat("%d / %d",roomPage+1,pages),22,paper);
        if (Button(736,623,128,46,"下一页",false,roomPage+1<pages)) { ++roomPage; }
    }
    else { CenterText(640,638,"人数实时更新    /    仅同一座山的同一房间内可见彼此名单",18,muted); }
}

void DrawKit(int choice)
{
    // 准备期间收到新目录时，先核对原房号，再读取人数和容量。
    if (room>=int(client.Rooms()[choice].size()))
    {
        notice="原房间已关闭，请重新选房";
        page=Page::Rooms;
        return;
    }
    if (Button(70,54,148,48,"返回房间") || IsKeyPressed(KEY_ESCAPE)) { page=Page::Rooms; return; }
    Label(252,37,"出发背包",40);
    Label(255,88,TextFormat("%s    /    %02d 号房",routes[choice].name,room+1),20,teal);
    PrepareNames(nickname);
    DrawName(563,57,nickname,24);
    Label(70,139,"物资免费，携带不计负重。停下即可恢复体力。",20,muted);
    const auto& info=client.Rooms()[choice][room];
    CenterText(1050,615,TextFormat("房间人数   %d / %d",info.players,info.capacity),20,teal);
    for (int i=0;i<6;i++)
    {
        float x=70.f+388*(i%3),y=180.f+184*(i/3);
        int& count=onlinePack[i];
        Tile(x,y,364,166);
        Color tint=count?accents[i]:muted;
        ShopIcon(i,x+23,y+23,49,tint);
        Label(x+93,y+18,supplies[i],26,tint);
        Label(x+93,y+55,onlineEffects[i],17,paper);
        Box(x+22,y+87,320,1,Fade(muted,.3f));
        if (i<3)
        {
            if (Button(x+22,y+102,64,44,"-",false,count>0)) { --count; }
            CenterText(x+182,y+112,TextFormat("携带  %d",count),20,tint);
            if (Button(x+278,y+102,64,44,"+",false,count<limit[i])) { ++count; }
        }
        else if (Button(x+22,y+102,320,44,count?"已携带":"携带",count!=0)) { count=1-count; }
    }
    if (Button(70,600,157,51,"全部携带")) { std::copy_n(limit,6,onlinePack); }
    if (Button(241,600,128,51,"清空")) { std::fill_n(onlinePack,6,0); }
    bool full=Full(choice);
    const char* fullTip=info.held?"房间已满，有席位为断线玩家保留":"房间已满，请更换房间";
    CenterText(640,550,full?fullTip:"本局不消耗单机物资，不记录单机进度",18,full?gold:muted);
    if (Button(466,590,348,68,full?"更换房间":"准备好并加入",true))
    {
        if (full) { page=Page::Rooms; }
        else if (!client.Join(choice,room,nickname,savedLook)) { notice=client.Error(); }
    }
}
}

void OpenMultiplayer(int choice)
{
    singleChoice=choice;
    multiplayer=true;
    SetWindowState(FLAG_WINDOW_ALWAYS_RUN);
    LoadOnlineFont();
    std::copy_n(limit,6,onlinePack);
    // 原来直接 Connect()。先在本地选择外观，确认后再连接服务器。
    savedLook=LoadOutfit();
    EditOnlineProfile();
}

void EditOnlineProfile()
{
    page=Page::Name;
    draftName=nickname;
    draftLook=savedLook;
    notice.clear();
}

void ExitMultiplayer(int& choice)
{
    client.Disconnect();
    ClearWindowState(FLAG_WINDOW_ALWAYS_RUN);
    nickname.clear();
    multiplayer=false;
    choice=singleChoice;
}

double OnlineSeconds() { return client.WorldSeconds(); }
const snow::net::RoomWorld& OnlineWorld() { return client.World(); }

int OnlineSpawnSlot()
{
    for (const auto& member:client.Players()) { if (member.id==client.Self()) { return member.slot; } }
    return 0;
}

Font RoomNameFont() { return nameFont.texture.id?nameFont:uiFont; }

void UpdateRoomPlayers(const ClimbSession& play)
{
    if (client.Status()!=State::InRoom) { return; }
    // 全房成员共用一张昵称字图，只有名单变化才重建，翻页也不用替换纹理。
    static unsigned prepared=0;
    if (prepared!=client.RosterRevision())
    {
        prepared=client.RosterRevision();
        std::string names;
        for (const auto& member:client.Players()) { names+=member.name; }
        PrepareNames(names);
    }
    SyncClimbers(client,play);
}

void ShutdownMultiplayer()
{
    UnloadOutfitPreview();
    ClearClimbers();
    client.Disconnect();
    PrepareNames("");
    if (soloFont.texture.id)
    {
        Font old=uiFont;
        UseFont(soloFont);
        soloFont={};
        UnloadFont(old);
    }
    if (fontBytes) { UnloadFileData(fontBytes); fontBytes=nullptr; }
}

bool UpdateMultiplayer()
{
    if (!multiplayer)
    {
        // 上一帧已提交完毕，此时才能释放多人菜单用过的字体。
        if (fontBytes) { ShutdownMultiplayer(); }
        return true;
    }
    auto before=client.Status();
    client.Update();
    // 初次连接进入选山。离线选山后重新连上则直接显示刚选中的山的房间列表。
    if (before==State::Connecting && client.Status()==State::Lobby && page!=Page::Rooms) { page=Page::Mountains; }
    if (before==State::Reconnecting && client.Status()==State::InRoom)
    {
        // 场景和本地玩家仍在原地，只丢弃断线前的插值样本，立即发一次当前姿态。
        ClearClimbers();
        restoredUntil=GetTime()+3;
        if (reconnectPanel && relockMouse) { DisableCursor(); }
        reconnectPanel=false;
    }
    // 只在拒绝回包到达时退回列表。下次选房仍可使用原来的配装。
    if (before==State::Joining && client.Status()==State::Lobby)
    {
        notice=client.Error();
        page=Page::Rooms;
    }
    if (client.Status()==State::Offline && page!=Page::Server && page!=Page::Name &&
        (page!=Page::Mountains || before!=State::Offline))
    {
        notice=client.Error();
        // 原 page=Page::Server 会要求玩家重新确认地址，断线后保留当前选山。
        page=Page::Mountains;
    }
    // 旧版只允许 InRoom，瞬断会直接进入 ReturnToMenu 并清空本局。
    return screen==Menu || client.Status()==State::InRoom || client.Status()==State::Reconnecting;
}

bool DrawReconnectFrame()
{
    if (client.Status()!=State::Reconnecting) { return false; }
    if (!reconnectPanel)
    {
        reconnectPanel=true;
        relockMouse=IsCursorHidden();
        if (relockMouse) { EnableCursor(); }
        walking.store(0);
        windLevel.store(0);
        brookGain.store(0);
        WildernessSound(0,0,0,0);
    }
    // 保持原画面状态与本局数据，不重新加载山体。只绘制恢复面板，网络仍由主循环轮询。
    BeginDrawing();
    ClearBackground({11,26,40,255});
    DrawRectangleGradientV(0,0,GetScreenWidth(),GetScreenHeight(),{23,44,65,255},{8,19,32,255});
    LayoutUI();
    UpdateRenderPanel(false);
    Tile(360,167,560,386);
    SymbolUI(PeakIcon,615,189,50,gold);
    CenterText(640,256,"连接中断，正在重连",30,paper);
    CenterText(640,306,TextFormat("%s   /   %02d 号房     第 %d 次尝试",routes[client.Mountain()].name,
        client.Room()+1,std::max(1,client.Attempts())),19,teal);
    int left=client.SecondsLeft();
    CenterText(640,354,TextFormat("本局进度保留中     剩余 %d 秒",left),17,muted);
    Box(414,397,452,5,panel);
    Box(414,397,452.f*left/snow::net::reconnectSeconds,5,teal);
    bool retry=Button(414,442,210,55,"R   立即重试",true,client.WaitingToRetry()) || IsKeyPressed(KEY_R);
    bool cancel=Button(643,442,223,55,"Esc   放弃重连") || IsKeyPressed(KEY_ESCAPE);
    CenterText(640,514,"放弃重连将退出本局",15,muted);
    EndDrawing();
    if (cancel)
    {
        client.Disconnect();
        page=Page::Mountains;
        notice="已放弃重连";
        reconnectPanel=false;
    }
    else if (retry) { client.RetryNow(); }
    return true;
}

bool LoadOnlineMountain(MountainScene& world,int choice)
{
    if (client.Status()!=State::InRoom || client.Mountain()!=choice) { return false; }
    bool loaded=false;
    {
        // 场景加载会阻塞主循环。只在此期间由后台线程独占 ENet，返回菜单前已停止。
        std::jthread keepAlive([](std::stop_token stop)
        {
            while (!stop.stop_requested())
            {
                client.Update();
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        });
        loaded=world.Load(choice);
    }
    return loaded && (client.Status()==State::InRoom || client.Status()==State::Reconnecting);
}

void LeaveOnlineRoom(bool loadFailed)
{
    ClearClimbers();
    reconnectPanel=false;
    restoredUntil=0;
    if (client.Status()==State::InRoom) { client.Leave(); }
    if (client.Status()==State::Reconnecting) { client.Disconnect(); }
    // 服务器重启后可能已连回大厅，也可能仍离线。两种情况均在选山页结束本局。
    if (client.Status()==State::Offline || client.Status()==State::Lobby)
    {
        page=Page::Mountains;
        if (!client.Error().empty()) { notice=client.Error(); }
        else if (loadFailed) { notice="场景加载失败，已退出房间"; }
        return;
    }
    page=Page::Rooms;
    notice=loadFailed?"场景加载失败，已退出房间":"";
}

bool PickingOnlineMountain() { return page==Page::Mountains; }

void EditServer()
{
    client.Disconnect();
    page=Page::Server;
    notice.clear();
}

void BrowseRooms()
{
    roomPage=0;
    notice.clear();
    // 断线后沿用上次地址和昵称，只获取新目录，不自动加入原房。
    if (client.Status()==State::Offline)
    {
        Connect();
        if (client.Status()==State::Offline) { page=Page::Mountains; return; }
    }
    page=Page::Rooms;
}

void DrawRoomEntry(int choice)
{
    const bool offline=client.Status()==State::Offline;
    const char* hint=offline?"选择山脉可重新连接服务器":"所有山脉均已开放    /    选择山脉查看房间";
    if (!notice.empty()) { hint=notice.c_str(); }
    CenterText(640,568,hint,17,offline || !notice.empty()?gold:muted);
    const char* label=offline?"重新连接    /    %s":"查看房间    /    %s";
    if (Button(469,596,342,67,TextFormat(label,routes[choice].name),true)) { BrowseRooms(); }
}

const char* MountainPopulation(int id)
{
    if (client.Status()!=State::Lobby) { return "服务器未连接"; }
    return TextFormat("%d 间房    %d 人在线",int(client.Rooms()[id].size()),client.Population()[id]);
}

static void DrawProfile(int& choice)
{
    ReadInput(draftName,false);
    PrepareNames(draftName);
    Label(69,39,"登山者造型",38);
    if (Button(737,37,170,48,"多人相册")) { journalOpen=true; }
    Label(299,54,"MULTIPLAYER    /    01",17,teal);
    Tile(516,115,696,542);
    Label(542,137,"本次昵称",19,teal);
    Label(680,139,"1 至 12 个字符    /    Ctrl + V 粘贴",16,muted);
    Box(542,168,519,51,panel);
    DrawName(558,180,draftName,24);
    if (int(GetTime()*2)%2==0)
    {
        float cursor=MeasureTextEx(RoomNameFont(),draftName.c_str(),24,1).x;
        Box(560+cursor,180,2,25,teal);
    }
    if (Button(1072,168,109,51,"清空")) { draftName.clear(); }
    DrawOutfit(draftLook,savedLook);
    bool valid=snow::net::ValidNickname(draftName);
    const char* hint=!notice.empty()?notice.c_str():!valid && !draftName.empty()?"昵称无效":
        "确认后保存造型和颜色，昵称仅限本次。";
    Label(542,557,hint,16,notice.empty()?muted:gold);
    if (Button(542,587,166,49,"取消") || IsKeyPressed(KEY_ESCAPE))
    {
        if (client.Status()==State::Lobby) { page=Page::Mountains; }
        else { ExitMultiplayer(choice); }
        return;
    }
    if (Button(724,587,457,49,"确认并选山",true,valid) || (valid && IsKeyPressed(KEY_ENTER)))
    {
        // 初次使用默认造型也保存，后续可直接复用。保存失败时允许再次确认，仅用于本次。
        if (!SaveOutfit(draftLook) && notice.empty())
        {
            notice="造型保存失败，再次确认仅本次使用";
            return;
        }
        nickname=draftName;
        savedLook=draftLook;
        notice.clear();
        if (client.Status()==State::Lobby) { page=Page::Mountains; }
        else { Connect(); }
    }
}

bool DrawOnlineMenu(int& choice)
{
    DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),{7,19,31,115});
    auto state=client.Status();
    if (state==State::Joining || state==State::Leaving || state==State::Connecting)
    {
        Tile(376,232,528,220);
        CenterText(640,278,state==State::Connecting?"正在连接服务器":state==State::Joining?"正在加入房间":"正在离开房间",30,paper);
        CenterText(640,328,address.c_str(),19,teal);
        bool fromMountain=state==State::Connecting && page==Page::Rooms;
        if (Button(531,373,218,49,state==State::Connecting && !fromMountain?"更换服务器":"取消连接") || IsKeyPressed(KEY_ESCAPE))
        {
            if (fromMountain)
            {
                client.Disconnect();
                page=Page::Mountains;
            }
            else { EditServer(); }
        }
        return false;
    }
    // 只有收到服务器的同房名单才开始加载，准备页不占用房间名额。
    if (state==State::InRoom)
    {
        memberPage=0;
        CenterText(640,330,TextFormat("已加入   %s    /    %02d 号房",routes[choice].name,room+1),28,teal);
        return true;
    }
    if (page==Page::Name)
    {
        DrawProfile(choice);
        // 人物预览已在 EndBlendMode 提交，离开造型页即可释放离屏缓冲。
        if (!multiplayer || page!=Page::Name) { UnloadOutfitPreview(); }
        return false;
    }
    if (page==Page::Rooms) { DrawRooms(choice); return false; }
    if (page==Page::Kit) { DrawKit(choice); return false; }

    /* 旧版把选房后的昵称输入与服务器共用一个弹窗。昵称现在在 DrawProfile 编辑。
    bool server=page==Page::Server;
    std::string& field=server?address:nickname;
    ReadInput(field,server);
    Tile(333,156,614,395);
    Label(378,194,server?"多人服务器":TextFormat("%s    /    %02d 号房",routes[choice].name,room+1),32);
    Label(380,252,server?"IPv4 地址和端口":"本次昵称    /    1 至 12 个字符",19,teal);
    Box(378,289,519,65,panel);
    if (server) { Label(395,307,field.c_str(),25); }
    else { PrepareNames(nickname); DrawName(395,307,nickname,25); }
    if (int(GetTime()*2)%2==0)
    {
        Font font=server || !nameFont.texture.id?uiFont:nameFont;
        Box(398+MeasureTextEx(font,field.c_str(),25,1).x,306,2,28,teal);
    }
    if (Button(812,299,75,44,"清空")) { field.clear(); }
    const char* hint="直接输入或按 Ctrl + V 粘贴";
    if (server && !client.Error().empty()) { hint=client.Error().c_str(); }
    if (server && !notice.empty()) { hint=notice.c_str(); }
    if (!server && !field.empty() && !snow::net::ValidNickname(field)) { hint="昵称无效"; }
    if (!server && Full(choice)) { hint="房间已满，请更换房间"; }
    Label(380,371,hint,18,muted);
    if (Button(378,443,174,55,server?"单人模式":"更换房间") || IsKeyPressed(KEY_ESCAPE))
    {
        if (server) { ExitMultiplayer(choice); }
        else { page=Page::Rooms; }
        return false;
    }
    bool valid=server?!address.empty():!Full(choice) && snow::net::ValidNickname(nickname);
    if (Button(568,443,329,55,server?"连接服务器":"选择物资",true,valid) || (valid && IsKeyPressed(KEY_ENTER)))
    {
        if (server) { Connect(); }
        else { page=Page::Kit; }
    }
    */
    ReadInput(address,true);
    Tile(333,156,614,395);
    Label(378,194,"多人服务器",32);
    Label(380,252,"IPv4 地址和端口",19,teal);
    Box(378,289,519,65,panel);
    Label(395,307,address.c_str(),25);
    if (int(GetTime()*2)%2==0)
    {
        Box(398+MeasureTextEx(uiFont,address.c_str(),25,1).x,306,2,28,teal);
    }
    if (Button(812,299,75,44,"清空")) { address.clear(); }
    const char* hint=notice.empty()?client.Error().c_str():notice.c_str();
    Label(380,371,*hint?hint:"直接输入或按 Ctrl + V 粘贴",18,muted);
    if (Button(378,443,174,55,"返回造型") || IsKeyPressed(KEY_ESCAPE))
    {
        EditOnlineProfile();
        return false;
    }
    if (Button(568,443,329,55,"连接服务器",true,!address.empty()) || (!address.empty() && IsKeyPressed(KEY_ENTER))) { Connect(); }
    return false;
}

void DrawRoomStatus(float x,float y)
{
    Tile(x,y,274,66);
    Label(x+15,y+9,TextFormat("%02d 号房     %d / %d 人",client.Room()+1,int(client.Players().size()),
        client.Rooms()[client.Mountain()][client.Room()].capacity),19,teal);
    unsigned ping=client.PingMs();
    bool waiting=client.SyncAge()>2.4;
    bool slow=ping>250;
    CenterText(x+220,y+10,ping?TextFormat("%u ms",ping):"-- ms",15,waiting || slow?gold:muted);
    if (waiting) { Label(x+15,y+37,"网络异常，等待服务器响应",16,gold); }
    else if (GetTime()<restoredUntil) { Label(x+15,y+37,"已恢复连接",16,teal); }
    else if (slow) { Label(x+15,y+37,"网络延迟较高",16,gold); }
    else { Label(x+15,y+37,"Esc  同房名单      J  相册",16,paper); }
}

ClimbAction DrawRoomPanel(bool result)
{
    const auto& members=client.Players();
    const int pages=std::max(1,(int(members.size())+membersPerPage-1)/membersPerPage);
    memberPage=std::clamp(memberPage,0,pages-1);
    Tile(338,78,604,556);
    CenterText(640,108,result?run.outcome:"同房登山者",33,gold);
    CenterText(640,163,TextFormat("%s   /   %02d 号房   /   %d 人在线",routes[client.Mountain()].name,
        client.Room()+1,int(members.size())),21,teal);
    CenterText(640,201,TextFormat("海拔 %.0f m     用时 %02d:%02d",run.alt,int(run.seconds)/60,int(run.seconds)%60),17,muted);
    int first=memberPage*membersPerPage,end=std::min(first+membersPerPage,int(members.size()));
    /* 原先只取当前页的昵称。现在由 UpdateRoomPlayers 准备整间房的字图。
    std::string names;
    for (int i=first;i<end;++i) { names+=members[i].name; }
    PrepareNames(names);
    */
    for (int i=first;i<end;++i)
    {
        float y=244.f+38*(i-first);
        bool self=members[i].id==client.Self();
        Box(384,y,512,35,self?panel:ink);
        // 原先显示 i+1，队友离房时会变化。现在与三脚架使用同一个房间席位编号。
        Label(398,y+7,TextFormat("%02d",members[i].slot+1),18,accents[members[i].slot%6]);
        Box(438,y+11,12,12,OutfitColor(members[i].look.color[1]));
        DrawName(464,y+6,members[i].name,20);
        if (self) { Label(832,y+7,"自己",17,teal); }
    }
    if (pages>1)
    {
        if (Button(389,482,109,36,"上一页",false,memberPage>0)) { --memberPage; }
        CenterText(640,490,TextFormat("%d / %d",memberPage+1,pages),18,paper);
        if (Button(782,482,109,36,"下一页",false,memberPage+1<pages)) { ++memberPage; }
    }
    if (Button(379,544,169,52,"退出房间")) { return ClimbAction::ReturnToMenu; }
    if (!result && Button(560,544,125,52,"设置")) { OpenSettings(); }
    if (Button(697,544,204,52,result?"再次攀登":"继续攀登",true)) { return result?ClimbAction::Retry:ClimbAction::Resume; }
    return ClimbAction::Idle;
}
