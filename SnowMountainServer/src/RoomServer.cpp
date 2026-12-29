#include "RoomServer.h"
#include <algorithm>
#include <cstdio>
#include <random>
#include <thread>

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
    Message list{Op::Realms};
    for (const auto& [id,realm]:realms)
    {
        list.realms.push_back({id,realm.name});
        std::printf("[%02d 服] %s\n",id,realm.name.c_str());
    }
    realmList=Encode(list);
    if (realmList.empty()) { return false; }
    // 房间规格共享同一份配置，启动时只打印一次。
    const auto& rooms=realms.begin()->second.rooms;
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
Bytes RoomServer::Occupancy(std::uint8_t id) const
{
    const auto& rooms=realms.at(id).rooms;
    Message msg{Op::Counts,id};
    auto& result=msg.rooms;
    for (int i=0;i<mountainCount;++i)
    {
        result[i].reserve(rooms[i].size());
        for (const auto& room:rooms[i])
        {
            // 给重连者留位，但不把他们计入在线人数。
            result[i].push_back({static_cast<std::uint8_t>(room.peers.size()),room.capacity,
                                 static_cast<std::uint8_t>(room.held.size())});
        }
    }
    return Encode(msg);
}

void RoomServer::Leave(Peer peer)
{
    auto& session=sessions[peer];
    if (session.room==lobby) { return; }
    std::printf("[-] %02d 服 %s %02d 号房   #%u %s\n",session.realm,mountains[session.mountain],session.room+1,session.player.id,session.player.name.c_str());
    // 原 changed[session.room]=true 会把不同山脉的同号房混在一起。
    auto& realm=realms.at(session.realm);
    auto& room=realm.rooms[session.mountain][session.room];
    std::erase(room.peers,peer);
    room.changed=true;
    session.mountain=lobby;
    session.room=lobby;
    // 原 session.player.name.clear() 只清昵称。退房后清掉旧服身份，掉线保留的信息已存入原房间。
    session.player={};
    session.ticket={};
    realm.refreshLobby=true;
}

void RoomServer::Remove(Peer peer,bool keepSeat)
{
    auto& session=sessions[peer];
    if (keepSeat && session.connected && session.room!=lobby)
    {
        auto& room=realms.at(session.realm).rooms[session.mountain][session.room];
        room.held.push_back({session.player,session.ticket,
            std::chrono::steady_clock::now()+std::chrono::seconds(reconnectSeconds)});
    }
    Leave(peer);
    sessions[peer]={};
    network.Drop(peer);
}

