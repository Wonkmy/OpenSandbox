#include "SnowNet/RoomClient.h"
#include <utility>

namespace snow::net
{
void RoomClient::Disconnect()
{
    network.Close();
    state=State::Offline;
    counts={};
    room=lobby;
    self=0;
    members.clear();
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

bool RoomClient::Join(int target,std::string_view nickname)
{
    if (state!=State::Lobby) { return false; }
    if (target<0 || target>=roomCount) { error="山脉不存在"; return false; }
    if (!ValidNickname(nickname)) { error="请输入 1 到 12 个有效字符作为昵称"; return false; }
    Message msg{Op::Join};
    msg.room=static_cast<std::uint8_t>(target);
    msg.name=nickname;
    if (!network.Send(0,Encode(msg))) { return Fail("进房申请发送失败"); }
    room=msg.room;
    WaitForReply(State::Joining);
    return true;
}

bool RoomClient::Leave()
{
    if (state!=State::InRoom) { return false; }
    if (!network.Send(0,Encode(Message{Op::Leave}))) { return Fail("离开房间失败"); }
    WaitForReply(State::Leaving);
    return true;
}

bool RoomClient::Receive(const Bytes& bytes)
{
    Message msg{};
    if (!Decode(bytes,msg)) { return false; }
    if (msg.op==Op::Counts)
    {
        // 申请尚未确认时可能先收到旧的大厅人数，不能把它误认为进房成功。
        if (state==State::InRoom) { return false; }
        counts=msg.counts;
        if (state!=State::Joining)
        {
            state=State::Lobby;
            room=lobby;
            members.clear();
            self=0;
        }
        return true;
    }
    if (msg.op==Op::Rejected && state==State::Joining)
    {
        state=State::Lobby;
        room=lobby;
        error=msg.reason==Rejection::Full?"房间已满，请选择其他山脉":
              msg.reason==Rejection::BadName?"昵称无效":"山脉不存在";
        return true;
    }
    if (msg.op!=Op::Roster || msg.room!=room || (self && self!=msg.self)) { return false; }
    if (state==State::Leaving) { return true; }
    if (state!=State::Joining && state!=State::InRoom) { return false; }
    self=msg.self;
    members=std::move(msg.members);
    counts[room]=static_cast<std::uint8_t>(members.size());
    state=State::InRoom;
    return true;
}

void RoomClient::Update()
{
    if (state==State::Offline) { return; }
    for (int i=0;i<64;++i)
    {
        auto event=network.Poll();
        if (event.type==Event::None) { break; }
        if (event.type==Event::Connected) { continue; }
        if (event.type==Event::Disconnected || event.type==Event::Error)
        {
            Fail("与服务器的连接已断开");
            return;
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
