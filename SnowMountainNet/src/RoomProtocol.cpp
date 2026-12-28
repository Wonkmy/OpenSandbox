#include "SnowNet/RoomProtocol.h"
#include <algorithm>

namespace snow::net
{
static constexpr std::uint8_t version=1;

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
        data.insert(data.end(),msg.counts.begin(),msg.counts.end());
        break;
    case Op::Join:
        data.push_back(msg.room);
        data.insert(data.end(),msg.name.begin(),msg.name.end());
        break;
    case Op::Roster:
        data.push_back(msg.room);
        putId(msg.self);
        for (const auto& member:msg.members)
        {
            putId(member.id);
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
        if (data.size()!=4+roomCount) { return false; }
        std::copy(data.begin()+4,data.end(),msg.counts.begin());
        return *std::max_element(msg.counts.begin(),msg.counts.end())<=roomCapacity;
    case Op::Join:
        if (data.size()<5 || data.size()>5+48) { return false; }
        msg.room=data[4];
        msg.name.assign(data.begin()+5,data.end());
        return true; // 具体房间号和昵称由服务器判断，便于返回拒绝原因。
    case Op::Leave: return data.size()==4;
    case Op::Rejected:
        if (data.size()!=5 || data[4]<1 || data[4]>static_cast<std::uint8_t>(Rejection::BadName)) { return false; }
        msg.reason=static_cast<Rejection>(data[4]);
        return true;
    case Op::Roster: break;
    default: return false;
    }

    if (data.size()<9 || data[4]>=roomCount) { return false; }
    msg.room=data[4];
    std::size_t pos=5;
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
        if (data.size()-pos<5 || msg.members.size()>=roomCapacity) { return false; }
        auto id=getId();
        auto size=data[pos++];
        if (!id || size>data.size()-pos) { return false; }
        std::string name(data.begin()+pos,data.begin()+pos+size);
        if (!ValidNickname(name)) { return false; }
        for (const auto& member:msg.members) { if (member.id==id) { return false; } }
        msg.members.push_back({id,name});
        foundSelf|=id==msg.self;
        pos+=size;
    }
    return foundSelf;
}
}
