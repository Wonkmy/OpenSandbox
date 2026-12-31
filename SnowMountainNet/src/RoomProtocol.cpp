#include "SnowNet/RoomProtocol.h"
#include <algorithm>
#include <bit>
#include <charconv>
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
// static constexpr std::uint8_t version=8; // v9 新增环境目录，游戏服握手带上环境标识。
// static constexpr std::uint8_t version=9; // v10 环境目录由动态端口改为 IPv4。
// static constexpr std::uint8_t version=10; // v11 在每个环境的地址后增加一个状态字节。
// static constexpr std::uint8_t version=11; // v12 新增房内哨声，移动包长度不变。
// static constexpr std::uint8_t version=12; // v13 压缩姿态，上行单人、下行按接收者合包。
// static constexpr std::uint8_t version=13; // v14 名单增加共享篝火，点火和添柴走可靠通道。
// static constexpr std::uint8_t version=14; // v15 新增同伴救援、求救哨和重连时的救援快照。
// static constexpr std::uint8_t version=15; // v16 同房手势按事件可靠传送，不增加移动包大小。
// static constexpr std::uint8_t version=16; // v17 名单附登顶用时，新增峰顶合影。
// static constexpr std::uint8_t version=17; // v18 加入房内物资、庇护所和炉火快照。
// static constexpr std::uint8_t version=18; // v19 服务端从候选地基抽取一到两座庇护所。
static constexpr std::uint8_t version=19;

#if 0 // 原版逐条转发浮点坐标，六人同行时每个样本都需要独立的协议头。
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
#endif

namespace
{
// 普通记录 16 字节。保留完整入房 ID 和传送段号，时间只传低 16 位，接收端用差值插值。
constexpr std::uint8_t hasCamera=32,hasStand=64,widePosition=128;
void PutNumber(Bytes& data,std::uint32_t value,int bytes)
{
    for (int i=bytes-1;i>=0;--i) { data.push_back(static_cast<std::uint8_t>(value>>(8*i))); }
}

std::uint32_t ReadNumber(const Bytes& data,std::size_t& pos,int bytes)
{
    std::uint32_t value=0;
    while (bytes--) { value=(value<<8)|data[pos++]; }
    return value;
}

void WritePose(Bytes& data,const Motion& p)
{
    auto wide=[](const auto& point)
    {
        return std::max({std::abs(point.x),std::abs(point.y),std::abs(point.z)})>1023.96f;
    };
    // 常规山体以 1/32 米量化。超范围的自定义地形回退到浮点，不把坐标截在边界上。
    auto flags=static_cast<std::uint8_t>(static_cast<unsigned>(p.gait) | (p.lamp?4:0) | (static_cast<unsigned>(p.range)<<3));
    if (p.camera || p.zoom || p.shutter) { flags|=hasCamera; }
    if (p.stand.placed) { flags|=hasStand; }
    if (wide(p) || (p.stand.placed && wide(p.stand))) { flags|=widePosition; }
    auto point=[&](const auto& v)
    {
        for (float f:{v.x,v.y,v.z})
        {
            if (flags&widePosition) { PutNumber(data,std::bit_cast<std::uint32_t>(f),4); }
            else { PutNumber(data,static_cast<std::uint16_t>(std::lround(f*32)),2); }
        }
        // 水平方向首尾相连；俯仰用对称范围，平视时精确为 0。
        data.push_back(static_cast<std::uint8_t>(std::lround(v.yaw*(128.f/3.14159265f))));
        data.push_back(static_cast<std::uint8_t>(std::lround(v.pitch*(127.f/1.58f))+127));
    };
    data.push_back(flags);
    PutNumber(data,p.id,4);
    PutNumber(data,p.ms,2);
    data.push_back(p.segment);
    point(p);
    if (flags&hasCamera)
    {
        data.push_back(static_cast<std::uint8_t>(((p.camera+8)/17<<4) | ((p.zoom+8)/17)));
        data.push_back(p.shutter);
    }
    if (flags&hasStand) { point(p.stand); }
}

bool ReadPose(const Bytes& data,std::size_t& pos,Motion& p)
{
    if (data.size()-pos<16) { return false; }
    const auto flags=data[pos++];
    const std::size_t pointBytes=flags&widePosition?14:8;
    if (data.size()-pos<7+pointBytes+(flags&hasCamera?2:0)+(flags&hasStand?pointBytes:0)) { return false; }
    p={};
    p.gait=static_cast<Gait>(flags&3);
    p.lamp=(flags&4)!=0;
    p.range=static_cast<MotionRange>((flags>>3)&3);
    p.id=ReadNumber(data,pos,4);
    p.ms=ReadNumber(data,pos,2);
    p.segment=data[pos++];
    auto point=[&](auto& v)
    {
        for (float* f:{&v.x,&v.y,&v.z})
        {
            if (flags&widePosition) { *f=std::bit_cast<float>(ReadNumber(data,pos,4)); }
            else { *f=static_cast<std::int16_t>(ReadNumber(data,pos,2))/32.f; }
            if (!std::isfinite(*f) || std::abs(*f)>100000.f) { return false; }
        }
        v.yaw=static_cast<std::int8_t>(data[pos++])*(3.14159265f/128.f);
        if (data[pos]==255) { return false; }
        v.pitch=(int(data[pos++])-127)*(1.58f/127.f);
        return true;
    };
    if (!p.id || p.range>MotionRange::Far || !point(p)) { return false; }
    if (flags&hasCamera)
    {
        const auto lens=data[pos++];
        p.camera=static_cast<std::uint8_t>((lens>>4)*17);
        p.zoom=static_cast<std::uint8_t>((lens&15)*17);
        p.shutter=data[pos++];
    }
    p.stand.placed=(flags&hasStand)!=0;
    return !p.stand.placed || point(p.stand);
}
}

