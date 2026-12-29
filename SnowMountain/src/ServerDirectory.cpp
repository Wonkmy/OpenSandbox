#include "ServerDirectory.h"
#include "ResourcePack.h"
#include <algorithm>
#include <charconv>
#include <fstream>
#include <sstream>
#include <string_view>

using snow::net::State;
static constexpr char choicePath[]=SNOW_SAVE("multiplayer-choice.ini");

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

bool ServerEnvironment::Available() const
{
    return connection.Status()==State::RealmList || connection.Status()==State::Lobby;
}

snow::net::RoomClient& ServerDirectory::Client()
{
    // 浏览时尚未选服，界面可安全查询空名单和离线状态。
    static snow::net::RoomClient idle;
    return active<0?idle:entries[active].connection;
}

void ServerDirectory::Open(double now)
{
    Close();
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

    // 只保存环境键和服号。旧的 IP 历史和玩家偏好文件都不能提供连接地址。
    std::ifstream saved(choicePath);
    if (!(saved>>preferredKey>>preferredRealm) || preferredRealm<1 || preferredRealm>255)
    {
        preferredKey.clear();
        preferredRealm=0;
        for (const auto& e:entries) { if (e.port) { preferredKey=e.key; break; } }
    }
    Refresh(now);
}

void ServerDirectory::Close()
{
    active=-1;
    entries.clear();
    preferredKey.clear();
    preferredRealm=0;
    retryAt=checkUntil=0;
}

void ServerDirectory::Refresh(double now)
{
    retryAt=now+10;
    checkUntil=now+3;
    for (int i=0;i<int(entries.size());++i)
    {
        auto& e=entries[i];
        if (i==active || !e.port || e.Available()) { continue; }
        e.connection.Connect(e.ip.c_str(),e.port);
    }
}

void ServerDirectory::StopBrowsing()
{
    // 保留已选中的连接。其他环境不会在攀登时常驻，也不占用房间名额。
    for (int i=0;i<int(entries.size());++i)
    {
        if (i!=active) { entries[i].connection.Disconnect(); }
    }
}

void ServerDirectory::UpdateProbes(double now)
{
    // 每帧非阻塞轮询。收到有效游戏服列表才算在线，不能只靠 UDP 连接成功。
    for (int i=0;i<int(entries.size());++i)
    {
        if (i==active) { continue; }
        auto& probe=entries[i].connection;
        probe.Update();
        if (probe.Status()==State::Connecting && now>=checkUntil) { probe.Disconnect(); }
    }
    if (now>=retryAt) { Refresh(now); }
}

bool ServerDirectory::Checking() const
{
    for (const auto& e:entries) { if (e.connection.Status()==State::Connecting) { return true; } }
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
    if (!entries[index].connection.SelectRealm(realm)) { return false; }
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
        if (e.connection.Status()==State::Connecting) { return -1; }
        if (!e.Available()) { break; }
        for (const auto& realm:e.connection.Realms())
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
