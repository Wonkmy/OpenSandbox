#include "ServerDirectory.h"
#include "ResourcePack.h"
#include <fstream>
#include <utility>

using snow::net::State;
static constexpr char choicePath[]=SNOW_SAVE("multiplayer-choice.ini");
// static constexpr char directoryHost[]="127.0.0.1"; // 本机联调入口。
// 种子测试版只内置目录地址，区域和游戏服仍由服务端统一下发。
static constexpr char directoryHost[]="8.152.215.179";

#if 0 // 旧版从本地文件解析每个环境的 IP 和端口。联网只使用服务端下发的目录。
static std::string Trim(std::string_view text)
{
    auto first=text.find_first_not_of(" \t\r");
    if (first==text.npos) { return {}; }
    return std::string(text.substr(first,text.find_last_not_of(" \t\r")-first+1));
}

// 沿用原来连接设置的校验，只读取开发者提供的地址。
static bool ParseServer(std::string_view input,std::string& ip,std::uint16_t& port)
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

#endif
bool ServerEnvironment::Available() const
{
    // 目录允许连接且游戏节点握手成功，才可选择或自动进入。
    return Enabled() && (connection->Status()==State::RealmList || connection->Status()==State::Lobby);
}

snow::net::RoomClient& ServerDirectory::Client()
{
    // 浏览时尚未选服，界面可安全查询空名单和离线状态。
    static snow::net::RoomClient idle;
    return active<0?idle:*entries[active].connection;
}

void ServerDirectory::Open(double now)
{
    Close();
#if 0 // 已移至服务端，散文件、旧资源包和玩家存档均不能提供服务器列表。
#ifdef SNOW_PACKED_TERRAIN
    const auto data=ReadResource("servers.ini");
    std::istringstream input{std::string(data.begin(),data.end())};
#else
    std::ifstream input("servers.ini");
#endif
    std::string line;
    while (std::getline(input,line))
    {
        std::string_view text=line;
        if (text.starts_with("\xEF\xBB\xBF")) { text.remove_prefix(3); }
        text=text.substr(0,text.find_first_of(";#"));
        auto split=text.find('='),comma=text.find(',');
        if (split==text.npos || comma==text.npos || comma<split) { continue; }
        auto key=Trim(text.substr(0,split));
        auto name=Trim(text.substr(split+1,comma-split-1));
        if (key.empty() || key.find_first_of(" \t")!=key.npos || !snow::net::ValidNickname(name)) { continue; }
        if (std::any_of(entries.begin(),entries.end(),[&](const auto& e){ return e.key==key || e.name==name; })) { continue; }
        auto& entry=entries.emplace_back();
        entry.key=key;
        entry.name=name;
        if (!ParseServer(Trim(text.substr(comma+1)),entry.ip,entry.port)) { entry.port=0; }
    }

#endif
    // 只保存环境键和服号。旧的 IP 历史和玩家偏好文件都不能提供连接地址。
    std::ifstream saved(choicePath);
    if (!(saved>>preferredKey>>preferredRealm) || preferredRealm<1 || preferredRealm>255)
    {
        preferredKey.clear();
        preferredRealm=0;
        // 目录异步到达后再确定首次使用的环境。
    }
    Refresh(now);
}

void ServerDirectory::Close()
{
    catalog.Close();
    fetching=false;
    active=-1;
    entries.clear();
    preferredKey.clear();
    preferredRealm=0;
    retryAt=checkUntil=0;
}

void ServerDirectory::Refresh(double now)
{
    retryAt=now+10;
    // 原先有在线游戏服时直接 return。现在目录和游戏可分开部署，换服时也要获取最新 IP。
    // if (active>=0 || FirstAvailable()>=0) { ProbeRooms(now); return; }
    if (active<0 && FirstAvailable()<0) { entries.clear(); }
    fetching=catalog.Connect(directoryHost,snow::net::directoryPort);
    checkUntil=now+3;
}

void ServerDirectory::Probe(int index,double now)
{
    if (index<0 || index>=int(entries.size())) { return; }
    auto& e=entries[index];
    if (index==active || !e.Enabled() || e.ip.empty() || e.connection->Status()!=State::Offline) { return; }
    // e.connection.Connect(directoryHost,e.port,e.key); // 旧版各环境共用目录 IP。
    e.connection->Connect(e.ip.c_str(),e.key);
    // 各 IP 单独计时，切换到另一个环境不能延长旧连接或目录的等待时间。
    e.probeUntil=now+3;
}

