#include "SnowNet/RoomProtocol.h"
#include <algorithm>
#include <bit>
#include <cmath>

namespace snow::net
{
// 版本 1 只传山脉号，不能把旧包中的昵称首字节当成房间号。
// static constexpr std::uint8_t version=1;
// v2 只有房间消息。v3 增加移动通道和每次入房独立的玩家 ID。
// static constexpr std::uint8_t version=2;
// v4 增加房间环境、相机和头灯，旧客户端需与服务器一起更新。
// static constexpr std::uint8_t version=3;
// static constexpr std::uint8_t version=4;
// static constexpr std::uint8_t version=5; // v6 不再传定时快门时间。
// static constexpr std::uint8_t version=6; // v7 名单附带本人的重连凭据。
// static constexpr std::uint8_t version=7; // v8 先选游戏服，再收该服的房间目录。
static constexpr std::uint8_t version=8;

// 普通移动包 39 字节，三脚架只附加位置和朝向共 20 字节。
static constexpr std::size_t motionBytes=39;
Bytes EncodeMotion(const Motion& pose)
{
    Bytes data;
    data.reserve(pose.stand.placed?motionBytes+20:motionBytes);
    data.insert(data.end(),{'S','M',version,'P'});
    auto word=[&](std::uint32_t n)
    {
        for (int shift=24;shift>=0;shift-=8) { data.push_back(static_cast<std::uint8_t>(n>>shift)); }
    };
    word(pose.id);
    word(pose.ms);
    for (float v:{pose.x,pose.y,pose.z,pose.yaw,pose.pitch}) { word(std::bit_cast<std::uint32_t>(v)); }
    data.push_back(static_cast<std::uint8_t>(pose.gait));
    data.push_back(pose.segment);
    data.push_back(pose.lamp?1:0);
    data.push_back(pose.camera);
    data.push_back(pose.shutter);
    data.push_back(pose.site);
    data.push_back(pose.zoom);
    const auto& s=pose.stand;
    if (s.placed)
    {
        // word(s.untilMs); // 包长度已能区分是否架机。
        for (float v:{s.x,s.y,s.z,s.yaw,s.pitch}) { word(std::bit_cast<std::uint32_t>(v)); }
    }
    return data;
}

bool DecodeMotion(const Bytes& data,Motion& pose)
{
    if (data.size()!=motionBytes && data.size()!=motionBytes+20) { return false; }
    if (data[0]!='S' || data[1]!='M' || data[2]!=version || data[3]!='P') { return false; }
    if (data[34]>1 || data[37]>10) { return false; }
    if (data[32]>static_cast<std::uint8_t>(Gait::Slide)) { return false; }
    int pos=4;
    auto word=[&]()
    {
        std::uint32_t n=0;
        for (int i=0;i<4;++i) { n=(n<<8)|data[pos++]; }
        return n;
    };
    pose.id=word();
    pose.ms=word();
    for (float* v:{&pose.x,&pose.y,&pose.z,&pose.yaw,&pose.pitch})
    {
        *v=std::bit_cast<float>(word());
        if (!std::isfinite(*v) || std::abs(*v)>100000.f) { return false; }
    }
    pose.gait=static_cast<Gait>(data[32]);
    pose.segment=data[33];
    pose.lamp=data[34]!=0;
    pose.camera=data[35];
    pose.shutter=data[36];
    pose.site=data[37];
    pose.zoom=data[38];
    auto& s=pose.stand;
    s={};
    if (data.size()>motionBytes)
    {
        pos=int(motionBytes);
        s.placed=true;
        for (float* v:{&s.x,&s.y,&s.z,&s.yaw,&s.pitch})
        {
            *v=std::bit_cast<float>(word());
            if (!std::isfinite(*v) || std::abs(*v)>100000.f) { return false; }
        }
        if (std::abs(s.yaw)>3.142f || std::abs(s.pitch)>1.58f) { return false; }
    }
    return pose.id && std::abs(pose.yaw)<=3.142f && std::abs(pose.pitch)<=1.58f;
}

// 按 UTF-8 码点限制长度，避免把一个汉字算成三个字符，也不允许控制符和空白昵称。
bool ValidNickname(std::string_view name)
{
    if (name.empty() || name.size()>48) { return false; }
    int count=0;
    bool visible=false;
    for (std::size_t pos=0;pos<name.size();)
    {
        auto lead=static_cast<std::uint8_t>(name[pos++]);
        if (++count>12 || (lead>=0x80 && lead<0xc2) || lead>0xf4) { return false; }
        int extra=lead<0x80?0:lead<0xe0?1:lead<0xf0?2:3;
        if (extra>name.size()-pos) { return false; }
        std::uint32_t code=extra?lead&(0x3f>>extra):lead;
        for (int i=0;i<extra;++i)
        {
            auto next=static_cast<std::uint8_t>(name[pos++]);
            if ((next&0xc0)!=0x80) { return false; }
            code=(code<<6)|(next&0x3f);
        }
        if ((extra==2 && code<0x800) || (extra==3 && code<0x10000) ||
            (code>=0xd800 && code<=0xdfff) || code>0x10ffff || code<32 ||
            (code>=127 && code<=159) || (code>=0x200b && code<=0x200f) ||
            (code>=0x2028 && code<=0x202e) || (code>=0x2060 && code<=0x206f) || code==0xfeff)
        {
            return false;
        }
        if (code!=32 && code!=0xa0 && code!=0x3000 && (code<0x2000 || code>0x200a)) { visible=true; }
    }
    return visible;
}

// 整数按高字节在前写入，不在网络上传输编译器对齐后的 C++ 结构体。
Bytes Encode(const Message& msg)
{
    // 可靠通道的第 5 字节是游戏服编号，未选服连接只能接收公开服名。
    Bytes data={'S','M',version,static_cast<std::uint8_t>(msg.op),msg.realm};
    auto putId=[&](std::uint32_t id)
    {
        for (int shift=24;shift>=0;shift-=8) { data.push_back(static_cast<std::uint8_t>(id>>shift)); }
    };
    auto putLook=[&](const Appearance& look)
    {
        data.insert(data.end(),look.style.begin(),look.style.end());
        data.insert(data.end(),look.color.begin(),look.color.end());
    };
    switch (msg.op)
    {
    case Op::Realms:
        if (msg.realms.empty() || msg.realms.size()>255) { return {}; }
        data.push_back(static_cast<std::uint8_t>(msg.realms.size()));
        for (const auto& info:msg.realms)
        {
            if (!info.id || !ValidNickname(info.name)) { return {}; }
            data.push_back(info.id);
            data.push_back(static_cast<std::uint8_t>(info.name.size()));
            data.insert(data.end(),info.name.begin(),info.name.end());
        }
        break;
    case Op::SelectRealm: break;
    case Op::Counts:
        // data.insert(data.end(),msg.counts.begin(),msg.counts.end());
        // 大厅仅收到各房间人数与上限，不包含其他玩家的身份信息。
        for (const auto& list:msg.rooms)
        {
            if (list.empty() || list.size()>255) { return {}; }
            data.push_back(static_cast<std::uint8_t>(list.size()));
            for (const auto& room:list)
            {
                data.push_back(room.players);
                data.push_back(room.capacity);
                data.push_back(room.held);
            }
        }
        break;
    case Op::Resume:
        data.push_back(msg.mountain);
        data.push_back(msg.room);
        putId(msg.self);
        for (auto part:msg.ticket) { putId(part); }
        break;
    case Op::Join:
        data.push_back(msg.mountain);
        data.push_back(msg.room);
        putLook(msg.look);
        data.insert(data.end(),msg.name.begin(),msg.name.end());
        break;
    case Op::World:
    case Op::Roster:
        data.push_back(msg.mountain);
        data.push_back(msg.room);
        // 入房名单自带环境首帧，场景加载再快也不会先出现本机的早晨。
        putId(msg.world.ms);
        putId(msg.world.hazardMs);
        putId(std::bit_cast<std::uint32_t>(msg.world.x));
        putId(std::bit_cast<std::uint32_t>(msg.world.z));
        data.push_back(msg.world.site);
        if (msg.op==Op::World) { break; }
        putId(msg.self);
        for (auto part:msg.ticket) { putId(part); }
        for (const auto& member:msg.members)
        {
            putId(member.id);
            data.push_back(member.slot);
            putLook(member.look);
            data.push_back(static_cast<std::uint8_t>(member.name.size()));
            data.insert(data.end(),member.name.begin(),member.name.end());
        }
        break;
    case Op::Leave: break;
    case Op::Rejected: data.push_back(static_cast<std::uint8_t>(msg.reason)); break;
    }
    return data;
}

bool Decode(const Bytes& data,Message& msg)
{
    if (data.size()<5 || data[0]!='S' || data[1]!='M' || data[2]!=version) { return false; }
    msg=Message{static_cast<Op>(data[3])};
    msg.realm=data[4];
    if ((msg.op==Op::Realms)!=(msg.realm==0)) { return false; }
    std::size_t pos=7;
    auto getId=[&]()
    {
        std::uint32_t id=0;
        for (int i=0;i<4;++i) { id=(id<<8)|data[pos++]; }
        return id;
    };
    auto readLook=[&](std::size_t index,Appearance& look)
    {
        if (index+8>data.size()) { return false; }
        for (auto& v:look.style) { v=data[index++]; if (v>=5) { return false; } }
        for (auto& v:look.color) { v=data[index++]; if (v>=24) { return false; } }
        return true;
    };
    switch (msg.op)
    {
    case Op::Realms:
    {
        if (data.size()<6 || !data[5]) { return false; }
        std::array<bool,256> seen{};
        pos=6;
        for (int i=0;i<data[5];++i)
        {
            if (data.size()-pos<2) { return false; }
            auto id=data[pos++],length=data[pos++];
            if (!id || seen[id] || length>data.size()-pos) { return false; }
            std::string name(data.begin()+pos,data.begin()+pos+length);
            if (!ValidNickname(name)) { return false; }
            msg.realms.push_back({id,name});
            seen[id]=true;
            pos+=length;
        }
        return pos==data.size();
    }
    case Op::SelectRealm: return data.size()==5;
    case Op::Counts:
    {
        /* 旧版固定五个计数，现按每座山自己的房间数解析。
        if (data.size()!=4+roomCount) { return false; }
        std::copy(data.begin()+4,data.end(),msg.counts.begin());
        return *std::max_element(msg.counts.begin(),msg.counts.end())<=roomCapacity;
        */
        pos=5;
        for (auto& list:msg.rooms)
        {
            if (pos>=data.size()) { return false; }
            std::size_t count=data[pos++];
            if (!count || count*3>data.size()-pos) { return false; }
            list.resize(count);
            for (auto& room:list)
            {
                room.players=data[pos++];
                room.capacity=data[pos++];
                room.held=data[pos++];
                if (!room.capacity || room.players+room.held>room.capacity) { return false; }
            }
        }
        return pos==data.size();
    }
    case Op::Resume:
        if (data.size()!=27 || data[5]>=mountainCount || data[6]==lobby) { return false; }
        msg.mountain=data[5];
        msg.room=data[6];
        msg.self=getId();
        for (auto& part:msg.ticket) { part=getId(); }
        return msg.self && msg.ticket!=ResumeTicket{};
    case Op::Join:
        // 旧布局 msg.room=data[4]，昵称从第 5 字节偏移开始。
        if (data.size()<15 || data.size()>15+48 || !readLook(7,msg.look)) { return false; }
        msg.mountain=data[5];
        msg.room=data[6];
        // v5 在昵称前放款式和色号，v8 新增一个服号字节。
        msg.name.assign(data.begin()+15,data.end());
        return true; // 具体房间号和昵称由服务器判断，便于返回拒绝原因。
    case Op::Leave: return data.size()==5;
    case Op::Rejected:
        if (data.size()!=6 || data[5]<1 || data[5]>static_cast<std::uint8_t>(Rejection::Expired)) { return false; }
        msg.reason=static_cast<Rejection>(data[5]);
        return true;
    case Op::World:
    case Op::Roster: break;
    default: return false;
    }

    // 旧版名单只携带一个下标，现须同时核对山脉和房号。
    if (data.size()<24 || data[5]>=mountainCount || data[6]==lobby) { return false; }
    msg.mountain=data[5];
    msg.room=data[6];
    auto& world=msg.world;
    world.ms=getId();
    world.hazardMs=getId();
    world.x=std::bit_cast<float>(getId());
    world.z=std::bit_cast<float>(getId());
    world.site=data[pos++];
    if (!std::isfinite(world.x) || !std::isfinite(world.z) || std::abs(world.x)>100000.f || std::abs(world.z)>100000.f ||
        world.site>10 || (world.site && (!hazardDurationMs[msg.mountain] || world.hazardMs>world.ms ||
        (msg.mountain!=2 && world.site!=1)))) { return false; }
    if (msg.op==Op::World) { return pos==data.size(); }
    if (data.size()-pos<20) { return false; }
    msg.self=getId();
    for (auto& part:msg.ticket) { part=getId(); }
    if (!msg.self || msg.ticket==ResumeTicket{}) { return false; }
    bool foundSelf=false;
    while (pos<data.size())
    {
        // 单间容量通过大厅下发，解码时先守住协议上限，客户端再核对实际容量。
        if (data.size()-pos<14 || msg.members.size()>=255) { return false; }
        auto id=getId();
        auto slot=data[pos++];
        Appearance look;
        if (!readLook(pos,look)) { return false; }
        pos+=8;
        auto size=data[pos++];
        if (!id || size>data.size()-pos) { return false; }
        std::string name(data.begin()+pos,data.begin()+pos+size);
        if (!ValidNickname(name)) { return false; }
        for (const auto& member:msg.members) { if (member.id==id || member.slot==slot) { return false; } }
        msg.members.push_back({id,name,slot,look});
        foundSelf|=id==msg.self;
        pos+=size;
    }
    return foundSelf;
}
}
