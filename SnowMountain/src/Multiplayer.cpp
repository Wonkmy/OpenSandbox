#include "Multiplayer.h"
#include "Gestures.h"
#include "Summit.h"
#include "BaseShop.h"
#include "Climb.h"
#include "Campfire.h"
#include "Climbers.h"
#include "Landscape.h"
#include "Outfit.h"
#include "ResourcePack.h"
#include "MountainScene.h"
#include "Settings.h"
#include "Whistle.h"
#include "Wind.h"
#include "SnowNet/RoomClient.h"
#include "ServerDirectory.h"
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
const char* onlineEffects[]={"体力 +32","体力 +18   体温 +1.4°C","篝火 24 秒   炉火 45 秒","穿上后减缓失温 38%","指示峰顶方位","照明，不耗电"};

namespace
{
using snow::net::State;
// 原 snow::net::RoomClient client 改由目录持有，只更新当前选中的会话。
ServerDirectory directory;
enum class Page { Realms, Mountains, Rooms, Name, Kit };
Page page=Page::Mountains;
int singleChoice=0,room=0,roomPage=0,memberPage=0;
snow::net::Appearance savedLook,draftLook;
std::string draftName;
#if 0 // 旧版由玩家填写物理地址。现在只显示配置内的环境和服名。
// 本机只作为快捷选项。地址输入与已连上的服务器分开，取消切换不会改变重连目标。
const std::string localAddress="127.0.0.1:"+std::to_string(snow::net::defaultPort);
std::string address=localAddress,serverInput,nickname,notice;
Page serverBack=Page::Name;
int realmPage=0;
snow::net::RealmInfo lastRealm; // 仅在当前多人会话中保留已确认的游戏服。
constexpr char recentPath[]=SNOW_SAVE("multiplayer-servers.ini");
std::vector<std::string> recentServers;
#endif
std::string nickname,notice;
int environmentTab=0,realmPage=0;
bool nameFocus=false,checkedOnce=false;
double nameBlinkStart=0;
unsigned prepared=0;
snow::net::RealmInfo lastRealm;
constexpr int roomsPerPage=20,membersPerPage=6;
bool reconnectPanel=false,relockMouse=false;
double restoredUntil=0;

// 随包字体是单机文案的子集。仅在联机时加载系统字库，原字体保留到切回单机。
Font soloFont{};
Shader offlineCards{};
unsigned char* fontBytes=nullptr;
int fontSize=0;
void UseFont(Font font)
{
    uiFont=font;
    FilterUIFont(uiFont);
    auto atlas=uiFont.texture;
    if (atlas.id && atlas.id!=GetFontDefault().texture.id)
    {
        // SetTextureFilter(atlas,TEXTURE_FILTER_BILINEAR); // 切换单人和多人时保留字形缩小过滤。
        SetShapesTexture(atlas,{atlas.width-1.625f,atlas.height-1.625f,.25f,.25f});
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
    for (char32_t ch:U"所在服务器玩家数：同伴已扶你起身体力救援成功脱险放弃耗尽正在等待秒吹哨求救长按本次攀登仅可获一次停步听到有人需要回应手势轮盘你好跟我来等一下小心谢谢过来合影欢呼滑动选择右摇杆松开发送回中取消还需"
                       U"成功登顶峰顶纪念牌队员首次用时暂无记录当前房间人返回已完成申请全员合影传送至即将正在选择摄影者等待同伴抵达入镜后按你是架设三脚架请站到前拍照一起欢呼！冲洗同步查看安全返回结束攀登或保存相册至少两人全部离开继续自由活动确认中调整机位再拍且，菜单")
    {
        if (ch && std::find(chars.begin(),chars.end(),int(ch))==chars.end()) { chars.push_back(int(ch)); }
    }
    for (char32_t ch:U"鼠标中键吹哨呼唤附近的同伴无需携带物资听到声回应秒后可再已区域忙碌房号闲彼名免好务器址端昵称符粘者己申其他据联致同步岸阵雨登山者造型形象头部冲锋衣裤子鞋短发侧分髻卷络腮胡轻量拼色连帽绗缝长款直筒工装束脚护膝宽松越野靴高帮雪地徒步一键随机恢复上次独立选择和颜眉须五官成套切换拖动旋转身全细节填写仅限保存继续取消修改确认无法写入三脚架定时合影进入镜头站位剩余秒原图带导出显示隐藏自己失败成功本机没有标签照昵称本次键使用镜头队友正在请走入画幅内外定时合影文件夹份到人部多请确认拍摄我的机位附近合影已在画幅内架设收回预览创建网络连接中断恢复等待原地保留席位尝试次立即重试放弃重连退出本局剩余秒正在高延迟稳定失效关闭超时重新选房异常稍后服务器数据无效或版本致响应可用名额已满离开断线位置背包地图标记不变当前进度自动第将较有为与检查场景加载请选择山脉存在更换有效字符作为局域网自定义最近暂无记录同一台电脑填省略默认用例如服务器的（）。：游戏服获取列表原请重新选启该与队友相同再和连接设置换当前请选择未开启选服请求发送失败正在进入此地址换服断开关闭正式测试本地服当前无可用服务器暂时关闭或正在维护重新连接返回主界面秒后自动检查检测环境切换已选繁忙离线就绪存放头像修改请输入昵称点击填写选择队友同一未开放保留正在进入确认保存新造型上次不可用其他刷新获取中在线选择下次支持短暂网络异常仅限本次取消")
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
    FilterUIFont(font);
    return font;
}

namespace
{
void DrawName(float x,float y,const std::string& name,float size)
{
    DrawTextEx(nameFont.texture.id?nameFont:uiFont,name.c_str(),UIPos(x,y),size*scaleUI,scaleUI,paper);
}

#if 0 // 原手动连接和 IP 历史。地址校验已移至 ServerDirectory，偏好只保存环境和服号。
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
#endif

// 单行输入，退格按 UTF-8 字符删除。中文昵称也可以直接从输入法粘贴。
void ReadNickname(std::string& value)
{
    bool ctrl=IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
    if (IsKeyPressed(KEY_DELETE)) { value.clear(); }
    if (!value.empty() && (IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)))
    {
        size_t last=value.size()-1;
        while (last && (value[last]&0xc0)==0x80) { --last; }
        value.resize(last);
        // 旧地址输入框在此清除错误。昵称提示由大厅统一管理。
    }
    auto append=[&](int ch)
    {
        if (ch<32 || ch==127 || ch>0x10ffff) { return; }
#if 0 // 不再接收地址键入。
        if (server)
        {
            if (!((ch>='0' && ch<='9') || ch=='.' || ch==':')) { return; }
            notice.clear();
            if (value==localAddress) { value.clear(); }
            if (value.size()>=21) { return; }
        }
#endif
        if (GetCodepointCount(value.c_str())>=12) { return; }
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
#if 0 // 玩家只能粘贴昵称。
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
#endif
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
    auto& client=directory.Client();
    const auto& list=client.Rooms()[choice];
    return room>=int(list.size()) || list[room].Full();
}

void DrawRooms(int choice)
{
    auto& client=directory.Client();
    const auto& list=client.Rooms()[choice];
    int pages=std::max(1,(int(list.size())+roomsPerPage-1)/roomsPerPage);
    roomPage=std::clamp(roomPage-int(GetMouseWheelMove()),0,pages-1);
    if (Button(70,56,148,48,"返回选山") || MenuBack())
    {
        notice.clear();
        page=Page::Mountains;
        return;
    }
    DrawMenuHeading(255,37,routes[choice].name,42);
    DrawInk(Ink::Line,70,124,1140,2,Fade(ivory,.3f));
    Label(258,92,TextFormat("%02d 服    /    %s",client.RealmId(),MountainPopulation(choice)),20,teal);
    Label(70,138,notice.empty()?"选择房间":notice.c_str(),20,notice.empty()?ivory:apricot);
    const int first=roomPage*roomsPerPage;
    for (int i=0;i<roomsPerPage && first+i<int(list.size());++i)
    {
        const auto info=list[first+i];
        bool full=info.Full();
        float x=70.f+289*(i%4),y=181.f+84*(i/4);
        Rectangle card=RectUI(x,y,273,72);
        bool hover=!full && UIHit(card);
        Color tint=full?muted:info.players?gold:teal;
        DrawInk(Ink::Panel,x-2,y-2,277,76,hover?Color{39,68,68,255}:Color{16,35,41,241});
        DrawInk(Ink::Frame,x,y,273,72,hover?apricot:Fade(sage,.19f));
        DrawEmblem(Emblem::Party,x+143,y+14,22,tint);
        Label(x+16,y+10,TextFormat("%02d 号房",first+i+1),23,full?muted:paper);
        const char* status=full?"已满":info.players?"攀登中":"空闲";
        if (info.held) { status=TextFormat(full?"已满  保留 %d":"保留 %d 席",info.held); }
        Label(x+16,y+40,status,16,tint);
        CenterText(x+205,y+14,TextFormat("%d / %d",info.players,info.capacity),21,tint);
        Box(x+156,y+47,98,4,panel);
        if (info.held) { Box(x+156,y+47,98.f*(info.players+info.held)/info.capacity,4,Fade(gold,.48f)); }
        if (info.players) { Box(x+156,y+47,98.f*info.players/info.capacity,4,tint); }
        if (hover && MenuClick())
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
    auto& client=directory.Client();
    // 准备期间收到新目录时，先核对原房号，再读取人数和容量。
    if (room>=int(client.Rooms()[choice].size()))
    {
        notice="原房间已关闭，请重新选房";
        page=Page::Rooms;
        return;
    }
    if (Button(70,54,148,48,"返回房间") || MenuBack()) { page=Page::Rooms; return; }
    DrawMenuHeading(252,37,"出发背包",40);
    DrawInk(Ink::Line,70,124,1140,2,Fade(ivory,.3f));
    Label(255,88,TextFormat("%s    /    %02d 号房",routes[choice].name,room+1),20,teal);
    PrepareNames(nickname);
    DrawName(563,57,nickname,24);
    Label(70,139,"免费携带，不计负重。暴风雪会加速失温。",20,muted);
    // Label(706,139,TextFormat("按 %s 吹哨，呼唤或回应附近的同伴。",Shortcut(ActWhistle)),20,teal);
    Label(706,139,TextFormat("按 %s 吹哨    长按 %s 打开手势轮盘",Shortcut(ActWhistle),Shortcut(ActGesture)),20,teal);
    const auto& info=client.Rooms()[choice][room];
    CenterText(1050,615,TextFormat("房间人数   %d / %d",info.players,info.capacity),20,teal);
    for (int i=0;i<6;i++)
    {
        float x=70.f+388*(i%3),y=180.f+184*(i/3);
        int& count=onlinePack[i];
        Tile(x,y,364,166);
        Color tint=count?accents[i]:muted;
        DrawInk(Ink::Brush,x+16,y+31,68,28,Fade(tint,.12f));
        ShopIcon(i,x+22,y+15,56,count?ivory:tint);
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
    CenterText(640,550,full?fullTip:TextFormat("选镐子修理庇护所    %s 丢出物资    %s 拾取",Shortcut(ActDrop),Shortcut(ActUse)),18,full?gold:muted);
    if (Button(466,590,348,68,full?"更换房间":"准备好并加入",true))
    {
        if (full) { page=Page::Rooms; }
        else if (!client.Join(choice,room,nickname,savedLook,onlinePack)) { notice=client.Error(); }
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
    savedLook=LoadOutfit();
#if 0 // 原先先编辑角色，再选地址。现在直达五山大厅。
    recentServers.clear();
    std::ifstream servers(recentPath);
    std::string entry,ip;
    std::uint16_t port;
    while (recentServers.size()<3 && servers>>entry)
    {
        if (entry!=localAddress && ParseServer(entry,ip,port)) { recentServers.push_back(entry); }
    }
    EditOnlineProfile();
#endif
    page=Page::Mountains;
    nameFocus=true;
    checkedOnce=false;
    environmentTab=realmPage=0;
    directory.Open(GetTime());
}

void EditOnlineProfile()
{
    nameFocus=false;
    page=Page::Name;
    draftName=nickname;
    draftLook=savedLook;
    notice.clear();
}

void ExitMultiplayer(int& choice)
{
    // 旧版 client.Disconnect() 只释放一个连接，探测中的其他入口也要一起关闭。
    directory.Close();
    ClearWindowState(FLAG_WINDOW_ALWAYS_RUN);
    // 清空本次身份，不删除已保存的造型、照片及上次选服偏好。
    ClearClimbers();
    nickname.clear();
    draftName.clear();
    savedLook=draftLook={};
    lastRealm={};
    // serverInput.clear(); recentServers.clear(); // 不再加载玩家的 IP 历史。
    nameFocus=checkedOnce=false;
    prepared=0;
    notice.clear();
    room=roomPage=memberPage=realmPage=0;
    page=Page::Mountains;
    reconnectPanel=relockMouse=false;
    restoredUntil=0;
    std::fill_n(onlinePack,6,0);
    multiplayer=false;
    choice=singleChoice;
}

snow::net::RoomClient& OnlineClient() { return directory.Client(); }
double OnlineSeconds() { return directory.Client().WorldSeconds(); }
const snow::net::RoomWorld& OnlineWorld() { return directory.Client().World(); }

int OnlineSpawnSlot()
{
    auto& client=directory.Client();
    for (const auto& member:client.Players()) { if (member.id==client.Self()) { return member.slot; } }
    return 0;
}

Font RoomNameFont() { return nameFont.texture.id?nameFont:uiFont; }

bool EditingNickname()
{
    return multiplayer && screen==Menu && !settingsOpen && !journalOpen &&
        (page==Page::Name || (page==Page::Mountains && nameFocus));
}

void UpdateRoomPlayers(const ClimbSession& play)
{
    auto& client=directory.Client();
    if (client.Status()!=State::InRoom) { return; }
    // 全房成员共用一张昵称字图，只有名单变化才重建，翻页也不用替换纹理。
    // 原 static unsigned prepared=0 改为换服时重置，避免两服名单版本相同而跳过昵称字库。
    if (prepared!=client.RosterRevision())
    {
        prepared=client.RosterRevision();
        // 游戏服名可在配置中自定义，进房后仍需保留这些字形。
        std::string names=lastRealm.name;
        for (const auto& member:client.Players()) { names+=member.name; }
        PrepareNames(names);
    }
    if (IsWindowMinimized()) { StopHelping(); CancelGestureWheel(); }
    // 先提交倒地动作，同帧按哨时服务器也能识别为求救哨。
    SyncClimbers(client,play);
    UpdateWhistles(client,play);
}

void ShutdownMultiplayer()
{
    FinishSummitPhoto();
    ResetSummit();
    UnloadWhistles();
    UnloadOutfitPreview();
    if (offlineCards.id) { UnloadShader(offlineCards); offlineCards={}; }
    ClearClimbers();
    directory.Close();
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
        if (fontBytes || offlineCards.id) { ShutdownMultiplayer(); }
        return true;
    }
    // 只有进大厅和打开选服窗口时探测其他环境，联机场景仍只更新本服。
    if (directory.active<0 || page==Page::Realms)
    {
        // 环境列表重排时按标识跟随当前标签，不能直接沿用旧下标。
        bool inLobby=directory.active>=0;
        std::string tabKey;
        if (page==Page::Realms && environmentTab<int(directory.entries.size()))
        {
            tabKey=directory.entries[environmentTab].key;
        }
        directory.UpdateProbes(GetTime());
        if (inLobby && directory.active<0) { return false; }
        if (!tabKey.empty() && (environmentTab>=int(directory.entries.size()) ||
            directory.entries[environmentTab].key!=tabKey))
        {
            environmentTab=std::max(0,directory.active);
            for (int i=0;i<int(directory.entries.size());++i)
            {
                if (directory.entries[i].key==tabKey) { environmentTab=i; break; }
            }
            realmPage=0;
        }
    }
    if (directory.active<0)
    {
        if (!directory.Checking()) { checkedOnce=true; }
        if (directory.FirstAvailable()<0) { page=Page::Mountains; return true; }
        if (page!=Page::Realms)
        {
            int available=directory.AutoSelect();
            if (available>=0)
            {
                // 上次游戏服已关闭或被移除，让玩家明确选择其他服。
                environmentTab=available;
                realmPage=0;
                page=Page::Realms;
            }
        }
        return true;
    }
    auto& client=directory.Client();
    auto before=client.Status();
    client.Update();
    UpdateSummitPhoto();
    if (client.Status()==State::Offline)
    {
        // 第一次选服尚未确认时，服务器消失也应留在大厅继续检测。
        if (before==State::Selecting && !lastRealm.id)
        {
            directory.active=-1;
            directory.retryAt=GetTime()+10;
            checkedOnce=true;
            page=Page::Mountains;
            return true;
        }
        return false;
    }
#if 0 // 原来初次连接失败就退主界面。探测连接不代表已加入多人会话。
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
#endif
    if (client.Status()==State::Lobby && before!=State::Lobby)
    {
        nameBlinkStart=GetTime();
        // 重启后同一编号可能已改名，使用本次目录里的显示名称。
        for (const auto& info:client.Realms()) { if (info.id==client.RealmId()) { lastRealm=info; break; } }
    }
    if (before==State::Selecting && client.Status()==State::Lobby)
    {
        directory.Remember();
        prepared=0;
        room=roomPage=memberPage=0;
        notice.clear();
        // if (page!=Page::Rooms) // 已取消离线选山后自动进房间列表的入口。
        page=Page::Mountains;
    }
    // if (client.Status()==State::Offline && before!=State::Offline) { notice=client.Error(); } // 由主界面统一提示。
    if (before==State::Reconnecting && client.Status()==State::InRoom)
    {
        // 同房重试与断线重叠时，补发未到达的重开通知。
        if (!run.aid.spent && client.RescueOf(client.Self())) { client.SendAssist(snow::net::Assist::Restart,client.Self()); }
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
    // 成功结算已经主动退房，允许留在成绩页等待服务器返回大厅目录。
    return screen==Menu || (screen==Result && run.summitMs && (client.Status()==State::Leaving || client.Status()==State::Lobby)) ||
           client.Status()==State::InRoom || client.Status()==State::Reconnecting;
}

bool DrawReconnectFrame()
{
    auto& client=directory.Client();
    if (client.Status()!=State::Reconnecting) { return false; }
    if (!reconnectPanel)
    {
        CancelGestureWheel();
        StopHelping();
        run.aid.giveUp=0;
        reconnectPanel=true;
        relockMouse=IsCursorHidden();
        if (relockMouse) { EnableCursor(); }
        walking.store(0);
        windLevel.store(0);
        brookGain.store(0);
        fireGain.store(0);
        WildernessSound(0,0,0,0);
        SilenceWhistles();
    }
    // 保持原画面状态与本局数据，不重新加载山体。只绘制恢复面板，网络仍由主循环轮询。
    BeginDrawing();
    ClearBackground({11,26,40,255});
    DrawRectangleGradientV(0,0,GetScreenWidth(),GetScreenHeight(),{23,44,65,255},{8,19,32,255});
    LayoutUI();
    UpdateMenuPointer();
    UpdateRenderPanel(false);
    MenuPanel(360,167,560,386,Banner::Signal,108,.31f);
    // SymbolUI(PeakIcon,615,189,50,gold); // 重连中改用动态信号图标。
    DrawSignalIcon(640,212,30,true);
    CenterText(640,256,"连接中断，正在重连",30,paper);
    CenterText(640,306,TextFormat("%s   /   %02d 号房     第 %d 次尝试",routes[client.Mountain()].name,
        client.Room()+1,std::max(1,client.Attempts())),19,teal);
    int left=client.SecondsLeft();
    CenterText(640,354,TextFormat("本局进度保留中     剩余 %d 秒",left),17,muted);
    Box(414,397,452,5,panel);
    Box(414,397,452.f*left/snow::net::reconnectSeconds,5,teal);
    bool retry=Button(414,442,210,55,TextFormat("%s   立即重试",Shortcut(ActRetry)),true,client.WaitingToRetry()) || Pressed(ActRetry);
    bool cancel=Button(643,442,223,55,TextFormat("%s   放弃重连",Shortcut(ActBack))) || MenuBack();
    CenterText(640,514,"放弃重连将退出多人模式",15,muted);
    DrawMenuPointer();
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
    auto& client=directory.Client();
    if (client.Status()!=State::InRoom || client.Mountain()!=choice) { return false; }
    fireGain.store(0);
    SilenceWhistles();
    bool loaded=false;
    {
        // 场景加载会阻塞主循环。只在此期间由后台线程独占 ENet，返回菜单前已停止。
        std::jthread keepAlive([&client](std::stop_token stop)
        {
            while (!stop.stop_requested())
            {
                client.Update();
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        });
        loaded=world.Load(choice);
        if (loaded) { LoadWhistles(); }
    }
    // 等加载期间的网络线程结束，再丢弃读图时错过的手势。
    CancelGestureWheel();
    client.ClearGestures();
    return loaded && (client.Status()==State::InRoom || client.Status()==State::Reconnecting);
}

void LeaveOnlineRoom(bool loadFailed)
{
    ResetSummit();
    CancelGestureWheel();
    ResetCampfires();
    auto& client=directory.Client();
    UnloadWhistles();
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

bool PickingOnlineMountain()
{
    // 页面可在等待服务器时显示，退房则仍需等同服人数刷新。
    return (page==Page::Mountains || page==Page::Realms) && directory.Client().Status()!=State::Leaving;
}

bool LobbyBlocked()
{
    return page==Page::Realms || directory.Client().Status()!=State::Lobby;
}

// 只给五张卡片去色，包含插画、地图和文字。无需创建额外的全屏渲染目标。
bool BeginOfflineCards()
{
    if (directory.Client().Status()==State::Lobby) { return false; }
    if (!offlineCards.id)
    {
        offlineCards=LoadShaderFromMemory(nullptr,R"(#version 330
            in vec2 fragTexCoord;
            in vec4 fragColor;
            uniform sampler2D texture0;
            out vec4 finalColor;
            void main()
            {
                vec4 c=texture(texture0,fragTexCoord)*fragColor;
                float gray=dot(c.rgb,vec3(0.299,0.587,0.114));
                finalColor=vec4(vec3(gray),c.a);
            })");
    }
    if (!offlineCards.id) { return false; }
    BeginShaderMode(offlineCards);
    return true;
}

#if 0 // 原设置页用于编辑服务器地址，正式入口已改为环境标签。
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
#endif
void BrowseRooms()
{
    if (LobbyBlocked()) { return; }
    if (!snow::net::ValidNickname(nickname))
    {
        nameFocus=true;
        nameBlinkStart=GetTime();
        notice="请先填写昵称";
        return;
    }
    nameFocus=false;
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

#if 0 // 旧的底栏改为头像、昵称、选房和设置快捷入口。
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
#endif

// 选山只显示实际在线人数，房间总数留在房间列表。
int OnlinePlayers(int id)
{
    auto& client=directory.Client();
    if (client.Status()!=State::Lobby) { return -1; }
    int count=0;
    for (const auto& info:client.Rooms()[id]) { count+=info.players; }
    return count;
}

const char* MountainPopulation(int id)
{
    auto& client=directory.Client();
    if (client.Status()!=State::Lobby) { return "服务器未连接"; }
    return TextFormat("%d 间房    %d 人在线",int(client.Rooms()[id].size()),OnlinePlayers(id));
}

static void DrawProfile()
{
    ReadNickname(draftName);
    PrepareNames(draftName);
    DrawMenuHeading(69,39,"自定义形象",38);
    // if (Button(531,37,181,48,"连接设置")) { EditServer(); return; } // 物理地址仅由项目配置。
    if (Button(737,37,170,48,"多人相册")) { journalOpen=true; }
    DrawInk(Ink::Line,287,64,394,3,Fade(sage,.34f));
    MenuPanel(516,115,696,542,Banner::Survey,105);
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
    bool valid=draftName.empty() || snow::net::ValidNickname(draftName);
    const char* hint=!notice.empty()?notice.c_str():!valid && !draftName.empty()?"昵称无效":
        "确认后保存造型和颜色，昵称仅限本次。";
    Label(542,557,hint,16,notice.empty()?muted:gold);
    if (Button(542,587,166,49,"取消") || MenuBack())
    {
        page=Page::Mountains;
        notice.clear();
        return;
    }
    // 造型编辑是可选操作，允许先保存造型，再回大厅输入昵称。
    if (Button(724,587,457,49,"保存造型",true,valid) || (valid && IsKeyPressed(KEY_ENTER)))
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
        page=Page::Mountains;
        nameFocus=nickname.empty();
    }
}

#if 0 // 旧版连接设置仅供追溯，客户端不再展示 IP、端口或允许输入地址。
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

#endif
// 服名来自配置，和昵称一样按需生成字形，避免自定义汉字显示成问号。
static void DrawRealmName(const std::string& name,float x,float centerY,float width,float size,Color tint)
{
    Font font=RoomNameFont();
    float measured=MeasureTextEx(font,name.c_str(),size,1).x;
    if (measured>width) { size*=width/measured; }
    DrawTextEx(font,name.c_str(),UIPos(x,centerY-size*.5f),size*scaleUI,scaleUI,tint);
}

#if 0 // 旧选服为单独页面，已整合到大厅弹窗。下方继续沿用原来的服名卡片绘制。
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

}
#endif
// 状态文字和灯色共用一个判断。即使配置为开启，实际连接失败也不能亮绿灯。
struct EnvironmentIndicator { const char* text; Color color; };
static EnvironmentIndicator EnvironmentLight(const ServerEnvironment& entry)
{
    using snow::net::EnvironmentStatus;
    if (entry.status==EnvironmentStatus::Closed) { return {"未开启",{136,155,165,255}}; }
    if (entry.connection->Status()==State::Connecting) { return {"检测中",teal}; }
    if (!entry.Available()) { return {"不可用",{246,125,103,255}}; }
    if (entry.status==EnvironmentStatus::Busy) { return {"忙碌",gold}; }
    return {"开启",{86,233,158,255}};
}

// 关闭的环境仍可点开查看原因，不显示游戏服或占用房间席位。
static void DrawRealms(int& choice)
{
    DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),{0,5,10,191});
    MenuPanel(114,70,1052,592,Banner::Signal,112,.14f);
    DrawMenuHeading(159,99,"选择区域",34);
    bool inLobby=directory.active>=0;
    Label(161,147,inLobby?"请选择与队友相同的区域和游戏服":"上次选择不可用，请重新选择区域和游戏服",18,inLobby?muted:gold);

    // 每页四个环境，服名仍按当前页面动态取字。
    int total=int(directory.entries.size());
    // 重查目录时服务端可能已关闭或删去部分环境。
    if (!total) { page=Page::Mountains; return; }
    environmentTab=std::clamp(environmentTab,0,total-1);
    int first=environmentTab/4*4,tabs=std::min(4,total-first);
    // 先处理标签，再查询该 IP 的游戏服名单。点击当帧也不能拿旧列表配新环境。
    int tab=environmentTab;
    if (total>4)
    {
        if (Button(151,191,42,48,"<",false,first>0)) { tab=first-4; }
        if (Button(1087,191,42,48,">",false,first+tabs<total)) { tab=first+4; }
    }
    auto tabX=[&](int offset){ return 640.f-tabs*109.f+218*offset; };
    if (MenuClick())
    {
        for (int i=0;i<tabs;++i)
        {
            if (!UIHit(RectUI(tabX(i),187,206,54))) { continue; }
            tab=first+i;
            directory.Probe(tab,GetTime());
            break;
        }
    }
    if (tab!=environmentTab)
    {
        environmentTab=tab;
        realmPage=0;
        notice.clear();
        first=tab/4*4;
        tabs=std::min(4,total-first);
    }
    auto& entry=directory.entries[environmentTab];
    const auto& list=entry.connection->Realms();
    constexpr int pageSize=12;
    const int visibleCount=entry.Available()?int(list.size()):0;
    int pages=std::max(1,(visibleCount+pageSize-1)/pageSize);
    realmPage=std::clamp(realmPage-int(GetMouseWheelMove()),0,pages-1);
    int begin=realmPage*pageSize,count=std::min(pageSize,visibleCount-begin);
    std::string glyphs;
    for (int i=first;i<first+tabs;++i) { glyphs+=directory.entries[i].name; }
    for (int i=0;i<count;++i) { glyphs+=list[begin+i].name; }
    PrepareNames(glyphs);

    for (int i=0;i<tabs;++i)
    {
        const auto& e=directory.entries[first+i];
        float x=tabX(i);
        bool selected=first+i==environmentTab;
        // 原来在画按钮时才修改 tab，导致切换当帧沿用上一环境的游戏服和页数。
        Button(x,187,206,54,"",selected);
        auto light=EnvironmentLight(e);
        DrawCircleV(UIPos(x+21,214),9*scaleUI,ink);
        DrawCircleV(UIPos(x+21,214),5*scaleUI,light.color);
        DrawRealmName(e.name,x+36,214,101,20,selected?ink:paper);
        CenterText(x+168,206,light.text,15,selected?ink:light.color);
    }
    Box(154,258,972,1,Fade(muted,.25f));
    if (!entry.Available())
    {
        // 旧版仅凭空 IP 判断未开放。现在区分主动关闭、不可用和检测中的节点。
        const char* reason=entry.status==snow::net::EnvironmentStatus::Closed?"该区域暂未开启":
            entry.connection->Status()==State::Connecting?"正在检测服务器":"该区域当前不可用";
        CenterText(640,398,reason,24,muted);
    }
    const Color realmLight=EnvironmentLight(entry).color;
    int columns=std::min(4,std::max(1,count)),rows=(count+columns-1)/columns;
    // 排满三行时缩小标题，避开第一排卡片，保留原点击区域。
    DrawMenuHeading(159,rows==3?260.f:277.f,"选择游戏服",rows==3?19.f:30.f);
    float width=count<=2?342.f:226.f;
    float left=640-(columns*(width+18)-18)*.5f;
    for (int i=0;i<count;++i)
    {
        const auto& info=list[begin+i];
        float x=left+(i%columns)*(width+18),y=381.f-(rows-1)*49.f+i/columns*98.f;
        Rectangle card=RectUI(x,y,width,84);
        bool hover=UIHit(card),current=directory.active==environmentTab && lastRealm.id==info.id;
        // 旧版三角形底纹改为雪岭版画，保留当前服对勾和状态灯。
        DrawInk(Ink::Panel,x-2,y-2,width+4,88,hover?Color{39,69,71,255}:Color{11,29,35,255});
        DrawMargin(Banner::Summit,x+6,y+4,width-12,76,current?.26f:.16f);
        DrawInk(Ink::Frame,x,y,width,84,hover?apricot:current?sage:Fade(sage,.38f));
        DrawCircleV(UIPos(x+27,y+42),11*scaleUI,ink);
        DrawCircleV(UIPos(x+27,y+42),5*scaleUI,realmLight);
        Label(x+51,y+11,TextFormat("%02d 服",info.id),16,teal);
        if (current)
        {
            Label(x+width-59,y+11,"当前",16,teal);
            // 对勾只跟随当前服，悬停其他服时仍保留。
            constexpr Color tick={86,233,158,255};
            Vector2 a=UIPos(x+width-56,y+54),b=UIPos(x+width-45,y+64),c=UIPos(x+width-24,y+37);
            StrokeUI(a,b,4*scaleUI,tick);
            StrokeUI(b,c,4*scaleUI,tick);
            for (Vector2 point:{a,b,c}) { DrawCircleV(point,2*scaleUI,tick); }
        }
        DrawRealmName(info.name,x+50,y+53,width-(current?118:68),25,hover?paper:gold);
        if (hover && MenuClick())
        {
            uiClick.store(true);
            notice.clear();
            if (directory.Choose(environmentTab,info.id))
            {
                page=Page::Mountains;
                nameFocus=nickname.empty();
            }
            else { notice="该游戏服当前不可用"; }
            return;
        }
    }
    if (pages>1)
    {
        if (Button(457,586,112,45,"上一页",false,realmPage>0)) { --realmPage; }
        CenterText(640,597,TextFormat("%d / %d",realmPage+1,pages),20,paper);
        if (Button(711,586,112,45,"下一页",false,realmPage+1<pages)) { ++realmPage; }
    }
    if (!notice.empty()) { CenterText(640,563,notice.c_str(),16,gold); }
    if (Button(157,583,144,49,"刷新",false,!directory.Checking())) { directory.Refresh(GetTime()); }
    if (Button(939,583,182,49,inLobby?"返回选山":"返回主界面") || MenuBack())
    {
        if (!inLobby) { ExitMultiplayer(choice); return; }
        directory.StopBrowsing();
        notice.clear();
        page=Page::Mountains;
    }
}

static void DrawUnavailable(int& choice)
{
    bool entering=directory.active>=0;
    bool waiting=directory.Checking();
    bool checking=!checkedOnce && waiting;
    DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),{0,0,0,177});
    MenuPanel(350,164,580,392,Banner::Signal,130,.54f);
    // SymbolUI(PeakIcon,615,222,50,teal); // 初次检测显示搜索状态，后台轮询时保留断连标志。
    DrawSignalIcon(640,232,37,entering || checking);
    CenterText(640,303,entering?"正在进入游戏服":checking?"正在检测服务器":"当前无可用服务器",32,paper);
    if (entering || checking) { CenterText(640,366,"正在获取游戏服列表",19,muted); }
    else
    {
        CenterText(640,353,"服务器暂时关闭或正在维护",20,muted);
        int left=std::max(1,int(directory.retryAt-GetTime()+.99));
        Box(488,403,48,1,Fade(teal,.33f));
        Box(744,403,48,1,Fade(teal,.33f));
        CenterText(640,394,waiting?"正在重新连接":TextFormat("%d 秒后自动检查",left),17,teal);
    }
    if (Button(395,459,233,58,"重新连接",true,!waiting && !entering)) { directory.Refresh(GetTime()); }
    if (Button(652,459,233,58,"返回主界面") || MenuBack()) { ExitMultiplayer(choice); }
}

// 头像跟随发型和冲锋衣配色，点击后才加载可旋转的人物预览。
static void DrawAvatar()
{
    Color hair=OutfitColor(savedLook.color[0]),coat=OutfitColor(savedLook.color[1]);
    DrawCircleV(UIPos(105,627),25*scaleUI,ink);
    DrawCircleV(UIPos(105,635),15*scaleUI,coat);
    Box(102,632,5,18,Fade(ink,.45f));
    DrawCircleV(UIPos(105,620),11*scaleUI,{243,187,140,255});
    Box(93,609,24,9,hair);
    int style=savedLook.style[0];
    if (style==1 || style==4) { Box(93,615,5,12,hair); }
    if (style==2) { DrawCircleV(UIPos(105,608),6*scaleUI,hair); }
    if (style==3) { DrawCircleV(UIPos(105,612),10*scaleUI,hair); }
    if (style==4) { Box(98,626,14,5,hair); }
    Box(100,620,2,2,ink);
    Box(108,620,2,2,ink);
    // 原来的小字“造型”移到头像右侧，铅笔角标提示整块可以编辑。
    // CenterText(105,653,"造型",15,teal);
    DrawCircleV(UIPos(123,644),12*scaleUI,ink);
    DrawCircleV(UIPos(123,644),10*scaleUI,gold);
    StrokeUI(UIPos(120,647),UIPos(126,641),3.5f*scaleUI,ink);
    StrokeUI(UIPos(127,640),UIPos(128,639),3.5f*scaleUI,ink);
    DrawTriangle(UIPos(118,646),UIPos(117,650),UIPos(121,649),ink);
    CenterText(193,608,"自定义形象",19,paper);
    CenterText(193,635,"发型·服装·配色",14,Fade(muted,.77f));
}

void DrawLobbyControls(int& choice)
{
    if (page==Page::Realms) { DrawRealms(choice); return; }
    if (directory.Client().Status()!=State::Lobby) { DrawUnavailable(choice); return; }
    if (page!=Page::Mountains) { return; }

    // 形象和昵称各有独立点击区域，底栏按钮间距统一为 12。
    constexpr float fieldX=262,fieldWidth=228;
    constexpr float nameX=fieldX+14,nameWidth=fieldWidth-58;
    Rectangle field=RectUI(fieldX,596,fieldWidth,67);
    if (MenuClick())
    {
        if (UIHit(field))
        {
            // 纯手柄也能入房。只在主动点击空白昵称栏时生成，已有昵称不变。
            bool generate=nickname.empty() && PadPressed(ActConfirm);
            if (generate) { nickname="登山者"+std::to_string(GetRandomValue(1000,9999)); }
            nameFocus=!generate;
            nameBlinkStart=GetTime();
            notice.clear();
        }
        else if (notice.empty()) { nameFocus=false; }
    }
    if (nameFocus)
    {
        size_t oldLength=nickname.size();
        ReadNickname(nickname);
        if (nickname.size()!=oldLength || IsKeyPressed(KEY_V)) { nameBlinkStart=GetTime(); }
        if (snow::net::ValidNickname(nickname)) { notice.clear(); }
        // 在所有按钮处理完成后才结束输入，避免回车又点到光标下的按钮。
    }
    const auto& entry=directory.entries[directory.active];
    const Color light=EnvironmentLight(entry).color;
    std::string server=entry.name+"  /  "+lastRealm.name;
    PrepareNames(server+nickname);
    // F4 停靠时用两行显示环境和服名，避开居中的模式按钮。
    bool compact=settings.showFPS && statsDocked;
    float x=compact?816.f:905.f;
    float w=compact?152.f:305.f;
    bool change=Button(x,53,w,58,"");
    if (compact)
    {
        DrawCircleV(UIPos(x+17,70),5*scaleUI,light);
        DrawRealmName(entry.name,x+29,70,68,16,muted);
        Label(x+105,62,"换服",16,teal);
        DrawRealmName(lastRealm.name,x+14,93,w-28,18,paper);
    }
    else
    {
        DrawCircleV(UIPos(x+21,82),5*scaleUI,light);
        DrawRealmName(server,x+37,82,w-112,21,paper);
        Label(x+w-61,72,"换服",18,teal);
    }
    if (change)
    {
        nameFocus=false;
        environmentTab=directory.active;
        realmPage=0;
        notice.clear();
        page=Page::Realms;
        directory.Refresh(GetTime());
    }

    // 操作提示优先，悬停主按钮时才说明下一步。
    // const char* hint=nickname.empty()?"请输入本次昵称，选择山脉查看房间":"所有山脉均已开放    /    选择山脉查看房间";
    // CenterText(640,566,notice.empty()?hint:notice.c_str(),17,notice.empty()?muted:gold);
    if (!notice.empty()) { CenterText(640,566,notice.c_str(),18,gold); }
    else if (UIHit(RectUI(502,596,276,67))) { CenterText(640,566,"下一步，选择房间",17,muted); }
    bool edit=Button(70,596,180,67,"");
    DrawAvatar();
    Box(fieldX,596,fieldWidth,67,ink);
    DrawInk(Ink::Frame,fieldX,596,fieldWidth,67,nameFocus?sage:Fade(muted,.4f));
    if (!nickname.empty() && Button(fieldX+fieldWidth-39,614,30,31,"x"))
    {
        nickname.clear();
        nameFocus=true;
        nameBlinkStart=GetTime();
    }
    float caretX=nameX;
    if (nickname.empty())
    {
        // 占位文字在光标右侧，长度限制只在准备输入时提示。
        Label(nameX+6,619,UsingPad()?"随机昵称":"输入昵称",20,Fade(muted,.78f));
        if (UsingPad()) { CenterText(fieldX+fieldWidth-50,621,Shortcut(ActConfirm),17,teal); }
        else if (nameFocus) { Label(fieldX+fieldWidth-88,622,"最多 12 字",15,Fade(muted,.70f)); }
    }
    else
    {
        // 长昵称的字号和字距一起缩放，光标紧跟末字且不碰清空按钮。
        Font font=RoomNameFont();
        float width=MeasureTextEx(font,nickname.c_str(),22,1).x;
        float fit=width>nameWidth?nameWidth/width:1.f;
        DrawTextEx(font,nickname.c_str(),UIPos(nameX,630-11*fit),22*fit*scaleUI,fit*scaleUI,paper);
        caretX+=width*fit+3;
    }
    // 旧条件 nameFocus && !nickname.empty() 会让空输入框没有光标。
    if (nameFocus && IsWindowFocused() && int((GetTime()-nameBlinkStart)*2)%2==0)
    {
        Box(caretX,617,2,26,teal);
    }
    if (edit) { EditOnlineProfile(); return; }
    // 主按钮统一为游戏入口，仍先校验昵称并进入选房页。
    // if (Button(502,596,276,67,TextFormat("选择%s的房间",routes[choice].name),true)) { BrowseRooms(); }
    bool start=Button(502,596,276,67,"",true);
    DrawMenuHeading(571,615,"开始游戏",26,ink);
    Vector2 tip=UIPos(710,629);
    StrokeUI(UIPos(688,629),tip,2.5f*scaleUI,ink);
    StrokeUI(UIPos(701,620),tip,2.5f*scaleUI,ink);
    StrokeUI(UIPos(701,638),tip,2.5f*scaleUI,ink);
    if (start) { BrowseRooms(); }
    // 旧 secondary 的三个按钮改与单人共用图标底栏。
    if (MenuLink(790,602,122,"设置",Emblem::Settings)) { OpenSettings(); }
    if (MenuLink(924,602,122,"相册",Emblem::Photo)) { journalOpen=true; }
    if (MenuLink(1058,602,152,"退出联机",Emblem::Leave) || MenuBack()) { ExitMultiplayer(choice); }
    if (nameFocus && IsKeyPressed(KEY_ENTER)) { nameFocus=false; }
}

bool DrawOnlineMenu(int& choice)
{
    auto& client=directory.Client();
    DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),{6,17,21,61});
    if (page==Page::Rooms || page==Page::Kit)
    {
        DrawMargin(page==Page::Kit?Banner::Camp:Banner::Summit,646,21,564,99,.44f);
    }
    auto state=client.Status();
    if (state==State::Joining || state==State::Leaving || state==State::Connecting || state==State::Selecting)
    {
        MenuPanel(376,232,528,220,Banner::Signal,94,.15f);
        const char* title=state==State::Connecting?"正在获取游戏服列表":state==State::Selecting?"正在进入游戏服":
                          state==State::Joining?"正在加入房间":"正在离开房间";
        CenterText(640,278,title,30,paper);
        CenterText(640,328,TextFormat("%02d 服",client.RealmId()),19,teal);
        // 原来连接期间允许打开地址设置，当前只允许主动退出多人模式。
        if (Button(531,373,218,49,"退出联机") || MenuBack()) { ExitMultiplayer(choice); }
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
        DrawProfile();
        // 人物预览已在 EndBlendMode 提交，离开造型页即可释放离屏缓冲。
        if (!multiplayer || page!=Page::Name) { UnloadOutfitPreview(); }
        return false;
    }
    // if (page==Page::Realms) { DrawRealms(); return false; } // 选服弹窗覆盖选山页。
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
    // DrawServerPicker(); // 不再向玩家提供地址输入。
    return false;
}

float DrawRoomStatus(float x,float y)
{
    auto& client=directory.Client();
    // 原 "%02d服  %02d房   %d/%d" 在房内只给编号。服名和本房人数分行，给长服名留宽度。
    Tile(x,y,274,89);
    Label(x+15,y+10,"所在服务器",15,muted);
    DrawRealmName(lastRealm.name,x+105,y+18,154,18,teal);
    int capacity=client.Rooms()[client.Mountain()][client.Room()].capacity;
    Label(x+15,y+36,TextFormat("玩家数：%d/%d",int(client.Players().size()),capacity),16,paper);
    unsigned ping=client.PingMs();
    bool waiting=client.SyncAge()>2.4;
    bool slow=ping>250;
    // 首次采样前用灰点，避免将未知延迟标成绿色。
    Color signal=!ping?muted:ping<=80?Color{94,220,145,255}:ping<=150?Color{255,167,62,255}:Color{255,86,83,255};
    const char* latency=ping?TextFormat("%u ms",ping):"-- ms";
    Label(x+241-MeasureTextEx(uiFont,latency,15,1).x,y+36,latency,15,waiting || slow?gold:muted);
    DrawCircleV(UIPos(x+254,y+44),4.5f*scaleUI,signal);
    Label(x+15,y+61,TextFormat("%s 同房名单",Shortcut(ActBack)),16,paper);
    if (waiting) { Label(x+153,y+62,"等待服务器响应",14,gold); }
    else if (GetTime()<restoredUntil) { Label(x+153,y+62,"已恢复连接",14,teal); }
    else if (slow) { Label(x+153,y+62,"网络延迟较高",14,gold); }
    return y+99;
}

ClimbAction DrawRoomPanel(bool result)
{
    auto& client=directory.Client();
    if (result && run.summitMs)
    {
        // 主动结算时已经退房，不再读取会被清掉的房号、成员和山脉下标。
        MenuPanel(359,164,562,386,Banner::Summit,140,.19f);
        CenterText(640,218,"成功登顶",37,gold);
        CenterText(640,296,TextFormat("%s   /   %d m",routes[mountain].name,routes[mountain].peak),25,paper);
        unsigned sec=run.summitMs/1000;
        CenterText(640,354,TextFormat("首次登顶用时    %02u:%02u",sec/60,sec%60),21,teal);
        if (Button(500,438,280,58,"返回选山",true) || MenuBack()) { return ClimbAction::ReturnToMenu; }
        return ClimbAction::Idle;
    }
    const auto& members=client.Players();
    const int pages=std::max(1,(int(members.size())+membersPerPage-1)/membersPerPage);
    memberPage=std::clamp(memberPage,0,pages-1);
    MenuPanel(338,78,604,556,result?Banner::Summit:Banner::Signal,139,.12f);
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
    if (!result && run.summitMs)
    {
        using snow::net::Peak;
        auto phase=client.PeakState().kind;
        bool all=members.size()>1 && std::all_of(members.begin(),members.end(),[](const auto& m){ return m.summitMs!=0; });
        bool can=all && (phase==Peak::Closed || phase==Peak::Collect);
        bool cancel=phase==Peak::Frame && client.PeakState().actor==client.Self();
        const char* hint=phase==Peak::Done || (phase==Peak::Sharing && client.PrintSaved())?"合影已保存至相册":SummitBusy()?"正在同步合影":
            !all?"至少两人且全员登顶后可合影":cancel?"取消合影":
            phase==Peak::Gather?"正在等待同伴抵达峰顶":phase==Peak::Frame?"等待摄影者拍照":"申请全员合影";
        if (Button(438,481,404,45,hint,can,can || cancel))
        {
            client.SendPeak(cancel?Peak::Cancel:Peak::Request);
            return ClimbAction::Resume;
        }
        if (Button(379,544,169,52,"结束攀登",false,!SummitBusy())) { return ClimbAction::FinishSummit; }
    }
    else if (Button(379,544,169,52,result?"返回选山":"退出房间",result)) { return ClimbAction::ReturnToMenu; }
    if (!result && Button(560,544,125,52,"设置")) { OpenSettings(); }
    if (Button(697,544,204,52,result?"再次攀登":"继续攀登",!result)) { return result?ClimbAction::Retry:ClimbAction::Resume; }
    return ClimbAction::Idle;
}
