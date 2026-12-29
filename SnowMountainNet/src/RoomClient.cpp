#include "SnowNet/RoomClient.h"
#include <utility>
#include <algorithm>

namespace snow::net
{
void RoomClient::Disconnect()
{
    network.Close();
    state=State::Offline;
    rooms={};
    mountain=lobby;
    room=lobby;
    self=0;
    members.clear();
    movements.clear();
    world={};
    error.clear();
}

bool RoomClient::Fail(const char* reason)
{
    Disconnect();
    error=reason;
    return false;
}

void RoomClient::WaitForReply(State pending)
{
    state=pending;
    error.clear();
    deadline=std::chrono::steady_clock::now()+std::chrono::seconds(10);
    network.Flush();
}

bool RoomClient::Connect(const char* ip,std::uint16_t port)
{
    Disconnect();
    if (!network.Connect(ip,port)) { return Fail("无法建立连接，请检查服务器 IPv4 地址和端口"); }
    WaitForReply(State::Connecting);
    return true;
}

Counts RoomClient::Population() const
{
    Counts counts{};
    for (int i=0;i<mountainCount;++i)
    {
        for (const auto& info:rooms[i]) { counts[i]+=info.players; }
    }
    return counts;
}

bool RoomClient::Join(int targetMountain,int targetRoom,std::string_view nickname,const Appearance& look)
{
    if (state!=State::Lobby) { return false; }
    // 旧版仅检查 target<roomCount。现在按所选山脉实际下发的数量检查房号。
    if (targetMountain<0 || targetMountain>=mountainCount) { error="山脉不存在"; return false; }
    if (targetRoom<0 || targetRoom>=static_cast<int>(rooms[targetMountain].size()))
    {
        error="该山脉没有此房间";
        return false;
    }
    if (!ValidNickname(nickname)) { error="请输入 1 到 12 个有效字符作为昵称"; return false; }
    Message msg{Op::Join};
    msg.mountain=static_cast<std::uint8_t>(targetMountain);
    msg.room=static_cast<std::uint8_t>(targetRoom);
    msg.name=nickname;
    msg.look=look;
    if (!network.Send(0,Encode(msg))) { return Fail("进房申请发送失败"); }
    mountain=msg.mountain;
    room=msg.room;
    WaitForReply(State::Joining);
    return true;
}

void RoomClient::SendMotion(Motion pose)
{
    if (state!=State::InRoom) { return; }
    pose.id=self;
    if (network.Send(0,EncodeMotion(pose),true)) { network.Flush(); }
}

bool RoomClient::Leave()
{
    if (state!=State::InRoom) { return false; }
    if (!network.Send(0,Encode(Message{Op::Leave}))) { return Fail("离开房间失败"); }
    WaitForReply(State::Leaving);
    return true;
}

double RoomClient::WorldSeconds() const
{
    if (state!=State::InRoom) { return 0; }
    double elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-clockAnchor).count();
    return anchorSeconds+elapsed+correction*std::min(1.,elapsed);
}

void RoomClient::SyncWorld(const RoomWorld& sample)
{
    // 收到首帧直接对齐。之后用一秒逐渐吸收时差，不让网络抖动造成太阳和云层倒退。
    double estimate=sample.ms*.001+std::min(network.RoundTripMs(),500u)*.0005;
    double current=WorldSeconds();
    clockAnchor=std::chrono::steady_clock::now();
    world=sample;
    if (state==State::Joining || estimate>current+.75)
    {
        anchorSeconds=estimate;
        correction=0;
        return;
    }
    anchorSeconds=current;
    correction=std::clamp((estimate-current)*.3,-.04,.04);
}

bool RoomClient::Receive(const Bytes& bytes)
{
    Message msg{};
    if (!Decode(bytes,msg)) { return false; }
    if (msg.op==Op::Counts)
    {
        // 申请尚未确认时可能先收到旧的大厅人数，不能把它误认为进房成功。
        if (state==State::InRoom) { return false; }
        if (state==State::Joining && room>=msg.rooms[mountain].size()) { return false; }
        rooms=std::move(msg.rooms);
        if (state!=State::Joining)
        {
            state=State::Lobby;
            mountain=lobby;
            room=lobby;
            members.clear();
            self=0;
        }
        return true;
    }
    if (msg.op==Op::Rejected && state==State::Joining)
    {
        state=State::Lobby;
        mountain=lobby;
        room=lobby;
        error=msg.reason==Rejection::Full?"房间已满，请选择其他房间":
              msg.reason==Rejection::BadName?"昵称无效":"山脉或房间不存在";
        return true;
    }
    if (msg.op==Op::World)
    {
        // 退房确认前可能还有同一可靠通道中已排队的校时包。
        if (state==State::Leaving) { return true; }
        if (state!=State::InRoom || msg.mountain!=mountain || msg.room!=room) { return false; }
        SyncWorld(msg.world);
        return true;
    }
    if (msg.op!=Op::Roster || msg.mountain!=mountain || msg.room!=room || (self && self!=msg.self)) { return false; }
    if (room>=rooms[mountain].size() || msg.members.size()>rooms[mountain][room].capacity) { return false; }
    for (const auto& member:msg.members)
    {
        if (member.slot>=rooms[mountain][room].capacity) { return false; }
    }
    if (state==State::Leaving) { return true; }
    if (state!=State::Joining && state!=State::InRoom) { return false; }
    SyncWorld(msg.world);
    self=msg.self;
    members=std::move(msg.members);
    rooms[mountain][room].players=static_cast<std::uint8_t>(members.size());
    state=State::InRoom;
    return true;
}

void RoomClient::Update()
{
    // 只保留这一轮的样本，加载画面期间也不会积压几秒钟的旧位置。
    movements.clear();
    if (state==State::Offline) { return; }
    for (int i=0;i<512;++i)
    {
        auto event=network.Poll();
        if (event.type==Event::None) { break; }
        if (event.type==Event::Connected) { continue; }
        if (event.type==Event::Disconnected || event.type==Event::Error)
        {
            Fail("与服务器的连接已断开");
            return;
        }
        if (event.realtime)
        {
            // 名单与移动跨通道，迟到的上一房间消息和早于名单的消息均直接忽略。
            Motion pose;
            if (state==State::InRoom && DecodeMotion(event.bytes,pose) && pose.id!=self &&
                std::any_of(members.begin(),members.end(),[&](const Member& m){ return m.id==pose.id; }))
            {
                movements.push_back(pose);
            }
            continue;
        }
        if (!Receive(event.bytes))
        {
            Fail("服务器数据无效或联机版本不一致");
            return;
        }
    }
    if ((state==State::Connecting || state==State::Joining || state==State::Leaving) &&
        std::chrono::steady_clock::now()>=deadline)
    {
        Fail("服务器响应超时");
    }
}
}
