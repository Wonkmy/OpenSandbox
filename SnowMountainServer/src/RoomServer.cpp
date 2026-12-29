#include "RoomServer.h"
#include <algorithm>
#include <cstdio>

namespace snow::net
{
bool RoomServer::Start(std::uint16_t port,const std::filesystem::path& config)
{
    if (!LoadRooms(config)) { return false; }
    if (!network.Listen(port,sessions.size()))
    {
        std::fprintf(stderr,"无法监听 UDP %d，请检查端口是否被占用。\n",port);
        return false;
    }
    for (int i=0;i<mountainCount;++i)
    {
        unsigned seats=0;
        for (const auto& room:rooms[i]) { seats+=room.capacity; }
        std::printf("%d  %s  %zu 间房，共 %u 人\n",i+1,mountains[i],rooms[i].size(),seats);
    }
    return true;
}

/* 旧版一座山一间房，只需要按连接统计五个总数。
Counts RoomServer::Occupancy() const
{
    Counts counts{};
    for (const auto& session:sessions)
    {
        if (session.room<roomCount) { ++counts[session.room]; }
    }
    return counts;
}
*/
RoomDirectory RoomServer::Occupancy() const
{
    RoomDirectory result;
    for (int i=0;i<mountainCount;++i)
    {
        result[i].reserve(rooms[i].size());
        for (const auto& room:rooms[i])
        {
            result[i].push_back({static_cast<std::uint8_t>(room.peers.size()),room.capacity});
        }
    }
    return result;
}

void RoomServer::Leave(Peer peer)
{
    auto& session=sessions[peer];
    if (session.room==lobby) { return; }
    std::printf("[-] %s %02d 号房   #%u %s\n",mountains[session.mountain],session.room+1,session.player.id,session.player.name.c_str());
    // 原 changed[session.room]=true 会把不同山脉的同号房混在一起。
    auto& room=rooms[session.mountain][session.room];
    std::erase(room.peers,peer);
    room.changed=true;
    session.mountain=lobby;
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

std::uint32_t RoomServer::Room::ElapsedMs() const
{
    auto age=std::chrono::steady_clock::now()-started;
    return static_cast<std::uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(age).count());
}

void RoomServer::Handle(Peer peer,const Bytes& data,bool realtime)
{
    auto& session=sessions[peer];
    auto now=std::chrono::steady_clock::now();
    if (now-session.window>=std::chrono::seconds(1))
    {
        session.window=now;
        session.requests=session.updates=0;
    }
    if (!session.connected) { return; }
    if (realtime)
    {
        // 和每秒 8 次的进退房请求分开限流。服务器只认当前连接占用的房间及 ID。
        Motion pose;
        if (session.room==lobby || ++session.updates>40 || !DecodeMotion(data,pose) || pose.id!=session.player.id) { return; }
        auto& room=rooms[session.mountain][session.room];
        // 手动快门没有时间限制。机位和快门序号随该玩家的动作转发。
        // if (pose.stand.untilMs && pose.stand.untilMs>room.ElapsedMs()+12000) { return; }
        // 服务器不读取地形。只从符合条件的玩家脚下选一个事件，落点取本次同步的位置。
        auto duration=hazardDurationMs[session.mountain];
        if (duration && pose.site && (session.mountain==2 || pose.site==1))
        {
            auto ms=room.ElapsedMs();
            if (ms>=room.nextHazard)
            {
                room.world={ms,ms,pose.x,pose.z,pose.site};
                // 同房只保留一场灾害，结束后间隔 55～92 秒，发起者离房不取消。
                room.nextHazard=ms+warningMs+duration+(55+(ms/100+pose.id)%38)*1000;
                room.lastSync=0;
            }
        }
        for (Peer other:room.peers)
        {
            if (other!=peer) { network.Send(other,data,true); }
        }
        return;
    }
    Message request{};
    if (++session.requests>8 || !Decode(data,request))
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
    if (request.mountain>=mountainCount || request.room>=rooms[request.mountain].size()) { reject.reason=Rejection::BadRoom; }
    else if (!ValidNickname(request.name)) { reject.reason=Rejection::BadName; }
    // 旧版固定上限：else if (Occupancy()[request.room]>=roomCapacity) { reject.reason=Rejection::Full; }
    else
    {
        auto& room=rooms[request.mountain][request.room];
        if (room.peers.size()<room.capacity)
        {
            session.mountain=request.mountain;
            session.room=request.room;
            // 同一条连接重新入房也分配新 ID，防止旧房间在途的位置包串入新房间。
            session.player.id=nextId++;
            if (!nextId) { ++nextId; }
            // 只分配站位号，具体落脚点由客户端在地形加载后计算。
            std::array<bool,255> used{};
            for (Peer occupant:room.peers) { used[sessions[occupant].player.slot]=true; }
            session.player.slot=static_cast<std::uint8_t>(std::find(used.begin(),used.end(),false)-used.begin());
            session.player.name=request.name;
            session.player.look=request.look;
            // 空房重新开局才重置时间。后来者、重试和更换首位玩家都不重置。
            if (room.peers.empty())
            {
                room.started=now;
                room.world={};
                room.nextHazard=13000;
                room.lastSync=0;
            }
            room.peers.push_back(peer);
            room.changed=true;
            refreshLobby=true;
            std::printf("[+] %s %02d 号房   #%u %s\n",mountains[session.mountain],session.room+1,session.player.id,session.player.name.c_str());
            return;
        }
        reject.reason=Rejection::Full;
    }
    if (!network.Send(peer,Encode(reject))) { Remove(peer); }
}

void RoomServer::Publish()
{
    if (!refreshLobby) { return; }
    // 同一轮内多次进出只广播一次。发送失败引起的退出留到下一轮处理。
    // 旧版 const auto dirty=changed; changed.fill(false); 现在由各房间单独标记。
    refreshLobby=false;
    Message counts{Op::Counts};
    counts.rooms=Occupancy();
    auto lobbyData=Encode(counts);
    for (Peer peer=0;peer<sessions.size();++peer)
    {
        auto& session=sessions[peer];
        if (!session.connected) { continue; }
        if (session.room==lobby)
        {
            if (!network.Send(peer,lobbyData)) { Remove(peer); }
        }
        /* 旧版按山遍历所有连接生成名单。现在只需遍历发生变化的房间成员。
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
        */
    }

    for (int i=0;i<mountainCount;++i)
    {
        for (std::size_t index=0;index<rooms[i].size();++index)
        {
            auto& room=rooms[i][index];
            if (!room.changed) { continue; }
            room.changed=false;
            if (room.peers.empty()) { continue; }
            // Remove 会改动房间成员，使用快照保证遍历安全。
            const auto recipients=room.peers;
            Message roster{Op::Roster};
            roster.mountain=static_cast<std::uint8_t>(i);
            roster.room=static_cast<std::uint8_t>(index);
            room.world.ms=room.ElapsedMs();
            roster.world=room.world;
            for (Peer peer:recipients) { roster.members.push_back(sessions[peer].player); }
            for (Peer peer:recipients)
            {
                roster.self=sessions[peer].player.id;
                if (!network.Send(peer,Encode(roster))) { Remove(peer); }
            }
        }
    }
    // 刷新移至 Update 末尾，和本轮的移动包一起提交。
    // network.Flush();
}

// 每秒校时一次，灾害预警在下一次巡检立即广播。普通移动包不触发全服遍历。
void RoomServer::PublishWorlds()
{
    auto now=std::chrono::steady_clock::now();
    if (now<nextWorldCheck) { return; }
    nextWorldCheck=now+std::chrono::milliseconds(100);
    for (int i=0;i<mountainCount;++i)
    {
        for (std::size_t j=0;j<rooms[i].size();++j)
        {
            auto& room=rooms[i][j];
            if (room.peers.empty()) { continue; }
            auto ms=room.ElapsedMs();
            if (ms-room.lastSync<1000) { continue; }
            room.lastSync=ms;
            auto& world=room.world;
            if (world.site && ms-world.hazardMs>=warningMs+hazardDurationMs[i]) { world={}; }
            world.ms=ms;
            Message msg{Op::World};
            msg.mountain=static_cast<std::uint8_t>(i);
            msg.room=static_cast<std::uint8_t>(j);
            msg.world=world;
            auto data=Encode(msg);
            for (Peer peer:room.peers) { network.Send(peer,data); }
        }
    }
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
            // 旧版连接时分配 ID，现改为成功入房时分配。
            // sessions[peer].player.id=nextId++;
            sessions[peer].connected=true;
            // 新连接只向本人发送目录，避免每次有人打开大厅都广播给所有玩家。
            Message counts{Op::Counts};
            counts.rooms=Occupancy();
            if (!network.Send(peer,Encode(counts))) { Remove(peer); }
        }
        else if (event.type==Event::Disconnected) { Remove(peer); }
        else if (event.type==Event::Received) { Handle(peer,event.bytes,event.realtime); }
    }
    Publish();
    PublishWorlds();
    // 没有进退房时 Publish 会直接返回，移动包也应在本轮发出。
    network.Flush();
    return true;
}
}