bool RoomServer::Resume(Peer peer,const Message& request)
{
    auto& realm=realms.at(request.realm);
    auto& rooms=realm.rooms;
    if (request.mountain>=mountainCount || request.room>=rooms[request.mountain].size()) { return false; }
    auto& room=rooms[request.mountain][request.room];
    auto& session=sessions[peer];
    const auto now=std::chrono::steady_clock::now();
    // 昵称可以重复，必须同时匹配原房间、玩家 ID 和仅发给本人的凭据。
    auto seat=std::find_if(room.held.begin(),room.held.end(),[&](const HeldSeat& s)
    {
        return s.player.id==request.self && s.ticket==request.ticket && now<s.expires;
    });
    if (seat!=room.held.end())
    {
        session.player=seat->player;
        room.held.erase(seat);
        room.peers.push_back(peer);
    }
    else
    {
        // 客户端可能先判定超时，原连接还在。直接替换原槽，不能重复占位或重置房间时间。
        auto old=std::find_if(room.peers.begin(),room.peers.end(),[&](Peer p)
        {
            return sessions[p].player.id==request.self && sessions[p].ticket==request.ticket;
        });
        if (old==room.peers.end()) { return false; }
        session.player=sessions[*old].player;
        sessions[*old]={};
        network.Drop(*old);
        *old=peer;
    }
    session.ticket=request.ticket;
    session.mountain=request.mountain;
    session.room=request.room;
    room.changed=realm.refreshLobby=true;
    std::printf("[~] %02d 服 %s %02d 号房   #%u 已重连\n",session.realm,mountains[session.mountain],session.room+1,session.player.id);
    return true;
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
        // 移动通道只由服务端绑定的游戏服和房间决定转发对象，不信任客户端传入的路由。
        auto& room=realms.at(session.realm).rooms[session.mountain][session.room];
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
        // 旧版逐个 network.Send(other,data,true)，每位接收者都要重新复制。
        network.RelayMotion(room.peers,peer,data);
        return;
    }
    Message request{};
    if (++session.requests>8 || !Decode(data,request))
    {
        Remove(peer);
        return;
    }
    if (request.op==Op::SelectRealm)
    {
        // 必须先退房才能换服；同一连接只订阅所选游戏服的目录。
        if (session.room!=lobby || !realms.contains(request.realm)) { Remove(peer); return; }
        session.realm=request.realm;
        if (!network.Send(peer,Occupancy(session.realm))) { Remove(peer); }
        return;
    }
    if (!session.realm || request.realm!=session.realm) { Remove(peer); return; }
    if (request.op==Op::Leave && session.room!=lobby)
    {
        Leave(peer);
        return;
    }
    if (request.op==Op::Resume && session.room==lobby)
    {
        if (!Resume(peer,request))
        {
            Message expired{Op::Rejected,session.realm};
            expired.reason=Rejection::Expired;
            if (!network.Send(peer,Encode(expired))) { Remove(peer); }
        }
        return;
    }
    if (request.op!=Op::Join || session.room!=lobby)
    {
        Remove(peer);
        return;
    }

    // 以服务端实际收到申请的顺序占位，不能依赖选山时看到的剩余人数。
    auto& realm=realms.at(session.realm);
    auto& rooms=realm.rooms;
    Message reject{Op::Rejected,session.realm};
    if (request.mountain>=mountainCount || request.room>=rooms[request.mountain].size()) { reject.reason=Rejection::BadRoom; }
    else if (!ValidNickname(request.name)) { reject.reason=Rejection::BadName; }
    // 旧版固定上限：else if (Occupancy()[request.room]>=roomCapacity) { reject.reason=Rejection::Full; }
    else
    {
        auto& room=rooms[request.mountain][request.room];
        if (room.peers.size()+room.held.size()<room.capacity)
        {
            session.mountain=request.mountain;
            session.room=request.room;
            // 同一条连接重新入房也分配新 ID，防止旧房间在途的位置包串入新房间。
            // 旧版 session.player.id=nextId++ 会让其他服的进房影响本服序号。
            // 低 8 位保留服号，让换服前滞留的位置包不会匹配到新服的玩家。
            session.player.id=(realm.nextId++ << 8) | session.realm;
            // 只分配站位号，具体落脚点由客户端在地形加载后计算。
            std::array<bool,255> used{};
            for (Peer occupant:room.peers) { used[sessions[occupant].player.slot]=true; }
            for (const auto& seat:room.held) { used[seat.player.slot]=true; }
            session.player.slot=static_cast<std::uint8_t>(std::find(used.begin(),used.end(),false)-used.begin());
            session.player.name=request.name;
            session.player.look=request.look;
            static std::random_device random;
            do { for (auto& part:session.ticket) { part=random(); } } while (session.ticket==ResumeTicket{});
            // 空房重新开局才重置时间。后来者、重试和更换首位玩家都不重置。
            if (room.peers.empty() && room.held.empty())
            {
                room.started=now;
                room.world={};
                room.nextHazard=13000;
                room.lastSync=0;
            }
            room.peers.push_back(peer);
            room.changed=true;
            realm.refreshLobby=true;
            std::printf("[+] %02d 服 %s %02d 号房   #%u %s\n",session.realm,mountains[session.mountain],session.room+1,session.player.id,session.player.name.c_str());
            return;
        }
        reject.reason=Rejection::Full;
    }
    if (!network.Send(peer,Encode(reject))) { Remove(peer); }
}

