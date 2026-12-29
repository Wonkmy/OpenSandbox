#include "RoomServer.h"
#include "../../vendor/cJSON/cJSON.h"
#include <algorithm>
#include <charconv>
#include <cstdio>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <utility>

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

// 未知字段和重复字段直接报错，避免手填时拼错字段却静默沿用默认配置。
static void CheckObject(const cJSON* object,std::initializer_list<std::string_view> fields)
{
    if (!cJSON_IsObject(object)) { throw std::runtime_error("应为 JSON 对象"); }
    for (auto* item=object->child;item;item=item->next)
    {
        std::string_view key=item->string;
        if (fields.size() && std::find(fields.begin(),fields.end(),key)==fields.end())
        {
            throw std::runtime_error(std::string("未知字段 ")+item->string);
        }
        if (cJSON_GetObjectItemCaseSensitive(object,item->string)!=item)
        {
            throw std::runtime_error(std::string("重复字段 ")+item->string);
        }
    }
}

static std::string ReadText(const cJSON* object,const char* field)
{
    const char* text=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(object,field));
    if (!text) { throw std::runtime_error(std::string(field)+" 必须是字符串"); }
    return text;
}

static EnvironmentStatus ReadStatus(const cJSON* env,bool hasIp)
{
    // 兼容旧版 JSON。显式设置状态后，关服无需删除原有 IP 和游戏服清单。
    if (!cJSON_GetObjectItemCaseSensitive(env,"status"))
    {
        return hasIp?EnvironmentStatus::Open:EnvironmentStatus::Closed;
    }
    auto status=ReadText(env,"status");
    if (status=="open" || status=="开启") { return EnvironmentStatus::Open; }
    if (status=="closed" || status=="未开启") { return EnvironmentStatus::Closed; }
    if (status=="busy" || status=="忙碌") { return EnvironmentStatus::Busy; }
    if (status=="unavailable" || status=="不可用") { return EnvironmentStatus::Unavailable; }
    throw std::runtime_error("status 请填 open（开启）、closed（未开启）、busy（忙碌）或 unavailable（不可用）");
}

static int ReadNumber(const cJSON* object,const char* field,int limit,int fallback=0)
{
    auto* item=cJSON_GetObjectItemCaseSensitive(object,field);
    if (!item && fallback) { return fallback; }
    if (!cJSON_IsNumber(item) || item->valuedouble!=item->valueint || item->valueint<1 || item->valueint>limit)
    {
        throw std::runtime_error(std::string(field)+" 必须是 1~"+std::to_string(limit)+" 的整数");
    }
    return item->valueint;
}

// 只有有差异的山和单间才需要填写。JSON 中编号从 1 开始，内部数组从 0 开始。
static void ReadRooms(const cJSON* realm,RealmConfig& spec,int defaultRooms,int defaultCapacity,std::string& at)
{
    int rooms=ReadNumber(realm,"rooms",255,defaultRooms);
    int capacity=ReadNumber(realm,"capacity",maxRoomPlayers,defaultCapacity);
    for (auto& list:spec.capacities) { list.assign(rooms,static_cast<std::uint8_t>(capacity)); }
    auto* changes=cJSON_GetObjectItemCaseSensitive(realm,"mountains");
    if (changes)
    {
        // 记录当前字段，填错单间人数时能直接定位到具体游戏服和山脉。
        const auto realmPath=at;
        at=realmPath+".mountains";
        CheckObject(changes,{});
        for (auto* mountain=changes->child;mountain;mountain=mountain->next)
        {
            at=realmPath+".mountains."+mountain->string;
            int id=ConfigNumber(mountain->string);
            if (id<1 || id>mountainCount || std::to_string(id)!=mountain->string)
            {
                throw std::runtime_error("mountains 的山脉编号应为 1~5");
            }
            CheckObject(mountain,{"rooms","capacity","overrides"});
            int count=ReadNumber(mountain,"rooms",255,rooms);
            int limit=ReadNumber(mountain,"capacity",maxRoomPlayers,capacity);
            auto& list=spec.capacities[id-1];
            list.assign(count,static_cast<std::uint8_t>(limit));
            auto* overrides=cJSON_GetObjectItemCaseSensitive(mountain,"overrides");
            if (!overrides) { continue; }
            at+=".overrides";
            CheckObject(overrides,{});
            for (auto* room=overrides->child;room;room=room->next)
            {
                int number=ConfigNumber(room->string);
                if (!number || number>count || std::to_string(number)!=room->string)
                {
                    throw std::runtime_error(std::string(mountains[id-1])+" 的房号 "+room->string+" 无效，请填 1~"+std::to_string(count));
                }
                list[number-1]=static_cast<std::uint8_t>(ReadNumber(overrides,room->string,maxRoomPlayers));
            }
        }
        at=realmPath;
    }
    std::size_t seats=0;
    for (const auto& mountain:spec.capacities) { for (auto n:mountain) { seats+=n; } }
    if (seats>=maxConnections) { throw std::runtime_error("单个游戏服最多 4094 个名额，需为大厅留位"); }
}

