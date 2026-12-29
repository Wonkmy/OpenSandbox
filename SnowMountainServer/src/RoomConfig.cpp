#include "RoomServer.h"
#include <algorithm>
#include <charconv>
#include <cstdio>
#include <fstream>

namespace snow::net
{
static std::string_view Trim(std::string_view text)
{
    auto begin=text.find_first_not_of(" \t\r");
    if (begin==text.npos) { return {}; }
    return text.substr(begin,text.find_last_not_of(" \t\r")-begin+1);
}

// 房间编号、数量和上限在协议中均占一个字节，0 留给无效配置。
static int ConfigNumber(std::string_view text)
{
    text=Trim(text);
    if (text.empty()) { return 0; }
    int value=0;
    auto end=text.data()+text.size();
    auto result=std::from_chars(text.data(),end,value);
    if (result.ec!=std::errc{} || result.ptr!=end || value<1 || value>255) { return 0; }
    return value;
}

bool RoomServer::LoadRooms(const std::filesystem::path& config)
{
    std::ifstream input(config);
    if (!input)
    {
        std::fprintf(stderr,"无法读取 rooms.ini，请将配置文件放在服务器程序旁。\n");
        return false;
    }
    struct Settings
    {
        bool defined=false;
        int count=0,capacity=0;
        std::array<int,255> overrides{};
    };
    std::array<Settings,mountainCount> settings{};
    Settings* current=nullptr;
    bool readingRealms=false,hasRealms=false;
    int lineNumber=0;
    auto fail=[&](const char* reason)
    {
        std::fprintf(stderr,"rooms.ini 第 %d 行：%s\n",lineNumber,reason);
        return false;
    };
    std::string line;
    while (std::getline(input,line))
    {
        ++lineNumber;
        std::string_view text=line;
        if (lineNumber==1 && text.starts_with("\xEF\xBB\xBF")) { text.remove_prefix(3); }
        text=Trim(text.substr(0,text.find_first_of(";#")));
        if (text.empty()) { continue; }
        if (text.front()=='[' && text.back()==']')
        {
            readingRealms=text=="[realms]";
            if (readingRealms)
            {
                if (hasRealms) { return fail("重复的 [realms] 区段"); }
                hasRealms=true;
                continue;
            }
            int id=ConfigNumber(text.substr(1,text.size()-2));
            if (id<1 || id>mountainCount) { return fail("山脉编号应为 1~5"); }
            current=&settings[id-1];
            if (current->defined) { return fail("重复的山脉区段"); }
            current->defined=true;
            continue;
        }
        auto split=text.find('=');
        if (split==text.npos) { return fail("请使用 键=值"); }
        auto key=Trim(text.substr(0,split));
        if (readingRealms)
        {
            int id=ConfigNumber(key);
            auto name=Trim(text.substr(split+1));
            if (!id || !ValidNickname(name)) { return fail("游戏服编号应为 1~255，服名应为 1~12 个有效字符"); }
            for (const auto& [number,realm]:realms)
            {
                if (number==id || realm.name==name) { return fail("游戏服编号或名称重复"); }
            }
            realms[static_cast<std::uint8_t>(id)].name=name;
            continue;
        }
        if (!current) { return fail("请在山脉区段内使用 键=数值"); }
        int value=ConfigNumber(text.substr(split+1));
        if (!value) { return fail("数量或人数必须是 1~255 的整数"); }
        int* field=nullptr;
        if (key=="rooms") { field=&current->count; }
        else if (key=="capacity") { field=&current->capacity; }
        else if (key.starts_with("room."))
        {
            int number=ConfigNumber(key.substr(5));
            if (!number) { return fail("房间编号应为 1~255"); }
            field=&current->overrides[number-1];
        }
        else { return fail("未知配置项"); }
        if (*field) { return fail("重复配置项"); }
        *field=value;
    }
    if (input.bad()) { return fail("读取文件失败"); }

    if (realms.empty()) { return fail("请在 [realms] 下至少配置一个游戏服，例如 1=云海之巅"); }

    // 先读完再展开，单间设置与默认上限的书写顺序无关。
    std::size_t seats=0;
    for (int i=0;i<mountainCount;++i)
    {
        const auto& s=settings[i];
        if (!s.count || !s.capacity)
        {
            std::fprintf(stderr,"rooms.ini [%d] %s 缺少 rooms 或 capacity。\n",i+1,mountains[i]);
            return false;
        }
        // 原 rooms[i].resize(s.count) 只建一份，现在按相同配置分别创建。
        for (auto& [id,realm]:realms) { realm.rooms[i].resize(s.count); }
        for (int r=0;r<255;++r)
        {
            if (r>=s.count)
            {
                if (!s.overrides[r]) { continue; }
                std::fprintf(stderr,"rooms.ini [%d] 不存在 %d 号房，请调整 rooms 或删除该房间的配置。\n",i+1,r+1);
                return false;
            }
            auto capacity=static_cast<std::uint8_t>(s.overrides[r]?s.overrides[r]:s.capacity);
            for (auto& [id,realm]:realms) { realm.rooms[i][r].capacity=capacity; }
            seats+=capacity;
        }
    }
    // 大厅不占用登山名额，另留最多 64 个连接用于查看房间和准备物资。
    if (seats>=maxConnections)
    {
        std::fprintf(stderr,"rooms.ini 总名额 %zu 超过 %zu，需为大厅至少保留一个连接。\n",seats,maxConnections-1);
        return false;
    }
    // 可配置多个逻辑服，ENet 的物理并发上限由同一进程共享。
    auto total=seats*realms.size();
    sessions.resize(std::min(total+64,maxConnections));
    std::printf("游戏服 %zu 个，每服 %zu 个登山名额，含大厅的总连接上限 %zu\n",realms.size(),seats,sessions.size());
    if (total>=maxConnections) { std::printf("注意：全部游戏服的名额总和超过单进程可同时连接的人数。\n"); }
    return true;
}
}