bool ImportantChange(const Motion& before,const Motion& after)
{
    // 只保证关键转折可靠到达。镜头微调、脚步仍可合并。
    return before.segment!=after.segment || before.shutter!=after.shutter || before.lamp!=after.lamp ||
           before.stand.placed!=after.stand.placed || before.camera!=after.camera ||
           (before.gait==Gait::Slide)!=(after.gait==Gait::Slide);
}

bool IsMotionPacket(const Bytes& data)
{
    // 关键动作与位置使用相同的快照格式，但经可靠通道传输。
    return data.size()>=4 && data[0]=='S' && data[1]=='M' && data[2]==version && (data[3]=='P' || data[3]=='B');
}

Bytes EncodeMotion(const Motion& pose)
{
    Bytes data;
    data.reserve(43);
    data.insert(data.end(),{'S','M',version,'P',pose.site});
    WritePose(data,pose);
    return data;
}

bool DecodeMotion(const Bytes& data,Motion& pose)
{
    if (data.size()<5 || data[0]!='S' || data[1]!='M' || data[2]!=version || data[3]!='P' || data[4]>10) { return false; }
    std::size_t pos=5;
    if (!ReadPose(data,pos,pose) || pos!=data.size() || pose.range!=MotionRange::Near) { return false; }
    pose.site=data[4];
    return true;
}

Bytes EncodeMotionBatch(std::uint32_t receiver,const MotionBatch& poses,std::size_t count)
{
    if (!count || count>poses.size()) { return {}; }
    Bytes data;
    data.reserve(8+count*38);
    data.insert(data.end(),{'S','M',version,'B'});
    PutNumber(data,receiver,4);
    for (std::size_t i=0;i<count;++i) { WritePose(data,poses[i]); }
    return data;
}