bool LoadServerConfig(const std::filesystem::path& file,std::vector<EnvironmentConfig>& entries,int& outboundMbps)
{
    std::ifstream input(file,std::ios::binary);
    if (!input) { std::fprintf(stderr,"无法读取服务器程序旁的 servers.json。\n"); return false; }
    std::string data{std::istreambuf_iterator<char>(input),std::istreambuf_iterator<char>()};
    if (input.bad() || data.find('\0')!=data.npos || data.find("\\u0000")!=data.npos)
    {
        std::fprintf(stderr,"servers.json 读取失败或含空字符，请使用 UTF-8 保存。\n");
        return false;
    }
    const char* end=nullptr;
    std::unique_ptr<cJSON,decltype(&cJSON_Delete)> root(cJSON_ParseWithOpts(data.c_str(),&end,1),cJSON_Delete);
    if (!root)
    {
        int line=1;
        if (end) { line+=int(std::count(data.c_str(),end,'\n')); }
        std::fprintf(stderr,"servers.json 第 %d 行附近有 JSON 语法错误，请检查引号、逗号和括号。\n",line);
        return false;
    }
    std::string at="根节点";
    try
    {
        CheckObject(root.get(),{"defaults","environments"});
        at="defaults";
        auto* defaults=cJSON_GetObjectItemCaseSensitive(root.get(),"defaults");
        CheckObject(defaults,{"rooms","capacity","outboundMbps"});
        outboundMbps=ReadNumber(defaults,"outboundMbps",10000,3);
        int rooms=ReadNumber(defaults,"rooms",255);
        int capacity=ReadNumber(defaults,"capacity",maxRoomPlayers);
        at="environments";
        auto* environments=cJSON_GetObjectItemCaseSensitive(root.get(),"environments");
        if (!cJSON_IsArray(environments) || cJSON_GetArraySize(environments)>255)
        {
            throw std::runtime_error("应为最多 255 个环境的数组");
        }
        for (auto* env=environments->child;env;env=env->next)
        {
            at="environments["+std::to_string(entries.size())+"]";
            CheckObject(env,{"id","name","ip","status","realms"});
            EnvironmentConfig entry;
            auto& info=entry.info;
            info.key=ReadText(env,"id");
            info.name=ReadText(env,"name");
            info.ip=ReadText(env,"ip");
            if (!ValidEnvironmentKey(info.key) || !ValidNickname(info.name)) { throw std::runtime_error("环境标识或名称无效"); }
            at=info.key;
            info.status=ReadStatus(env,!info.ip.empty());
            if (info.Enabled() && info.ip.empty()) { throw std::runtime_error("开启或忙碌的环境必须填写 IP"); }
            if (!info.ip.empty() && !ValidGameIp(info.ip)) { throw std::runtime_error("ip 请填不带端口的 IPv4 或空字符串"); }
            for (const auto& other:entries)
            {
                if (other.info.key==info.key || other.info.name==info.name) { throw std::runtime_error("重复的环境标识或名称"); }
                if (!info.ip.empty() && other.info.ip==info.ip) { throw std::runtime_error("不同环境不能共用同一个 IP"); }
            }
            at=info.key+".realms";
            auto* realms=cJSON_GetObjectItemCaseSensitive(env,"realms");
            if (!cJSON_IsArray(realms) || cJSON_GetArraySize(realms)>255) { throw std::runtime_error("应为最多 255 个游戏服的数组"); }
            // 原先只按 IP 判断。未开启和不可用的环境允许预先填写 IP，暂不配置游戏服。
            if (info.Enabled() && !realms->child) { throw std::runtime_error("开启或忙碌的环境至少需要一个游戏服"); }
            for (auto* realm=realms->child;realm;realm=realm->next)
            {
                at=info.key+".realms["+std::to_string(entry.realms.size())+"]";
                CheckObject(realm,{"id","name","rooms","capacity","mountains"});
                RealmConfig spec;
                spec.id=static_cast<std::uint8_t>(ReadNumber(realm,"id",255));
                spec.name=ReadText(realm,"name");
                if (!ValidNickname(spec.name)) { throw std::runtime_error("游戏服名称应为 1~12 个有效字符"); }
                // 编号和名称只在本环境内要求唯一，跨环境允许同名同号。
                for (const auto& other:entry.realms)
                {
                    if (other.id==spec.id || other.name==spec.name) { throw std::runtime_error("本环境内游戏服编号或名称重复"); }
                }
                ReadRooms(realm,spec,rooms,capacity,at);
                entry.realms.push_back(std::move(spec));
            }
            entries.push_back(std::move(entry));
        }
    }
    catch (const std::runtime_error& error)
    {
        std::fprintf(stderr,"servers.json 的 %s 配置错误：%s\n",at.c_str(),error.what());
        return false;
    }
    return true;
}

