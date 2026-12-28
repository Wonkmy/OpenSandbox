#include "RoomServer.h"
#include <cstdio>

namespace snow::net
{
bool RoomServer::Start(std::uint16_t port)
{
    return network.Listen(port,sessions.size());
}

Counts RoomServer::Occupancy() const
{
    Counts counts{};
    for (const auto& session:sessions)
    {
        if (session.room<roomCount) { ++counts[session.room]; }
    }
    return counts;
}

void RoomServer::Leave(Peer peer)
{
    auto& session=sessions[peer];
    if (session.room==lobby) { return; }
    std::printf("[-] %s   #%u %s\n",mountains[session.room],session.player.id,session.player.name.c_str());
    changed[session.room]=true;
    session.room=lobby;
    session.player.name.clear();
    refreshLobby=true;
}

void RoomServer::Remove(Peer peer)
{
    // 正常退出、网络超时和无效消息都走这里，名额只释放一次。
    Leave(peer);
    sessions[peer]={};
    network.Drop(peer);
}

void RoomServer::Handle(Peer peer,const Bytes& data)
{
    auto& session=sessions[peer];
    auto now=std::chrono::steady_clock::now();
    if (now-session.window>=std::chrono::seconds(1))
    {
        session.window=now;
        session.requests=0;
    }
    Message request{};
    if (!session.player.id || ++session.requests>8 || !Decode(data,request))
    {
        Remove(peer);
        return;
    }
    if (request.op==Op::Leave && session.room!=lobby)
    {
        Leave(peer);
        return;
    }
    if (request.op!=Op::Join || session.room!=lobby)
    {
        Remove(peer);
        return;
    }

    // 以服务端实际收到申请的顺序占位，不能依赖选山时看到的剩余人数。
    Message reject{Op::Rejected};
    if (request.room>=roomCount) { reject.reason=Rejection::BadRoom; }
    else if (!ValidNickname(request.name)) { reject.reason=Rejection::BadName; }
    else if (Occupancy()[request.room]>=roomCapacity) { reject.reason=Rejection::Full; }
    else
    {
        session.room=request.room;
        session.player.name=request.name;
        changed[session.room]=true;
        refreshLobby=true;
        std::printf("[+] %s   #%u %s\n",mountains[session.room],session.player.id,session.player.name.c_str());
        return;
    }
    if (!network.Send(peer,Encode(reject))) { Remove(peer); }
}

void RoomServer::Publish()
{
    if (!refreshLobby) { return; }
    // 同一轮内多次进出只广播一次。发送失败引起的退出留到下一轮处理。
    const auto dirty=changed;
    changed.fill(false);
    refreshLobby=false;
    Message counts{Op::Counts};
    counts.counts=Occupancy();
    auto lobbyData=Encode(counts);
    for (Peer peer=0;peer<sessions.size();++peer)
    {
        auto& session=sessions[peer];
        if (!session.player.id) { continue; }
        if (session.room==lobby)
        {
            if (!network.Send(peer,lobbyData)) { Remove(peer); }
        }
        else if (dirty[session.room])
        {
            // 名单只发给同一座山的玩家。新加入者和已有玩家收到同一份完整名单。
            Message roster{Op::Roster};
            roster.room=session.room;
            roster.self=session.player.id;
            for (const auto& other:sessions)
            {
                if (other.room==session.room) { roster.members.push_back(other.player); }
            }
            if (!network.Send(peer,Encode(roster))) { Remove(peer); }
        }
    }
    network.Flush();
}

bool RoomServer::Update()
{
    // 空闲时阻塞等待，活动时按批次处理，避免一直轮询占满 CPU。
    for (int i=0;i<128;++i)
    {
        auto event=network.Poll(i==0?20:0);
        if (event.type==Event::None) { break; }
        if (event.type==Event::Error) { return false; }
        auto peer=event.peer;
        if (event.type==Event::Connected)
        {
            sessions[peer]={};
            // ENet 会复用连接槽。昵称也可能相同，客户端以服务器分配的 ID 区分玩家。
            sessions[peer].player.id=nextId++;
            if (!nextId) { ++nextId; }
            refreshLobby=true;
        }
        else if (event.type==Event::Disconnected) { Remove(peer); }
        else if (event.type==Event::Received) { Handle(peer,event.bytes); }
    }
    Publish();
    return true;
}
}