std::size_t DecodeMotionBatch(const Bytes& data,std::uint32_t receiver,MotionBatch& poses)
{
    if (data.size()<8 || data[0]!='S' || data[1]!='M' || data[2]!=version || data[3]!='B') { return 0; }
    std::size_t pos=4,count=0;
    if (ReadNumber(data,pos,4)!=receiver) { return 0; }
    while (pos<data.size())
    {
        if (count>=poses.size() || !ReadPose(data,pos,poses[count])) { return 0; }
        ++count;
    }
    return count;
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

bool ValidEnvironmentKey(std::string_view key)
{
    return !key.empty() && key.size()<=32 &&
        key.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")==key.npos;
}

// 配置和收包用同一套 IPv4 校验。只接受点分十进制单播地址，禁止附带端口。
bool ValidGameIp(std::string_view ip)
{
    if (ip.size()<7 || ip.size()>15) { return false; }
    const char* part=ip.data();
    const char* end=part+ip.size();
    for (int i=0;i<4;++i)
    {
        unsigned value=0;
        auto [next,error]=std::from_chars(part,end,value);
        if (error!=std::errc{} || value>255 || (next-part>1 && *part=='0')) { return false; }
        if (!i && (!value || value>=224)) { return false; }
        if (i==3) { return next==end; }
        if (next==end || *next!='.') { return false; }
        part=next+1;
    }
    return false;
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
    auto putText=[&](const std::string& text)
    {
        data.push_back(static_cast<std::uint8_t>(text.size()));
        data.insert(data.end(),text.begin(),text.end());
    };
    auto putInventory=[&](){ data.insert(data.end(),msg.inventory.begin(),msg.inventory.end()); };
    auto putPoint=[&](const auto& p)
    {
        for (float v:{p.x,p.y,p.z}) { putId(std::bit_cast<std::uint32_t>(v)); }
    };
    auto putShelter=[&]()
    {
        for (const auto& h:msg.huts)
        {
            data.push_back(h.placed);
            if (!h.placed) { continue; }
            putPoint(h);
            putId(h.endMs);
            data.push_back(h.repair);
        }
    };
    auto putItem=[&](const GroundItem& p)
    {
        putPoint(p);
        putId(p.id);
        putId(p.ms);
        data.push_back(p.item);
    };
    auto putFires=[&]()
    {
        putId(msg.fireUses);
        data.push_back(static_cast<std::uint8_t>(msg.fires.size()));
        for (const auto& fire:msg.fires)
        {
            putId(fire.id);
            putId(fire.litMs);
            putId(fire.endMs);
            putId(fire.fedMs);
            for (float v:{fire.x,fire.y,fire.z}) { putId(std::bit_cast<std::uint32_t>(v)); }
        }
    };
    auto putRescues=[&]()
    {
        data.push_back(static_cast<std::uint8_t>(msg.rescues.size()));
        for (const auto& r:msg.rescues)
        {
            data.push_back(static_cast<std::uint8_t>(r.state));
            putId(r.id); putId(r.downAt); putId(r.helper); putId(r.helpAt); putId(r.roseAt);
            for (float v:{r.x,r.y,r.z}) { putId(std::bit_cast<std::uint32_t>(v)); }
        }
    };
    switch (msg.op)
    {
    case Op::Environments:
        // 不同环境可以位于不同主机。游戏端口不进入网络消息。
        if (msg.realm || msg.environments.size()>255) { return {}; }
        data.push_back(static_cast<std::uint8_t>(msg.environments.size()));
        for (const auto& env:msg.environments)
        {
            if (!ValidEnvironmentKey(env.key) || !ValidNickname(env.name) ||
                env.status>EnvironmentStatus::Unavailable || (env.Enabled() && !ValidGameIp(env.ip))) { return {}; }
            putText(env.key);
            putText(env.name);
            // 原先用两个字节写入 env.port，现与名称一样按长度写入地址。
            // 关闭或不可用的环境可保留配置中的 IP，目录只公布可连接的地址。
            if (env.Enabled()) { putText(env.ip); }
            else { data.push_back(0); }
            data.push_back(static_cast<std::uint8_t>(env.status));
        }
        if (data.size()>16*1024) { return {}; }
        break;
    case Op::Realms:
        if (msg.realm || !ValidEnvironmentKey(msg.environment)) { return {}; }
        putText(msg.environment);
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
    case Op::Assist:
        data.push_back(msg.mountain);
        data.push_back(msg.room);
        data.push_back(static_cast<std::uint8_t>(msg.action));
        putId(msg.patient);
        break;
    case Op::Rescues:
        data.push_back(msg.mountain);
        data.push_back(msg.room);
        putRescues();
        break;
    case Op::Supply:
    case Op::Supplied:
        data.push_back(msg.mountain);
        data.push_back(msg.room);
        data.push_back(static_cast<std::uint8_t>(msg.supply.action));
        if (msg.op==Op::Supply && msg.supply.action==Supply::Site)
        {
            if (msg.sites.empty() || msg.sites.size()>maxSites) { return {}; }
            data.push_back(static_cast<std::uint8_t>(msg.sites.size()));
            for (const auto& site:msg.sites) { putPoint(site); data.push_back(site.low); }
            break;
        }
        putItem(msg.supply.point);
        if (msg.op==Op::Supply && msg.supply.action==Supply::Drop)
        {
            putId(std::bit_cast<std::uint32_t>(msg.supply.point.groundY));
        }
        if (msg.op==Op::Supplied)
        {
            putId(msg.self);
            data.push_back(static_cast<std::uint8_t>(msg.supply.error));
            putInventory();
            // 只有修理和添柴带建筑状态，丢物资不增加额外流量。
            if (msg.supply.action==Supply::Repair || msg.supply.action==Supply::Fuel) { putShelter(); }
            if (msg.supply.action==Supply::Drop && msg.supply.error==SupplyError::None)
            {
                const auto& p=msg.supply.point;
                for (float v:{p.fromX,p.fromY,p.fromZ}) { putId(std::bit_cast<std::uint32_t>(v)); }
            }
        }
        break;
    case Op::TendFire:
        data.push_back(msg.mountain);
        data.push_back(msg.room);
        putId(msg.target.id);
        if (!msg.target.id)
        {
            for (float v:{msg.target.x,msg.target.y,msg.target.z}) { putId(std::bit_cast<std::uint32_t>(v)); }
        }
        break;
    case Op::Fires:
        data.push_back(msg.mountain);
        data.push_back(msg.room);
        putId(msg.self);
        data.push_back(static_cast<std::uint8_t>(msg.fireError));
        putInventory();
        putFires();
        break;
    case Op::Summit:
        data.push_back(msg.mountain);
        data.push_back(msg.room);
        data.push_back(static_cast<std::uint8_t>(msg.peak.kind));
        putId(msg.peak.token);
        putId(msg.peak.actor);
        putId(msg.peak.ms);
        data.insert(data.end(),msg.chunk.begin(),msg.chunk.end());
        break;
    case Op::Gesture:
        data.push_back(msg.mountain);
        data.push_back(msg.room);
        data.push_back(static_cast<std::uint8_t>(msg.gesture.kind));
        putId(msg.gesture.id);
        putId(msg.gesture.ms);
        break;
    case Op::Whistle:
        data.push_back(msg.mountain);
        data.push_back(msg.room);
        putId(msg.whistle.id);
        putId(msg.whistle.ms);
        data.push_back(msg.whistle.distress);
        for (float v:{msg.whistle.x,msg.whistle.y,msg.whistle.z}) { putId(std::bit_cast<std::uint32_t>(v)); }
        break;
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
        putInventory();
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
        putFires();
        putRescues();
        putInventory();
        putShelter();
        data.push_back(static_cast<std::uint8_t>(msg.drops.size()));
        for (const auto& p:msg.drops) { putItem(p); }
        for (const auto& member:msg.members)
        {
            putId(member.id);
            putId(member.summitMs);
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

bool AppendPrint(Bytes& dst,const PeakEvent& event,const Bytes& chunk)
{
    if (event.kind!=Peak::Part || !event.actor || event.actor>printLimit || event.ms!=dst.size() ||
        dst.size()>=event.actor || chunk.size()!=std::min<std::size_t>(printChunk,event.actor-dst.size())) { return false; }
    dst.insert(dst.end(),chunk.begin(),chunk.end());
    return true;
}

bool Decode(const Bytes& data,Message& msg)
{
    if (data.size()<5 || data[0]!='S' || data[1]!='M' || data[2]!=version) { return false; }
    msg=Message{static_cast<Op>(data[3])};
    msg.realm=data[4];
    if ((msg.op==Op::Realms || msg.op==Op::Environments)!=(msg.realm==0)) { return false; }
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
    auto readText=[&](std::string& text)
    {
        if (pos>=data.size()) { return false; }
        auto length=data[pos++];
        if (length>data.size()-pos) { return false; }
        text.assign(data.begin()+pos,data.begin()+pos+length);
        pos+=length;
        return true;
    };
    auto readPosition=[&](auto& point)
    {
        for (float* v:{&point.x,&point.y,&point.z})
        {
            *v=std::bit_cast<float>(getId());
            if (!std::isfinite(*v) || std::abs(*v)>100000.f) { return false; }
        }
        return true;
    };
    auto readInventory=[&]()
    {
        if (pos+itemLimit.size()>data.size()) { return false; }
        for (unsigned i=0;i<itemLimit.size();++i)
        {
            msg.inventory[i]=data[pos++];
            if (msg.inventory[i]>itemLimit[i]) { return false; }
        }
        return true;
    };
    auto readShelter=[&]()
    {
        for (auto& h:msg.huts)
        {
            if (pos>=data.size() || data[pos]>1) { return false; }
            h.placed=data[pos++]!=0;
            if (!h.placed) { continue; }
            if (pos+17>data.size() || !readPosition(h)) { return false; }
            h.endMs=getId();
            h.repair=data[pos++];
            if (h.repair>100) { return false; }
        }
        return true;
    };
    auto readItem=[&](GroundItem& p)
    {
        if (pos+21>data.size() || !readPosition(p)) { return false; }
        p.id=getId();
        p.ms=getId();
        p.item=data[pos++];
        return p.item<itemLimit.size();
    };
    auto readRescues=[&]()
    {
        if (pos>=data.size()) { return false; }
        auto count=data[pos++];
        if (count>maxRoomPlayers || data.size()-pos<33u*count) { return false; }
        for (int i=0;i<count;i++)
        {
            Rescue r;
            r.state=static_cast<Condition>(data[pos++]);
            r.id=getId(); r.downAt=getId(); r.helper=getId(); r.helpAt=getId(); r.roseAt=getId();
            if (r.state<Condition::Down || r.state>Condition::Failed || !r.id || r.id==r.helper ||
                !readPosition(r)) { return false; }
            msg.rescues.push_back(r);
        }
        return true;
    };
    auto readFires=[&]()
    {
        if (data.size()-pos<5) { return false; }
        msg.fireUses=getId();
        auto count=data[pos++];
        if (count>maxRoomPlayers || data.size()-pos<28u*count) { return false; }
        for (int i=0;i<count;++i)
        {
            Campfire fire{getId(),getId(),getId(),getId()};
            if (!fire.id || fire.endMs<=fire.litMs || fire.fedMs<fire.litMs ||
                fire.fedMs>=fire.endMs || !readPosition(fire)) { return false; }
            msg.fires.push_back(fire);
        }
        return true;
    };
    switch (msg.op)
    {
    case Op::Environments:
    {
        if (data.size()<6) { return false; }
        pos=6;
        for (int i=0;i<data[5];++i)
        {
            EnvironmentInfo env;
            if (!readText(env.key) || !ValidEnvironmentKey(env.key) ||
                !readText(env.name) || !ValidNickname(env.name) || !readText(env.ip) ||
                pos>=data.size() || data[pos]>static_cast<std::uint8_t>(EnvironmentStatus::Unavailable)) { return false; }
            env.status=static_cast<EnvironmentStatus>(data[pos++]);
            if (env.Enabled() ? !ValidGameIp(env.ip) : !env.ip.empty()) { return false; }
            for (const auto& other:msg.environments)
            {
                if (env.key==other.key || env.name==other.name || (!env.ip.empty() && env.ip==other.ip)) { return false; }
            }
            msg.environments.push_back(env);
        }
        return pos==data.size();
    }
    case Op::Realms:
    {
        // 旧版 data[5] 直接记录游戏服数量。现在先校验服务端实际所属的环境。
        pos=5;
        if (!readText(msg.environment) || !ValidEnvironmentKey(msg.environment) || pos>=data.size()) { return false; }
        auto count=data[pos++];
        if (!count) { return false; }
        std::array<bool,256> seen{};
        for (int i=0;i<count;++i)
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
    case Op::Assist:
        if (data.size()!=12 || data[5]>=mountainCount || data[6]==lobby) { return false; }
        msg.mountain=data[5];
        msg.room=data[6];
        msg.action=static_cast<Assist>(data[pos++]);
        msg.patient=getId();
        return msg.patient && msg.action<=Assist::Restart;
    case Op::Rescues:
        if (data.size()<8 || data[5]>=mountainCount || data[6]==lobby) { return false; }
        msg.mountain=data[5];
        msg.room=data[6];
        return readRescues() && pos==data.size();
    case Op::Supply:
    case Op::Supplied:
        if (data.size()<8 || data[5]>=mountainCount || data[6]==lobby) { return false; }
        msg.mountain=data[5];
        msg.room=data[6];
        msg.supply.action=static_cast<Supply>(data[pos++]);
        if (msg.op==Op::Supply && msg.supply.action==Supply::Site)
        {
            if (pos>=data.size() || !data[pos] || data[pos]>maxSites) { return false; }
            msg.sites.resize(data[pos++]);
            for (auto& site:msg.sites)
            {
                if (pos+13>data.size() || !readPosition(site) || data[pos]>1) { return false; }
                site.low=data[pos++]!=0;
            }
            return pos==data.size();
        }
        if (msg.supply.action>Supply::Consume || !readItem(msg.supply.point)) { return false; }
        if (msg.op==Op::Supply && msg.supply.action==Supply::Drop)
        {
            if (pos+4>data.size()) { return false; }
            msg.supply.point.groundY=std::bit_cast<float>(getId());
            if (!std::isfinite(msg.supply.point.groundY)) { return false; }
        }
        if (msg.op==Op::Supply) { return pos==data.size(); }
        if (pos+5>data.size()) { return false; }
        msg.self=getId();
        msg.supply.error=static_cast<SupplyError>(data[pos++]);
        if (!msg.self || msg.supply.error>SupplyError::Finished || !readInventory()) { return false; }
        if ((msg.supply.action==Supply::Repair || msg.supply.action==Supply::Fuel) && !readShelter()) { return false; }
        if (msg.supply.action==Supply::Drop && msg.supply.error==SupplyError::None)
        {
            GroundItem from;
            if (pos+12>data.size() || !readPosition(from)) { return false; }
            auto& p=msg.supply.point;
            p.fromX=from.x; p.fromY=from.y; p.fromZ=from.z;
            p.airborne=true;
        }
        return pos==data.size();
    case Op::TendFire:
        if (data.size()<11 || data[5]>=mountainCount || data[6]==lobby) { return false; }
        msg.mountain=data[5];
        msg.room=data[6];
        msg.target.id=getId();
        return msg.target.id ? data.size()==11 : data.size()==23 && readPosition(msg.target);
    case Op::Fires:
        if (data.size()<12 || data[5]>=mountainCount || data[6]==lobby) { return false; }
        msg.mountain=data[5];
        msg.room=data[6];
        msg.self=getId();
        msg.fireError=static_cast<FireError>(data[pos++]);
        return msg.self && msg.fireError<=FireError::Range && readInventory() && readFires() && pos==data.size();
    case Op::Summit:
        if (data.size()<20 || data.size()>20+printChunk || data[5]>=mountainCount || data[6]==lobby) { return false; }
        msg.mountain=data[5];
        msg.room=data[6];
        msg.peak.kind=static_cast<Peak>(data[pos++]);
        msg.peak.token=getId();
        msg.peak.actor=getId();
        msg.peak.ms=getId();
        if (msg.peak.kind==Peak::Part)
        {
            msg.chunk.assign(data.begin()+pos,data.end());
            return !msg.chunk.empty() && msg.peak.actor<=printLimit;
        }
        return msg.peak.kind<Peak::Part && pos==data.size();
    case Op::Gesture:
        if (data.size()!=16 || data[5]>=mountainCount || data[6]==lobby) { return false; }
        msg.mountain=data[5];
        msg.room=data[6];
        msg.gesture.kind=static_cast<Gesture>(data[pos++]);
        msg.gesture.id=getId();
        msg.gesture.ms=getId();
        return msg.gesture.kind<Gesture::None;
    case Op::Whistle:
        // v14 的哨声共 27 字节，新增一字节区分普通和求救哨。
        if (data.size()!=28 || data[5]>=mountainCount || data[6]==lobby) { return false; }
        msg.mountain=data[5];
        msg.room=data[6];
        msg.whistle.id=getId();
        msg.whistle.ms=getId();
        msg.whistle.distress=data[pos++]!=0;
        for (float* v:{&msg.whistle.x,&msg.whistle.y,&msg.whistle.z})
        {
            *v=std::bit_cast<float>(getId());
            if (!std::isfinite(*v) || std::abs(*v)>100000.f) { return false; }
        }
        return true;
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
                if (!room.capacity || room.capacity>maxRoomPlayers || room.players+room.held>room.capacity) { return false; }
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
        if (data.size()<21 || data.size()>21+48 || !readLook(7,msg.look)) { return false; }
        msg.mountain=data[5];
        msg.room=data[6];
        // v5 在昵称前放款式和色号，v8 新增一个服号字节。
        // msg.name.assign(data.begin()+15,data.end()); // v18 在外观之后带上出发物资。
        pos=15;
        if (!readInventory()) { return false; }
        msg.name.assign(data.begin()+pos,data.end());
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
    if (!msg.self || msg.ticket==ResumeTicket{} || !readFires() || !readRescues()) { return false; }
    if (!readInventory() || !readShelter() || pos>=data.size() || data[pos]>maxDrops) { return false; }
    msg.drops.resize(data[pos++]);
    for (auto& p:msg.drops) { if (!readItem(p) || !p.id) { return false; } }
    bool foundSelf=false;
    while (pos<data.size())
    {
        // 单间容量通过大厅下发，解码时先守住协议上限，客户端再核对实际容量。
        if (data.size()-pos<18 || msg.members.size()>=maxRoomPlayers) { return false; }
        auto id=getId();
        auto summitMs=getId();
        auto slot=data[pos++];
        Appearance look;
        if (!readLook(pos,look)) { return false; }
        pos+=8;
        auto size=data[pos++];
        if (!id || size>data.size()-pos) { return false; }
        std::string name(data.begin()+pos,data.begin()+pos+size);
        if (!ValidNickname(name)) { return false; }
        for (const auto& member:msg.members) { if (member.id==id || member.slot==slot) { return false; } }
        msg.members.push_back({id,name,slot,look,summitMs});
        foundSelf|=id==msg.self;
        pos+=size;
    }
    return foundSelf;
}
}