#if 0 // 旧的两份 INI 解析保留供对照，启动时只读取 servers.json，不再把游戏服列表套用到所有环境。
bool LoadEnvironments(const std::filesystem::path& file,std::vector<EnvironmentInfo>& entries)
{
    std::ifstream input(file);
    if (!input) { std::fprintf(stderr,"无法读取服务器程序旁的 servers.ini。\n"); return false; }
    int lineNumber=0;
    auto fail=[&](const char* reason)
    {
        std::fprintf(stderr,"servers.ini 第 %d 行：%s\n",lineNumber,reason);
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
        auto split=text.find('='),comma=text.rfind(',');
        if (split==text.npos || comma==text.npos || comma<=split) { return fail("请使用 标识=环境名,IPv4"); }
        auto key=Trim(text.substr(0,split));
        auto name=Trim(text.substr(split+1,comma-split-1));
        auto value=Trim(text.substr(comma+1));
        if (!ValidEnvironmentKey(key) || !ValidNickname(name)) { return fail("环境标识或名称无效"); }
        /* 原先每个环境分配独立端口。现在环境只能提供地址，不能覆盖游戏端口。
        auto port=ParsePort(value);
        if (!value.empty() && !port && value!="0") { return fail("游戏端口必须为 0~65535 的整数"); }
        if (port==directoryPort) { return fail("游戏端口不能占用目录端口"); }
        */
        if (!value.empty() && !ValidGameIp(value)) { return fail("请填写不带端口的 IPv4 地址，或留空关闭"); }
        for (const auto& other:entries)
        {
            if (other.key==key || other.name==name) { return fail("环境标识或名称重复"); }
            if (!value.empty() && value==other.ip) { return fail("不同环境不能共用同一个 IP"); }
        }
        if (entries.size()>=255) { return fail("环境数量超过 255"); }
        entries.push_back({std::string(key),std::string(name),std::string(value)});
    }
    if (input.bad()) { return fail("读取文件失败"); }
    return true;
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
        // 单间覆盖与整座山的默认容量使用同一个六人上限。
        if (field!=&current->count && value>maxRoomPlayers) { return fail("单房人数上限为 1~6 人"); }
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
    // 同一个环境的多个游戏服共用一个 ENet 主机，其他环境独立计数。
    auto total=seats*realms.size();
    sessions.resize(std::min(total+64,maxConnections));
    std::printf("游戏服 %zu 个，每服 %zu 个登山名额，含大厅的总连接上限 %zu\n",realms.size(),seats,sessions.size());
    if (total>=maxConnections) { std::printf("注意：全部游戏服的名额总和超过本环境可同时连接的人数。\n"); }
    return true;
}
#endif
}
