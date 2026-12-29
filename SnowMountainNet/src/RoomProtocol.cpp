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
static constexpr std::uint8_t version=3;

// 移动包固定 34 字节。显式写入大端序，不依赖客户端、服务端的结构体布局。
Bytes EncodeMotion(const Motion& pose)
{
    Bytes data;
    data.reserve(34);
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
    return data;
}

bool DecodeMotion(const Bytes& data,Motion& pose)
{
    if (data.size()!=34 || data[0]!='S' || data[1]!='M' || data[2]!=version || data[3]!='P') { return false; }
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
    Bytes data={'S','M',version,static_cast<std::uint8_t>(msg.op)};
    auto putId=[&](std::uint32_t id)
    {
        for (int shift=24;shift>=0;shift-=8) { data.push_back(static_cast<std::uint8_t>(id>>shift)); }
    };
    switch (msg.op)
    {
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
            }
        }
        break;
    case Op::Join:
        data.push_back(msg.mountain);
        data.push_back(msg.room);
        data.insert(data.end(),msg.name.begin(),msg.name.end());
        break;
    case Op::Roster:
        data.push_back(msg.mountain);
        data.push_back(msg.room);
        putId(msg.self);
        for (const auto& member:msg.members)
        {
            putId(member.id);
            data.push_back(member.slot);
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
    if (data.size()<4 || data[0]!='S' || data[1]!='M' || data[2]!=version) { return false; }
    msg=Message{static_cast<Op>(data[3])};
    switch (msg.op)
    {
    case Op::Counts:
    {
        /* 旧版固定五个计数，现按每座山自己的房间数解析。
        if (data.size()!=4+roomCount) { return false; }
        std::copy(data.begin()+4,data.end(),msg.counts.begin());
        return *std::max_element(msg.counts.begin(),msg.counts.end())<=roomCapacity;
        */
        std::size_t pos=4;
        for (auto& list:msg.rooms)
        {
            if (pos>=data.size()) { return false; }
            std::size_t count=data[pos++];
            if (!count || count*2>data.size()-pos) { return false; }
            list.resize(count);
            for (auto& room:list)
            {
                room.players=data[pos++];
                room.capacity=data[pos++];
                if (!room.capacity || room.players>room.capacity) { return false; }
            }
        }
        return pos==data.size();
    }
    case Op::Join:
        // 旧布局 msg.room=data[4]，昵称从第 5 字节偏移开始。
        if (data.size()<6 || data.size()>6+48) { return false; }
        msg.mountain=data[4];
        msg.room=data[5];
        msg.name.assign(data.begin()+6,data.end());
        return true; // 具体房间号和昵称由服务器判断，便于返回拒绝原因。
    case Op::Leave: return data.size()==4;
    case Op::Rejected:
        if (data.size()!=5 || data[4]<1 || data[4]>static_cast<std::uint8_t>(Rejection::BadName)) { return false; }
        msg.reason=static_cast<Rejection>(data[4]);
        return true;
    case Op::Roster: break;
    default: return false;
    }

    // 旧版名单只携带一个下标，现须同时核对山脉和房号。
    if (data.size()<10 || data[4]>=mountainCount || data[5]==lobby) { return false; }
    msg.mountain=data[4];
    msg.room=data[5];
    std::size_t pos=6;
    auto getId=[&]()
    {
        std::uint32_t id=0;
        for (int i=0;i<4;++i) { id=(id<<8)|data[pos++]; }
        return id;
    };
    msg.self=getId();
    bool foundSelf=false;
    while (pos<data.size())
    {
        // 单间容量通过大厅下发，解码时先守住协议上限，客户端再核对实际容量。
        if (data.size()-pos<6 || msg.members.size()>=255) { return false; }
        auto id=getId();
        auto slot=data[pos++];
        auto size=data[pos++];
        if (!id || size>data.size()-pos) { return false; }
        std::string name(data.begin()+pos,data.begin()+pos+size);
        if (!ValidNickname(name)) { return false; }
        for (const auto& member:msg.members) { if (member.id==id || member.slot==slot) { return false; } }
        msg.members.push_back({id,name,slot});
        foundSelf|=id==msg.self;
        pos+=size;
    }
    return foundSelf;
}
}