void ServerDirectory::ProbeRooms(double now)
{
    for (int i=0;i<int(entries.size());++i) { Probe(i,now); }
}

void ServerDirectory::StopBrowsing()
{
    catalog.Close();
    fetching=false;
    // 保留已选中的连接。其他环境不会在攀登时常驻，也不占用房间名额。
    for (int i=0;i<int(entries.size());++i)
    {
        if (i!=active) { entries[i].connection->Disconnect(); }
    }
}

void ServerDirectory::UpdateProbes(double now)
{
    if (fetching)
    {
        auto event=catalog.Poll();
        if (event.type==snow::net::Event::Received || event.type==snow::net::Event::Disconnected ||
            event.type==snow::net::Event::Error || now>=checkUntil)
        {
            catalog.Close();
            fetching=false;
            snow::net::Message list{};
            if (event.type==snow::net::Event::Received && !event.realtime &&
                snow::net::Decode(event.bytes,list) && list.op==snow::net::Op::Environments)
            {
                // 停服或换 IP 后销毁旧连接和名单。开启与忙碌之间切换可复用同一连接。
                std::deque<ServerEnvironment> updated;
                int nextActive=-1;
                for (const auto& info:list.environments)
                {
                    auto& entry=updated.emplace_back();
                    entry.key=info.key;
                    entry.name=info.name;
                    entry.ip=info.ip;
                    entry.status=info.status;
                    for (int i=0;entry.Enabled() && i<int(entries.size());++i)
                    {
                        if (entries[i].key!=info.key || entries[i].ip!=info.ip) { continue; }
                        entry.connection=std::move(entries[i].connection);
                        entry.probeUntil=entries[i].probeUntil;
                        if (i==active) { nextActive=int(updated.size())-1; }
                        break;
                    }
                    if (!entry.connection) { entry.connection=std::make_unique<snow::net::RoomClient>(); }
                    if (preferredKey.empty() && entry.Enabled()) { preferredKey=info.key; }
                }
                entries.swap(updated);
                active=nextActive;
                ProbeRooms(now);
            }
        }
    }
    // 每帧非阻塞轮询。收到有效游戏服列表才算在线，不能只靠 UDP 连接成功。
    for (int i=0;i<int(entries.size());++i)
    {
        if (i==active) { continue; }
        auto& probe=*entries[i].connection;
        probe.Update();
        if (probe.Status()==State::Connecting && now>=entries[i].probeUntil) { probe.Disconnect(); }
    }
    if (now>=retryAt) { Refresh(now); }
}

bool ServerDirectory::Checking() const
{
    if (fetching) { return true; }
    for (const auto& e:entries) { if (e.connection->Status()==State::Connecting) { return true; } }
    return false;
}

int ServerDirectory::FirstAvailable() const
{
    for (int i=0;i<int(entries.size());++i) { if (entries[i].Available()) { return i; } }
    return -1;
}

bool ServerDirectory::Choose(int index,std::uint8_t realm)
{
    if (index<0 || index>=int(entries.size()) || !entries[index].Available()) { return false; }
    if (!entries[index].connection->SelectRealm(realm)) { return false; }
    active=index;
    StopBrowsing();
    return true;
}

int ServerDirectory::AutoSelect()
{
    // 记住的环境或服已关闭时，交给玩家选择，不自动从正式服切到测试服。
    for (int i=0;i<int(entries.size());++i)
    {
        auto& e=entries[i];
        if (e.key!=preferredKey) { continue; }
        if (e.connection->Status()==State::Connecting) { return -1; }
        if (!e.Available()) { break; }
        for (const auto& realm:e.connection->Realms())
        {
            if (preferredRealm && preferredRealm!=realm.id) { continue; }
            if (Choose(i,realm.id)) { return -1; }
            break;
        }
        if (e.Available()) { return i; }
    }
    return FirstAvailable();
}

void ServerDirectory::Remember()
{
    if (active<0 || Client().Status()!=State::Lobby) { return; }
    const auto& key=entries[active].key;
    if (key==preferredKey && preferredRealm==Client().RealmId()) { return; }
    preferredKey=key;
    preferredRealm=Client().RealmId();
    std::ofstream saved(choicePath);
    saved<<key<<" "<<preferredRealm<<"\n";
}