void RoomServer::Publish(std::uint8_t id,Realm& realm)
{
    if (!realm.refreshLobby) { return; }
    // 原先 Occupancy() 广播全局房间，现在只更新发生变化的游戏服。
    realm.refreshLobby=false;
    auto& rooms=realm.rooms;
    auto lobbyData=Occupancy(id);
    for (Peer peer=0;peer<sessions.size();++peer)
    {
        auto& session=sessions[peer];
        if (!session.connected || session.realm!=id) { continue; }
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
            Message roster{Op::Roster,id};
            roster.mountain=static_cast<std::uint8_t>(i);
            roster.room=static_cast<std::uint8_t>(index);
            room.world.ms=room.ElapsedMs();
            roster.world=room.world;
            for (Peer peer:recipients) { roster.members.push_back(sessions[peer].player); }
            for (Peer peer:recipients)
            {
                roster.self=sessions[peer].player.id;
                roster.ticket=sessions[peer].ticket; // 不放进公共成员列表。
                // 已经收到过名单的玩家仍有原凭据，发包失败时走与意外掉线相同的处理。
                if (!network.Send(peer,Encode(roster))) { Remove(peer,true); }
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
    for (auto& [id,realm]:realms)
    {
        auto& rooms=realm.rooms;
        for (int i=0;i<mountainCount;++i)
        {
            for (std::size_t j=0;j<rooms[i].size();++j)
            {
                auto& room=rooms[i][j];
                if (!room.held.empty() && std::erase_if(room.held,[&](const HeldSeat& s){ return now>=s.expires; }))
                {
                    realm.refreshLobby=true;
                }
                if (room.peers.empty()) { continue; }
                auto ms=room.ElapsedMs();
                if (ms-room.lastSync<1000) { continue; }
                room.lastSync=ms;
                auto& world=room.world;
                if (world.site && ms-world.hazardMs>=warningMs+hazardDurationMs[i]) { world={}; }
                world.ms=ms;
                Message msg{Op::World,id};
                msg.mountain=static_cast<std::uint8_t>(i);
                msg.room=static_cast<std::uint8_t>(j);
                msg.world=world;
                auto data=Encode(msg);
                for (Peer peer:room.peers) { network.Send(peer,data); }
            }
        }
    }
}

bool RoomServer::Update()
{
    // 空闲时阻塞等待，活动时按批次处理，避免一直轮询占满 CPU。
    for (int i=0;i<128;++i)
    {
        auto event=network.Poll(i==0?20:0);
        if (event.type==Event::None) { consecutiveErrors=0; break; }
        // 旧版单次收包错误就 return false，短时网卡异常不应让所有房间退出。
        if (event.type==Event::Error)
        {
            if (++consecutiveErrors==1) { std::fprintf(stderr,"收包异常，正在恢复网络服务。\n"); }
            if (consecutiveErrors>reconnectSeconds*10) { return false; }
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            break;
        }
        consecutiveErrors=0;
        auto peer=event.peer;
        if (event.type==Event::Connected)
        {
            sessions[peer]={};
            // 旧版连接时分配 ID，现改为成功入房时分配。
            // sessions[peer].player.id=nextId++;
            sessions[peer].connected=true;
            // 原 network.Send(peer,Encode(counts)) 会直接发全局房间，选服前只发公开编号和名字。
            if (!network.Send(peer,realmList)) { Remove(peer); }
        }
        else if (event.type==Event::Disconnected) { Remove(peer,!event.intentional); }
        else if (event.type==Event::Received) { Handle(peer,event.bytes,event.realtime); }
    }
    for (auto& [id,realm]:realms) { Publish(id,realm); }
    PublishWorlds();
    // 没有进退房时 Publish 会直接返回，移动包也应在本轮发出。
    network.Flush();
    return true;
}
}
