#include "Multiplayer.h"
#include "BaseShop.h"
#include "Climb.h"
#include "Climbers.h"
#include "Outfit.h"
#include "ResourcePack.h"
#include "MountainScene.h"
#include "Settings.h"
#include "Wind.h"
#include "SnowNet/RoomClient.h"
#include <algorithm>
#include <charconv>
#include <chrono>
#include <fstream>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

bool multiplayer=false;
int onlinePack[6]={};
const char* onlineEffects[]={"体力 +32","体力 +18","火堆附近加快体力恢复","可穿脱，不计算失温","V  指示峰顶方位","L  照明，不耗电"};

namespace
{
using snow::net::State;
snow::net::RoomClient client;
enum class Page { Server, Realms, Mountains, Rooms, Name, Kit };
Page page=Page::Server;
int singleChoice=0,room=0,roomPage=0,memberPage=0;
snow::net::Appearance savedLook,draftLook;
std::string draftName;
// 本机只作为快捷选项。地址输入与已连上的服务器分开，取消切换不会改变重连目标。
const std::string localAddress="127.0.0.1:"+std::to_string(snow::net::defaultPort);
std::string address=localAddress,serverInput,nickname,notice;
Page serverBack=Page::Name;
int realmPage=0;
snow::net::RealmInfo lastRealm; // 仅在当前多人会话中保留已确认的游戏服。
constexpr char recentPath[]=SNOW_SAVE("multiplayer-servers.ini");
std::vector<std::string> recentServers;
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
    for (char32_t ch:U"房号闲彼名免好务器址端昵称符粘者己申其他据联致同步岸阵雨登山者造型头部冲锋衣裤子鞋短发侧分髻卷络腮胡轻量拼色连帽绗缝长款直筒工装束脚护膝宽松越野靴高帮雪地徒步一键随机恢复上次独立选择和颜眉须五官成套切换拖动旋转身全细节填写仅限保存继续取消修改确认无法写入三脚架定时合影进入镜头站位剩余秒原图带导出显示隐藏自己失败成功本机没有标签照昵称本次键使用镜头队友正在请走入画幅内外定时合影文件夹份到人部多请确认拍摄我的机位附近合影已在画幅内架设收回预览创建网络连接中断恢复等待原地保留席位尝试次立即重试放弃重连退出本局剩余秒正在高延迟稳定失效关闭超时重新选房异常稍后服务器数据无效或版本致响应可用名额已满离开断线位置背包地图标记不变当前进度自动第将较有为与检查场景加载请选择山脉存在更换有效字符作为局域网自定义最近暂无记录同一台电脑填省略默认用例如服务器的（）。：游戏服获取列表原请重新选启该与队友相同再和连接设置换当前请选择未开启选服请求发送失败正在进入此地址换服断开关闭")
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

// 提交前检查完整的 IPv4 和可选端口，避免错误地址导致当前大厅被断开。
bool ParseServer(std::string_view input,std::string& ip,std::uint16_t& port)
{
    auto split=input.find(':');
    port=split==std::string_view::npos?snow::net::defaultPort:snow::net::ParsePort(input.substr(split+1));
    if (!port || input.size()>21) { return false; }
    ip=input.substr(0,split);
    if (ip=="0.0.0.0" || ip=="255.255.255.255") { return false; }
    const char* start=ip.data();
    const char* end=start+ip.size();
    for (int i=0;i<4;++i)
    {
        unsigned value=0;
        auto [next,err]=std::from_chars(start,end,value);
        if (err!=std::errc{} || value>255 || (next-start>1 && *start=='0')) { return false; }
        if (i==3) { return next==end; }
        if (next==end || *next!='.') { return false; }
        start=next+1;
    }
    return false;
}

void RememberServer()
{
    // 收到游戏服列表后才记住地址，不保存失败的尝试或任何会话凭据。
    address=serverInput;
    if (address==localAddress || (!recentServers.empty() && recentServers.front()==address)) { return; }
    std::erase(recentServers,address);
    recentServers.insert(recentServers.begin(),address);
    if (recentServers.size()>3) { recentServers.pop_back(); }
    std::ofstream file(recentPath);
    for (const auto& entry:recentServers) { file<<entry<<"\n"; }
}

void Connect(bool configureOnly=false)
{
    notice.clear();
    std::string ip;
    std::uint16_t port;
    if (!ParseServer(serverInput,ip,port))
    {
        notice="请检查 IPv4 地址和端口（1 到 65535）";
        return;
    }
    serverInput=ip+":"+std::to_string(port);
    if (configureOnly)
    {
        // 在造型页改地址不触发联网，也不重置正在编辑的昵称和配色。
        if (address!=serverInput) { client.Disconnect(); }
        address=serverInput;
        page=Page::Name;
        return;
    }
    page=Page::Realms;
    if ((client.Status()==State::Lobby || client.Status()==State::RealmList) && address==serverInput) { return; }
    // 旧版直接取 address，现在在玩家确认后才连接所选地址。
    if (!client.Connect(ip.c_str(),port)) { notice=client.Error(); }
}

// 单行输入，退格按 UTF-8 字符删除。中文昵称也可以直接从输入法粘贴。
void ReadInput(std::string& value,bool server)
{
    bool ctrl=IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
    if (IsKeyPressed(KEY_DELETE)) { value.clear(); if (server) { notice.clear(); } }
    if (!value.empty() && (IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)))
    {
        size_t last=value.size()-1;
        while (last && (value[last]&0xc0)==0x80) { --last; }
        value.resize(last);
        if (server) { notice.clear(); }
    }
    auto append=[&](int ch)
    {
        if (ch<32 || ch==127 || ch>0x10ffff) { return; }
        if (server)
        {
            if (!((ch>='0' && ch<='9') || ch=='.' || ch==':')) { return; }
            notice.clear();
            if (value==localAddress) { value.clear(); }
            if (value.size()>=21) { return; }
        }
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
            if (server)
            {
                // 地址整段粘贴，只去掉两端空白。旧版逐字符过滤可能把错误内容拼成别的 IP。
                std::string_view pasted(p);
                auto first=pasted.find_first_not_of(" \t\r\n");
                if (first==std::string_view::npos) { return; }
                pasted=pasted.substr(first,pasted.find_last_not_of(" \t\r\n")-first+1);
                if (pasted.size()>21 || pasted.find_first_not_of("0123456789.:")!=std::string_view::npos)
                {
                    notice="请粘贴 IPv4 地址或 IPv4:端口";
                    return;
                }
                value=pasted;
                notice.clear();
                return;
            }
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
    Label(258,92,TextFormat("%02d 服    /    %s",client.RealmId(),MountainPopulation(choice)),20,teal);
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
    recentServers.clear();
    std::ifstream servers(recentPath);
    std::string entry,ip;
    std::uint16_t port;
    while (recentServers.size()<3 && servers>>entry)
    {
        if (entry!=localAddress && ParseServer(entry,ip,port)) { recentServers.push_back(entry); }
    }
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
    // 故障退出不复用失效的连接目标，历史地址仍可在连接设置中选择。
    if (client.Status()==State::Offline) { address=localAddress; }
    client.Disconnect();
    ClearWindowState(FLAG_WINDOW_ALWAYS_RUN);
    // 退出整个多人模式才清空身份和选服。磁盘上的造型、相册和地址历史不动。
    ClearClimbers();
    nickname.clear();
    draftName.clear();
    savedLook=draftLook={};
    lastRealm={};
    serverInput.clear();
    recentServers.clear();
    notice.clear();
    room=roomPage=memberPage=realmPage=0;
    page=serverBack=Page::Name;
    reconnectPanel=relockMouse=false;
    restoredUntil=0;
    std::fill_n(onlinePack,6,0);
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
    // 也覆盖后台加载或上一帧发送失败的情况，此时本帧开始前可能已经离线。
    if (client.Status()==State::Offline && (!client.Error().empty() || page==Page::Mountains)) { return false; }
    // 原来连上直接进选山。现在先获取服名，只有玩家选中后才订阅该服的五座山。
    if (before==State::Connecting && client.Status()==State::RealmList)
    {
        RememberServer();
        realmPage=0;
        /* 旧版支持离线选山后自动重选上一次的服。会话失效后需重新选服。
        if (page==Page::Rooms && !client.SelectRealm(lastRealm.id))
        {
            page=Page::Realms;
            notice=client.Error();
        }
        */
    }
    if (client.Status()==State::Lobby && before!=State::Lobby)
    {
        // 重启后同一编号可能已改名，使用本次目录里的显示名称。
        for (const auto& info:client.Realms()) { if (info.id==client.RealmId()) { lastRealm=info; break; } }
    }
    if (before==State::Selecting && client.Status()==State::Lobby)
    {
        room=roomPage=memberPage=0;
        notice.clear();
        // if (page!=Page::Rooms) // 已取消离线选山后自动进房间列表的入口。
        page=Page::Mountains;
    }
    // if (client.Status()==State::Offline && before!=State::Offline) { notice=client.Error(); } // 由主界面统一提示。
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
    /* 原来断线后保留选山和旧身份，现在由主循环清理本局并退出多人模式。
    if (client.Status()==State::Offline && page!=Page::Realms && page!=Page::Server && page!=Page::Name &&
        (page!=Page::Mountains || before!=State::Offline))
    {
        notice=client.Error();
        // 原 page=Page::Server 会要求玩家重新确认地址，断线后保留当前选山。
        page=Page::Mountains;
    }
    */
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
    CenterText(640,514,"放弃重连将退出多人模式",15,muted);
    EndDrawing();
    if (cancel)
    {
        client.Disconnect();
        // page=Page::Mountains; notice="已放弃重连"; // 本局仍在，下一帧先释放场景再回主界面。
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
    reconnectPanel=relockMouse=false;
    restoredUntil=0;
    room=roomPage=memberPage=0;
    if (client.Status()==State::InRoom) { client.Leave(); }
    if (client.Status()==State::Reconnecting) { client.Disconnect(); }
    /* 旧版按断线原因返回选服或选山，正常退房却回到房间列表。
    if (client.Status()==State::RealmList)
    {
        // 重启后原游戏服被移除，不能在其他服沿用旧房间。
        page=Page::Realms;
        realmPage=0;
        notice=client.Error();
        return;
    }
    // 服务器重启后可能已连回大厅，也可能仍离线。两种情况均在选山页结束本局。
    if (client.Status()==State::Offline || client.Status()==State::Lobby)
    {
        page=Page::Mountains;
        if (!client.Error().empty()) { notice=client.Error(); }
        else if (loadFailed) { notice="场景加载失败，已退出房间"; }
        return;
    }
    page=Page::Rooms;
    */
    // 退房只结束这一局。收到同服最新人数后，沿用昵称、造型及当前选山。
    page=Page::Mountains;
    notice=loadFailed?"场景加载失败，已退出房间":"";
}

// 原来只判断 page==Page::Mountains，退房确认前不能让玩家再次提交进房请求。
bool PickingOnlineMountain() { return page==Page::Mountains && client.Status()==State::Lobby; }

static void EditServer()
{
    // 连接设置与选服分开。只查看地址不离开已连接的大厅。
    serverBack=page==Page::Name?Page::Name:Page::Realms;
    if (serverBack==Page::Name || client.Status()!=State::Offline || serverInput.empty()) { serverInput=address; }
    page=Page::Server;
    notice.clear();
}

static void BrowseRealms()
{
    page=Page::Realms;
    notice.clear();
    if (client.Status()==State::Offline)
    {
        serverInput=address;
        Connect();
    }
}

void BrowseRooms()
{
    roomPage=0;
    notice.clear();
    /* 断线后不再通过选山恢复旧会话。
    if (client.Status()==State::Offline)
    {
        serverInput=address;
        Connect();
        if (client.Status()==State::Offline) { page=Page::Mountains; return; }
    }
    */
    page=Page::Rooms;
}

void DrawRoomEntry(int choice)
{
    /* 旧版支持从离线选山页重连，当前仅在游戏服已确认时显示选山页。
    const bool offline=client.Status()==State::Offline;
    const char* hint=offline?"选择山脉可重新连接服务器":"所有山脉均已开放    /    选择山脉查看房间";
    if (!notice.empty()) { hint=notice.c_str(); }
    CenterText(640,568,hint,17,offline || !notice.empty()?gold:muted);
    const char* label=offline?"重新连接    /    %s":"查看房间    /    %s";
    if (Button(469,596,342,67,TextFormat(label,routes[choice].name),true)) { BrowseRooms(); }
    */
    CenterText(640,568,notice.empty()?"所有山脉均已开放    /    选择山脉查看房间":notice.c_str(),17,notice.empty()?muted:gold);
    if (Button(469,596,342,67,TextFormat("查看房间    /    %s",routes[choice].name),true)) { BrowseRooms(); }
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
    if (Button(531,37,181,48,"连接设置")) { EditServer(); return; }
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
    const char* next=client.Status()==State::Lobby?"确认并选山":"下一步    /    选择游戏服";
    if (Button(724,587,457,49,next,true,valid) || (valid && IsKeyPressed(KEY_ENTER)))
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
        // 原 else { Connect(); } 直接进选山，现在先获取可选的游戏服列表。
        else { BrowseRealms(); }
    }
}

static void DrawServerPicker()
{
    ReadInput(serverInput,true);
    Tile(192,94,896,532);
    Label(232,127,"连接设置",35);
    Label(803,142,"MULTIPLAYER    /    02",17,teal);
    Box(232,181,816,1,Fade(muted,.35f));
    bool local=serverInput==localAddress;
    if (Button(232,206,305,52,"本机服务器",local)) { serverInput=localAddress; notice.clear(); }
    if (Button(232,269,305,52,"局域网    /    自定义",!local))
    {
        if (local) { serverInput.clear(); }
        notice.clear();
    }
    Label(233,348,"最近连接",18,teal);
    if (recentServers.empty()) { Label(233,389,"暂无连接记录",17,muted); }
    for (int i=0;i<int(recentServers.size());++i)
    {
        const auto& entry=recentServers[i];
        if (Button(232,380.f+i*52,305,43,entry.c_str(),entry==serverInput))
        {
            serverInput=entry;
            notice.clear();
        }
    }
    Box(562,207,1,320,Fade(muted,.28f));
    Label(588,209,"IPv4 地址和端口",20,teal);
    Label(901,212,"Ctrl + V 粘贴",16,muted);
    Box(588,250,460,63,panel);
    if (serverInput.empty()) { Label(605,269,"例如 192.168.1.20:27850",21,muted); }
    else { Label(605,269,serverInput.c_str(),22); }
    if (!serverInput.empty() && int(GetTime()*2)%2==0)
    {
        Box(608+MeasureTextEx(uiFont,serverInput.c_str(),22,1).x,268,2,26,teal);
    }
    if (Button(958,259,80,45,"清空")) { serverInput.clear(); notice.clear(); }
    Label(588,335,"同一台电脑选本机，其他电脑填服务器的局域网 IP。",17,muted);
    Label(588,364,TextFormat("省略端口时使用 UDP %u",unsigned(snow::net::defaultPort)),17,muted);
    if (!notice.empty()) { Label(588,413,notice.c_str(),17,gold); }
    if (Button(232,550,186,52,serverBack==Page::Name?"返回造型":"返回选服") || IsKeyPressed(KEY_ESCAPE))
    {
        notice.clear();
        serverInput=address;
        page=serverBack;
        return;
    }
    bool config=serverBack==Page::Name;
    if (Button(588,463,460,64,config?"使用此地址":"获取游戏服列表",true,!serverInput.empty()) ||
        (!serverInput.empty() && IsKeyPressed(KEY_ENTER))) { Connect(config); }
}

// 服名来自配置，和昵称一样按需生成字形，避免自定义汉字显示成问号。
static void DrawRealmName(const std::string& name,float x,float centerY,float width,float size,Color tint)
{
    Font font=RoomNameFont();
    float measured=MeasureTextEx(font,name.c_str(),size,1).x;
    if (measured>width) { size*=width/measured; }
    DrawTextEx(font,name.c_str(),UIPos(x,centerY-size*.5f),size*scaleUI,scaleUI,tint);
}

bool DrawRealmSwitch(float x,bool active)
{
    PrepareNames(nickname+lastRealm.name);
    bool pressed=Button(x,56,240,55,"",false,true,active);
    Label(x+12,74,TextFormat("%02d服",lastRealm.id),16,teal);
    DrawRealmName(lastRealm.name,x+64,83,111,20,paper);
    Label(x+190,74,"换服",16,gold);
    if (pressed) { BrowseRealms(); }
    return pressed;
}

static void DrawRealms()
{
    bool inLobby=client.Status()==State::Lobby;
    if (Button(70,52,152,50,inLobby?"返回选山":"返回造型") || IsKeyPressed(KEY_ESCAPE))
    {
        notice.clear();
        if (inLobby) { page=Page::Mountains; }
        else { EditOnlineProfile(); }
        return;
    }
    Label(249,41,"选择游戏服",38);
    Label(253,97,"MULTIPLAYER    /    02",16,teal);
    if (Button(748,52,171,50,"连接设置")) { EditServer(); return; }
    if (client.Status()==State::Offline)
    {
        CenterText(640,289,notice.empty()?"未连接服务器":notice.c_str(),23,gold);
        CenterText(640,332,"可在连接设置中更换地址",18,muted);
        if (Button(491,392,298,58,"重新连接",true)) { Connect(); }
        return;
    }

    const auto& list=client.Realms();
    constexpr int pageSize=16;
    int pages=std::max(1,(int(list.size())+pageSize-1)/pageSize);
    realmPage=std::clamp(realmPage-int(GetMouseWheelMove()),0,pages-1);
    int begin=realmPage*pageSize,count=std::min(pageSize,int(list.size())-begin);
    std::string glyphs=nickname;
    for (int i=0;i<count;++i) { glyphs+=list[begin+i].name; }
    PrepareNames(glyphs);
    CenterText(640,156,notice.empty()?"选择与队友相同的游戏服，再选择山脉和房间":notice.c_str(),19,notice.empty()?paper:gold);

    // 少量服居中排列，多服四列分页。绿色圆点表示本次服务器配置已开启该服。
    int columns=std::min(4,std::max(1,count)),rows=(count+columns-1)/columns;
    float width=count<=2?356.f:270.f;
    float left=640-(columns*(width+18)-18)*.5f;
    for (int i=0;i<count;++i)
    {
        const auto& info=list[begin+i];
        float x=left+(i%columns)*(width+18),y=352.f-(rows-1)*52.f+i/columns*104.f;
        Rectangle card=RectUI(x,y,width,84);
        bool hover=UIHit(card),current=inLobby && client.RealmId()==info.id;
        Tile(x,y,width,84);
        Box(x+2,y+2,width-4,80,hover?Color{28,74,85,255}:Color{17,47,62,255});
        DrawTriangle(UIPos(x+width-144,y+81),UIPos(x+width-4,y+81),UIPos(x+width-56,y+14),Fade(teal,.09f));
        DrawTriangle(UIPos(x+width-172,y+81),UIPos(x+width-57,y+81),UIPos(x+width-112,y+42),Fade(teal,.08f));
        DrawRectangleRoundedLinesEx(card,.12f,8,(hover || current?2.f:1.f)*scaleUI,hover?gold:current?teal:Fade(teal,.42f));
        DrawCircleV(UIPos(x+27,y+42),11*scaleUI,ink);
        DrawCircleV(UIPos(x+27,y+42),5*scaleUI,{86,233,158,255});
        Label(x+51,y+11,TextFormat("%02d 服",info.id),16,teal);
        if (current) { Label(x+width-59,y+11,"当前",16,teal); }
        DrawRealmName(info.name,x+50,y+53,width-68,25,hover?paper:gold);
        if (hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        {
            uiClick.store(true);
            notice.clear();
            if (!client.SelectRealm(info.id)) { notice=client.Error(); }
            else if (client.Status()==State::Lobby) { page=Page::Mountains; }
            return;
        }
    }
    if (pages>1)
    {
        if (Button(416,626,128,46,"上一页",false,realmPage>0)) { --realmPage; }
        CenterText(640,636,TextFormat("%d / %d",realmPage+1,pages),22,paper);
        if (Button(736,626,128,46,"下一页",false,realmPage+1<pages)) { ++realmPage; }
    }
}

bool DrawOnlineMenu(int& choice)
{
    DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),{7,19,31,115});
    auto state=client.Status();
    if (state==State::Joining || state==State::Leaving || state==State::Connecting || state==State::Selecting)
    {
        Tile(376,232,528,220);
        const char* title=state==State::Connecting?"正在获取游戏服列表":state==State::Selecting?"正在进入游戏服":
                          state==State::Joining?"正在加入房间":"正在离开房间";
        CenterText(640,278,title,30,paper);
        CenterText(640,328,state==State::Connecting?serverInput.c_str():TextFormat("%02d 服",client.RealmId()),19,teal);
        bool configuring=state==State::Connecting && page==Page::Realms;
        if (Button(531,373,218,49,configuring?"连接设置":"退出联机") || IsKeyPressed(KEY_ESCAPE))
        {
            // 原来断开连接后 page=Page::Mountains，离线时已不能继续选山。
            if (configuring) { client.Disconnect(); EditServer(); }
            else { ExitMultiplayer(choice); }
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
    if (page==Page::Realms) { DrawRealms(); return false; }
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
    /* 旧版地址框直接修改当前的服务器地址，已改用 DrawServerPicker。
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
    */
    DrawServerPicker();
    return false;
}

void DrawRoomStatus(float x,float y)
{
    Tile(x,y,274,66);
    Label(x+12,y+10,TextFormat("%02d服  %02d房   %d/%d",client.RealmId(),client.Room()+1,int(client.Players().size()),
        client.Rooms()[client.Mountain()][client.Room()].capacity),17,teal);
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
    CenterText(640,163,TextFormat("%02d 服   /   %s   /   %02d 号房   /   %d 人在线",client.RealmId(),routes[client.Mountain()].name,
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
    // 结算后突出返回选山，同时保留主动在原房间重试的入口。
    if (Button(379,544,169,52,result?"返回选山":"退出房间",result)) { return ClimbAction::ReturnToMenu; }
    if (!result && Button(560,544,125,52,"设置")) { OpenSettings(); }
    if (Button(697,544,204,52,result?"再次攀登":"继续攀登",!result)) { return result?ClimbAction::Retry:ClimbAction::Resume; }
    return ClimbAction::Idle;
}
