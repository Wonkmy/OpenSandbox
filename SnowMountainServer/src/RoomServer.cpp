#include "RoomServer.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <thread>

namespace snow::net
{
std::uint64_t RoomServer::CollectTraffic(unsigned& connections,unsigned& playing)
{
    for (const auto& session:sessions)
    {
        if (!session.connected) { continue; }
        ++connections;
        if (session.room!=lobby) { ++playing; }
    }
    return network.TakeOutboundBytes();
}

bool RoomServer::Start(const EnvironmentConfig& config,const char* bindIp)
{
    // if (!LoadRooms(config)) { return false; } // 各环境只创建自身配置中的游戏服和房间。
    std::size_t total=0;
    for (const auto& spec:config.realms)
    {
        auto& realm=realms[spec.id];
        realm.name=spec.name;
        std::printf("[%02u 服] %s\n",unsigned(spec.id),spec.name.c_str());
        for (int i=0;i<mountainCount;++i)
        {
            auto& rooms=realm.rooms[i];
            rooms.resize(spec.capacities[i].size());
            unsigned seats=0;
            for (std::size_t r=0;r<rooms.size();++r)
            {
                rooms[r].capacity=spec.capacities[i][r];
                seats+=rooms[r].capacity;
            }
            total+=seats;
            std::printf("  %s  %zu 间房，共 %u 人\n",mountains[i],rooms.size(),seats);
        }
    }
    // 各服可使用不同人数配置，按真实名额求和后再为大厅预留连接。
    sessions.resize(std::min(total+64,maxConnections));
    std::printf("游戏服 %zu 个，共 %zu 个登山名额，含大厅的连接上限 %zu\n",realms.size(),total,sessions.size());
    if (total>=maxConnections) { std::printf("注意：名额总和超过本环境可同时连接的人数。\n"); }
    // if (!network.Listen(port,sessions.size())) // 同机多 IP 时按地址绑定，不能让第一个环境占用所有网卡。
    if (!network.Listen(gamePort,sessions.size(),bindIp))
    {
        std::fprintf(stderr,"无法监听 UDP %s:%u，请检查 IP 和端口。\n",bindIp?bindIp:"0.0.0.0",unsigned(gamePort));
        return false;
    }
    Message list{Op::Realms};
    list.environment=config.info.key;
    for (const auto& [id,realm]:realms)
    {
        list.realms.push_back({id,realm.name});
    }
    realmList=Encode(list);
    if (realmList.empty()) { return false; }
#if 0 // 原来所有游戏服共用房间规格。现在逐服打印各山的实际房间数。
    const auto& rooms=realms.begin()->second.rooms;
    for (int i=0;i<mountainCount;++i)
    {
        unsigned seats=0;
        for (const auto& room:rooms[i]) { seats+=room.capacity; }
        std::printf("%d  %s  %zu 间房，共 %u 人\n",i+1,mountains[i],rooms[i].size(),seats);
    }
#endif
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

void RoomServer::Leave(Peer peer,bool temporary)
{
    auto& session=sessions[peer];
    if (session.room==lobby) { return; }
    std::printf("[-] %02d 服 %s %02d 号房   #%u %s\n",session.realm,mountains[session.mountain],session.room+1,session.player.id,session.player.name.c_str());
    // 原 changed[session.room]=true 会把不同山脉的同号房混在一起。
    auto& realm=realms.at(session.realm);
    auto& room=realm.rooms[session.mountain][session.room];
    std::erase(room.peers,peer);
    PeakLeave(room,session.player,temporary);
    if (room.peers.empty() && room.held.empty()) { room.photo={}; }
    CancelHelp(room,session.player.id);
    session.rescue={};
    room.pendingActions&=~(1u<<session.player.slot);
    room.changed=true;
    session.mountain=lobby;
    session.room=lobby;
    // 原 session.player.name.clear() 只清昵称。退房后清掉旧服身份，掉线保留的信息已存入原房间。
    session.player={};
    session.motion={};
    session.ticket={};
    session.nextWhistle={};
    session.nextGesture={};
    session.fireUses=0;
    session.nextFire={};
    session.inventory={};
    session.retryKit={};
    session.nextSupply={};
    realm.refreshLobby=true;
}

void RoomServer::Remove(Peer peer,bool keepSeat)
{
    auto& session=sessions[peer];
    if (keepSeat && session.connected && session.room!=lobby)
    {
        auto& room=realms.at(session.realm).rooms[session.mountain][session.room];
        room.held.push_back({session.player,session.ticket,
            std::chrono::steady_clock::now()+std::chrono::seconds(reconnectSeconds),session.rescue,
            session.nextWhistle,session.fireUses,session.nextGesture,session.inventory,session.retryKit});
    }
    Leave(peer,keepSeat);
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
        session.rescue=seat->rescue;
        session.nextWhistle=seat->nextWhistle;
        session.nextGesture=seat->nextGesture;
        session.fireUses=seat->fireUses;
        session.inventory=seat->inventory;
        session.retryKit=seat->retryKit;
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
        session.rescue=sessions[*old].rescue;
        session.nextWhistle=sessions[*old].nextWhistle;
        session.nextGesture=sessions[*old].nextGesture;
        session.fireUses=sessions[*old].fireUses;
        session.inventory=sessions[*old].inventory;
        session.retryKit=sessions[*old].retryKit;
        PeakLeave(room,session.player,true);
        sessions[*old]={};
        network.Drop(*old);
        *old=peer;
    }
    session.ticket=request.ticket;
    session.resumed=true;
    // 断线只保留倒地倒计时，双方都要重新按住才能继续施救。
    CancelHelp(room,session.player.id);
    if (session.rescue.state==Condition::Down) { session.rescue.helper=session.rescue.helpAt=0; }
    room.pendingActions&=~(1u<<session.player.slot);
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

// 房间只存可用地基。每次抽签排除旧址、同伴和正在使用的篝火。
void RoomServer::PlaceShelters(Realm& realm,Room& room)
{
    static std::mt19937 rng(std::random_device{}());
    const auto ms=room.ElapsedMs();
    std::vector<ShelterSite> available;
    for (const auto& site:room.sites)
    {
        auto near=[&](const auto& p,float radius) { return std::hypot(site.x-p.x,site.z-p.z)<radius; };
        bool blocked=false;
        for (const auto& h:room.huts) { blocked|=h.placed && near(h,22); }
        for (Peer peer:room.peers)
        {
            const auto& foot=sessions[peer].motion.latest;
            blocked|=foot.id && near(foot,13);
        }
        for (const auto& fire:room.fires) { blocked|=fire.endMs>ms && near(fire,12); }
        for (const auto& drop:room.drops) { blocked|=ms-drop.ms<dropLifeMs && near(drop,11); }
        if (!blocked) { available.push_back(site); }
    }
    if (available.empty()) { return; }
    std::shuffle(available.begin(),available.end(),rng);
    auto make=[](const ShelterSite& s){ return Shelter{s.x,s.y,s.z,0,0,true}; };
    const auto& first=available.front();
    Shelters next{};
    next[0]=make(first);
    // 至少留一个后备位置。能分区时一座在山脚、一座在半山腰。
    if (room.sites.size()>=3 && (rng()&1u))
    {
        for (const auto& site:available)
        {
            if (std::hypot(site.x-first.x,site.z-first.z)<45) { continue; }
            if (!next[1].placed || site.low!=first.low) { next[1]=make(site); }
            if (site.low!=first.low) { break; }
        }
    }
    // 原地板或坡道上留下的物资落回地表，拾取坐标与客户端一致。
    for (auto& drop:room.drops) { drop.y=drop.groundY; }
    room.huts=next; // 新址的修理度和炉火清零，随下一份可靠名单发给全房。
    room.changed=realm.refreshLobby=true;
    room.moveHuts=false;
}

void RoomServer::UpdateShelters(Realm& realm,Room& room,std::uint32_t ms)
{
    if (room.sites.empty() || ms<room.checkHutsMs || !room.held.empty()) { return; }
    room.checkHutsMs=ms+500;
    bool all=true,occupied=false;
    for (Peer peer:room.peers)
    {
        const auto& s=sessions[peer];
        all&=s.player.summitMs!=0;
        const auto& p=s.motion.latest;
        if (!p.id) { occupied=true; continue; }
        // 连门外坡道也留一圈缓冲。掉线留位期间暂缓换址，以免重连站到半空。
        for (const auto& h:room.huts)
        {
            if (h.placed && std::abs(p.x-h.x)<hutX+1.5f && p.z>h.z-hutZ-1.5f && p.z<h.z+hutZ+6.5f)
            { occupied=true; }
        }
    }
    if (all && !room.allReached && room.huts[0].placed) { room.moveHuts=true; }
    room.allReached=all;
    if (!room.huts[0].placed || (room.moveHuts && !occupied)) { PlaceShelters(realm,room); }
}

// 同一房间的地面物资只有一份。扣除、拾取、添燃料与普通消耗按收包顺序结算。
void RoomServer::HandleSupply(Peer peer,SupplyEvent event)
{
    auto& s=sessions[peer];
    auto& room=realms.at(s.realm).rooms[s.mountain][s.room];
    // 修理和添火使用房间内序号，并复核坐标，换址前的迟到请求不能作用在新屋上。
    const auto index=event.point.id;
    auto& hut=room.huts[index<room.huts.size()?index:0];
    auto& drops=room.drops;
    const auto ms=room.ElapsedMs();
    const auto now=std::chrono::steady_clock::now();
    const auto& feet=s.motion.latest;
    std::erase_if(drops,[ms](const GroundItem& p){ return ms-p.ms>=dropLifeMs; });
    auto& p=event.point;
    auto& error=event.error;
    auto nearPoint=[&](const GroundItem& spot,float r)
    {
        return std::hypot(feet.x-spot.x,feet.z-spot.z)<=r && std::abs(feet.y-spot.y)<2.5f;
    };
    // v18 直接采用首位玩家上报的唯一地点。v19 的候选地点在 Handle 中交给房间抽取。
    if (now<s.nextSupply || s.rescue.state==Condition::Down || s.rescue.state==Condition::Failed ||
             s.rescue.Rising(ms)) { error=SupplyError::Busy; }
    else if (event.action!=Supply::Consume && (!feet.id || now-s.motion.received>std::chrono::seconds(3)))
    { error=SupplyError::Range; }
    else if (event.action==Supply::Consume)
    {
        if (p.item>1 || !s.inventory[p.item]) { error=SupplyError::Empty; }
        else { --s.inventory[p.item]; }
    }
    else if (event.action==Supply::Drop)
    {
        if (!nearPoint(p,3.2f) || p.groundY>p.y+.05f || p.groundY<p.y-8.f) { error=SupplyError::Range; }
        else if (!s.inventory[p.item]) { error=SupplyError::Empty; }
        else if (drops.size()>=maxDrops) { error=SupplyError::Full; }
        else
        {
            --s.inventory[p.item];
            // 重试仍可补回自己消耗的物资，已交给同伴或留在地上的不能再领一份。
            --s.retryKit[p.item];
            p.id=room.nextDropId++;
            p.ms=ms;
            drops.push_back(p);
            p.fromX=feet.x;
            p.fromY=feet.y+1.14f;
            p.fromZ=feet.z;
        }
    }
    else if (event.action==Supply::Take)
    {
        auto found=std::find_if(drops.begin(),drops.end(),[&](const GroundItem& d){ return d.id==p.id; });
        if (found==drops.end()) { error=SupplyError::Gone; }
        else if (ms-found->ms<dropFlightMs) { error=SupplyError::Busy; }
        else if (!nearPoint(*found,3.3f)) { error=SupplyError::Range; }
        else if (s.inventory[found->item]>=itemLimit[found->item]) { error=SupplyError::Full; }
        else
        {
            p=*found;
            ++s.inventory[p.item];
            // 背包上限留到重试时再算，避免满配出发、吃掉后拾回又放下导致少领。
            if (s.retryKit[p.item]<2*itemLimit[p.item]) { ++s.retryKit[p.item]; }
            drops.erase(found);
        }
    }
    else if (index>=room.huts.size() || !hut.placed || std::abs(feet.y-hut.y)>5.f) { error=SupplyError::Range; }
    else if (event.action==Supply::Repair)
    {
        float dx=std::abs(feet.x-hut.x)-hutX,dz=std::abs(feet.z-hut.z)-hutZ;
        if (hut.repair==100) { error=SupplyError::Finished; }
        else if (std::hypot(std::max(0.f,dx),std::max(0.f,dz))>4.6f || std::abs(p.x-hut.x)>hutX+.4f ||
                 std::abs(p.z-hut.z)>hutZ+.4f || std::abs(p.y-hut.y)>5.5f) { error=SupplyError::Range; }
        else { hut.repair+=10; }
    }
    else
    {
        if (hut.repair!=100 || std::abs(p.x-hut.x)>.1f || std::abs(p.z-hut.z)>.1f ||
            std::abs(feet.y-hut.y)>1.f || std::abs(feet.x-hut.x)>=hutX ||
            std::abs(feet.z-hut.z)>=hutZ || std::hypot(feet.x-hut.x,feet.z-hut.z+2.25f)>3.8f)
        { error=SupplyError::Range; }
        else if (!s.inventory[2]) { error=SupplyError::Empty; }
        else
        {
            --s.inventory[2];
            hut.endMs=std::max(ms,hut.endMs)+stoveMs;
        }
    }
    if (event.action!=Supply::Site && error==SupplyError::None)
    {
        s.nextSupply=now+std::chrono::milliseconds(event.action==Supply::Repair?380:120);
    }
    Message reply{Op::Supplied,s.realm};
    reply.mountain=s.mountain;
    reply.room=s.room;
    reply.self=s.player.id;
    reply.supply=event;
    reply.huts=room.huts;
    const auto recipients=room.peers;
    for (Peer listener:recipients)
    {
        if (listener!=peer && (error!=SupplyError::None || event.action==Supply::Consume)) { continue; }
        reply.inventory=sessions[listener].inventory;
        if (!network.Send(listener,Encode(reply))) { Remove(listener,true); }
    }
}

void RoomServer::TendFire(Peer peer,const Campfire& target)
{
    auto& session=sessions[peer];
    auto& room=realms.at(session.realm).rooms[session.mountain][session.room];
    auto& fires=room.fires;
    const auto ms=room.ElapsedMs();
    std::erase_if(fires,[ms](const Campfire& f){ return f.endMs<=ms; });
    Message reply{Op::Fires,session.realm};
    reply.mountain=session.mountain;
    reply.room=session.room;
    reply.self=session.player.id;
    const auto& player=session.motion.latest;
    const auto now=std::chrono::steady_clock::now();
    auto within=[](const auto& a,const Campfire& b,float radius,float height)
    {
        float dx=a.x-b.x,dz=a.z-b.z;
        return dx*dx+dz*dz<=radius*radius && std::abs(a.y-b.y)<=height;
    };
    // 地形和准星由客户端判断。服务端复核同房目标和最近一次脚底坐标，给移动同步留少量余量。
    if (!session.inventory[2] || session.rescue.state==Condition::Down || session.rescue.state==Condition::Failed ||
        !player.id || now-session.motion.received>std::chrono::seconds(3) || now<session.nextFire)
    {
        reply.fireError=FireError::Range;
    }
    else if (target.id)
    {
        auto fire=std::find_if(fires.begin(),fires.end(),[&](const Campfire& f){ return f.id==target.id; });
        if (fire==fires.end()) { reply.fireError=FireError::Expired; }
        else if (!within(player,*fire,fireRadius+.65f,fireHeight+.45f)) { reply.fireError=FireError::Range; }
        else
        {
            // 同时添柴按收包顺序累加，不能用客户端看到的旧剩余时间覆盖其他人的投入。
            fire->endMs+=fireKitMs;
            fire->fedMs=ms;
        }
    }
    else if (!within(player,target,2.1f,1.5f)) { reply.fireError=FireError::Range; }
    else if (std::any_of(fires.begin(),fires.end(),[&](const Campfire& f){ return within(target,f,fireRadius,fireHeight); }))
    {
        reply.fireError=FireError::Nearby;
    }
    else if (fires.size()>=maxRoomPlayers) { reply.fireError=FireError::Full; }
    else
    {
        fires.push_back({room.nextFireId++,ms,ms+fireKitMs,ms,target.x,target.y,target.z});
    }
    const bool accepted=reply.fireError==FireError::None;
    if (accepted)
    {
        ++session.fireUses;
        --session.inventory[2];
        session.nextFire=now+std::chrono::milliseconds(450);
    }
    reply.fireUses=session.fireUses;
    reply.fires=fires;
    // 只在状态变化时发可靠快照，不按帧广播剩余秒数。失败仅回给本人。
    const auto recipients=room.peers;
    for (Peer listener:recipients)
    {
        if (!accepted && listener!=peer) { continue; }
        reply.inventory=sessions[listener].inventory;
        if (!network.Send(listener,Encode(reply))) { Remove(listener,true); }
    }
}

void RoomServer::CancelHelp(Room& room,std::uint32_t helper)
{
    for (auto p:room.peers)
    {
        auto& r=sessions[p].rescue;
        if (r.state==Condition::Down && r.helper==helper) { r.helper=r.helpAt=0; }
    }
}

bool RoomServer::CanHelp(const Session& helper,const Rescue& r,std::uint32_t ms) const
{
    const auto& m=helper.motion.latest;
    const auto& own=helper.rescue;
    if (!m.id || m.gait!=Gait::Idle || m.camera || m.stand.placed ||
        own.state==Condition::Down || own.state==Condition::Failed || own.Rising(ms) ||
        std::chrono::steady_clock::now()-helper.motion.received>std::chrono::seconds(3)) { return false; }
    float dx=m.x-r.x,dy=m.y-r.y,dz=m.z-r.z;
    // 移动包每轴按 1/32 米取整，补偿边缘位置最多约 2.8 厘米的量化误差。
    constexpr float limit=assistRadius+.028f;
    return dx*dx+dy*dy+dz*dz<=limit*limit;
}

void RoomServer::UpdateRescues(Room& room,bool publish)
{
    if (room.peers.empty()) { return; }
    const auto ms=room.ElapsedMs();
    for (auto peer:room.peers)
    {
        auto& r=sessions[peer].rescue;
        if (r.state!=Condition::Down) { continue; }
        if (ms-r.downAt>=downLimitMs || (room.peers.size()==1 && room.held.empty()))
        {
            r.state=Condition::Failed;
            r.helper=r.helpAt=0;
            publish=true;
        }
        else if (r.helper)
        {
            auto it=std::find_if(room.peers.begin(),room.peers.end(),[&](Peer p){ return sessions[p].player.id==r.helper; });
            // 没收到按满后的确认绝不自动扶起，避免断网或切到后台仍完成救援。
            if (it==room.peers.end() || !CanHelp(sessions[*it],r,ms) || ms-r.helpAt>assistMs+2500)
            {
                r.helper=r.helpAt=0;
                publish=true;
            }
        }
    }
    if (!publish) { return; }
    const auto& first=sessions[room.peers.front()];
    Message msg{Op::Rescues,first.realm};
    msg.mountain=first.mountain;
    msg.room=first.room;
    for (auto p:room.peers) { if (sessions[p].rescue.id) { msg.rescues.push_back(sessions[p].rescue); } }
    const auto bytes=Encode(msg);
    const auto recipients=room.peers;
    for (auto p:recipients) { if (!network.Send(p,bytes)) { Remove(p,true); } }
}

void RoomServer::AssistPlayer(Peer peer,const Message& request)
{
    auto& player=sessions[peer];
    auto& room=realms.at(player.realm).rooms[player.mountain][player.room];
    const auto ms=room.ElapsedMs();
    const auto id=player.player.id;
    const auto action=request.action;
    if (request.patient==id)
    {
        auto& r=player.rescue;
        if (action==Assist::Down && !player.player.summitMs && r.state==Condition::Standing)
        {
            // 使用本人最后一次同步的脚底，不接受救援请求单独指定位置。
            const auto& foot=player.motion.latest;
            if (!foot.id || foot.gait!=Gait::Idle) { return; }
            CancelHelp(room,id);
            r.id=id;
            r.x=foot.x; r.y=foot.y; r.z=foot.z;
            r.state=Condition::Down;
            r.downAt=ms;
        }
        else if (action==Assist::GiveUp && r.state==Condition::Down)
        {
            r.state=Condition::Failed;
            r.helper=r.helpAt=0;
        }
        // 旧版只清除救援状态。坠谷也能直接重试，此时可能完全没有救援记录。
        else if (action==Assist::Restart && !player.player.summitMs && r.state!=Condition::Down && !r.Rising(ms))
        {
            r={};
            for (unsigned i=0;i<itemLimit.size();++i)
            { player.retryKit[i]=std::min(player.retryKit[i],itemLimit[i]); }
            player.inventory=player.retryKit;
            room.changed=true;
        }
        else { return; }
        UpdateRescues(room,true);
        return;
    }

    for (auto p:room.peers)
    {
        auto& r=sessions[p].rescue;
        if (r.id!=request.patient || r.state!=Condition::Down || ms-r.downAt>=downLimitMs) { continue; }
        if (action==Assist::Begin && !r.helper && CanHelp(player,r,ms))
        {
            // 同一时刻一人只能救一个同伴，先到者取得本次救援。
            CancelHelp(room,id);
            r.helper=id;
            r.helpAt=ms;
        }
        else if (action==Assist::Cancel && r.helper==id) { r.helper=r.helpAt=0; }
        else if (action==Assist::Finish && r.helper==id && ms-r.helpAt>=assistMs && ms-r.helpAt<=assistMs+2500 &&
                 CanHelp(player,r,ms))
        {
            r.state=Condition::Revived;
            r.roseAt=ms;
        }
        else { return; }
        UpdateRescues(room,true);
        return;
    }
}

void RoomServer::Handle(Peer peer,const Bytes& data,bool realtime)
{
    auto& session=sessions[peer];
    auto now=std::chrono::steady_clock::now();
    if (now-session.window>=std::chrono::seconds(1))
    {
        session.window=now;
        session.requests=session.updates=session.photoParts=0;
    }
    if (!session.connected) { return; }
    if (realtime || IsMotionPacket(data))
    {
        // 和每秒 8 次的进退房请求分开限流。服务器只认当前连接占用的房间及 ID。
        Motion pose;
        if (session.room==lobby || ++session.updates>40 || !DecodeMotion(data,pose) || pose.id!=session.player.id) { return; }
        // 移动通道只由服务端绑定的游戏服和房间决定转发对象，不信任客户端传入的路由。
        auto& room=realms.at(session.realm).rooms[session.mountain][session.room];
        auto& state=session.motion;
        const auto& old=state.latest;
        // 可靠动作重发可能晚于下一次位置更新。新快照已包含动作结果，不允许旧包把它改回去。
        const auto elapsed=static_cast<std::uint16_t>(pose.ms-old.ms);
        if (old.id && now-state.received<std::chrono::seconds(4) && (!elapsed || elapsed>=0x8000u)) { return; }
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
        // network.RelayMotion(room.peers,peer,data); // 旧版每个上行包立即转发五次。
        // 始终只留最后一帧。短时间内多次上报位置，也不能覆盖尚未发出的动作变化。
        pose.site=0; // 灾害候选只供服务器本次判断。
        if (pose.gait==Gait::Idle && old.gait==Gait::Idle && now-state.received<std::chrono::milliseconds(900))
        {
            auto previous=old;
            previous.ms=pose.ms; // 时间戳不能当作姿势改变。急停后允许一次确认。
            if (pose==previous && state.revision!=state.actionRevision) { return; }
        }
        // 优先级由服务器比较实际状态决定，不由客户端指定。即使后续位置包先到也能补发动作。
        if (ImportantChange(old,pose)) { room.pendingActions|=1u<<session.player.slot; }
        ++state.revision;
        if (!old.id || old.segment!=pose.segment || old.gait!=pose.gait || old.lamp!=pose.lamp ||
            old.stand!=pose.stand || old.shutter!=pose.shutter || old.camera!=pose.camera || old.zoom!=pose.zoom)
        {
            state.actionRevision=state.revision;
        }
        state.latest=pose;
        state.received=now;
        return;
    }
    Message request{};
    // 合影分片受轮次、摄影者、总量、顺序和超时限制，不挤占普通控制消息配额。
    // 原 ++session.requests>8 对普通请求不变。照片每秒最多接收一张上限大小的分片数。
    if (!Decode(data,request) || (request.op==Op::Summit && request.peak.kind==Peak::Part
        ? ++session.photoParts>(printLimit+printChunk-1)/printChunk : ++session.requests>8))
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
    if (request.op==Op::Supply)
    {
        if (session.room==lobby || request.mountain!=session.mountain || request.room!=session.room) { return; }
        if (request.supply.action==Supply::Site)
        {
            auto& realm=realms.at(session.realm);
            auto& room=realm.rooms[session.mountain][session.room];
            if (!room.sites.empty()) { return; }
            for (const auto& site:request.sites)
            {
                if (std::abs(site.x)>5000 || std::abs(site.y)>5000 || std::abs(site.z)>5000) { continue; }
                if (std::none_of(room.sites.begin(),room.sites.end(),[&](const ShelterSite& other)
                    { return std::hypot(site.x-other.x,site.z-other.z)<22; })) { room.sites.push_back(site); }
            }
            if (!room.sites.empty()) { PlaceShelters(realm,room); }
        }
        else { HandleSupply(peer,request.supply); }
        return;
    }
    if (request.op==Op::Summit)
    {
        if (session.room!=lobby && request.mountain==session.mountain && request.room==session.room)
        { HandlePeak(peer,request); }
        return;
    }
    if (request.op==Op::Assist)
    {
        if (session.room!=lobby && request.mountain==session.mountain && request.room==session.room)
        {
            AssistPlayer(peer,request);
        }
        return;
    }
    if (request.op==Op::TendFire)
    {
        // 倒地和生火在途时也要回复失败，否则客户端会一直等待库存确认。
        if (session.room!=lobby && request.mountain==session.mountain && request.room==session.room)
        {
            TendFire(peer,request.target);
        }
        return;
    }
    if (request.op==Op::Gesture)
    {
        if (session.room==lobby || request.mountain!=session.mountain || request.room!=session.room ||
            now<session.nextGesture) { return; }
        const auto& room=realms.at(session.realm).rooms[session.mountain][session.room];
        const auto ms=room.ElapsedMs();
        if (session.rescue.state==Condition::Down || session.rescue.state==Condition::Failed ||
            session.rescue.Rising(ms)) { return; }
        for (auto p:room.peers)
        {
            const auto& r=sessions[p].rescue;
            if (r.helper==session.player.id && r.state==Condition::Down) { return; }
        }
        // 只广播一次。客户端按房间时钟计算姿势，房间名单和断线重连都不补播。
        session.nextGesture=now+std::chrono::milliseconds(gestureMs);
        request.gesture.id=session.player.id;
        request.gesture.ms=ms;
        const auto bytes=Encode(request);
        for (auto p:room.peers) { network.Send(p,bytes); }
        return;
    }
    if (request.op==Op::Whistle)
    {
        // 只向当前房间回送，包括本人。各自按听者的位置和天气处理声音。
        if (session.room==lobby || request.mountain!=session.mountain || request.room!=session.room ||
            now<session.nextWhistle) { return; }
        session.nextWhistle=now+std::chrono::seconds(whistleCooldown);
        const auto& room=realms.at(session.realm).rooms[session.mountain][session.room];
        request.whistle.id=session.player.id;
        request.whistle.distress=session.rescue.state==Condition::Down;
        request.whistle.ms=room.ElapsedMs();
        const auto signal=Encode(request);
        for (Peer listener:room.peers) { network.Send(listener,signal); }
        return;
    }
    if (request.op==Op::Leave && session.room!=lobby)
    {
        Leave(peer);
        // 退房者依赖人数目录确认退出，本轮暂缓大厅广播时单独回复。
        if (now<realms.at(session.realm).nextLobby && !network.Send(peer,Occupancy(session.realm))) { Remove(peer); }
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
            std::array<bool,maxRoomPlayers> used{};
            for (Peer occupant:room.peers) { used[sessions[occupant].player.slot]=true; }
            for (const auto& seat:room.held) { used[seat.player.slot]=true; }
            session.player.slot=static_cast<std::uint8_t>(std::find(used.begin(),used.end(),false)-used.begin());
            session.player.name=request.name;
            session.player.look=request.look;
            session.inventory=request.inventory;
            session.retryKit=request.inventory;
            static std::random_device random;
            do { for (auto& part:session.ticket) { part=random(); } } while (session.ticket==ResumeTicket{});
            // 空房重新开局才重置时间。后来者、重试和更换首位玩家都不重置。
            if (room.peers.empty() && room.held.empty())
            {
                room.started=now;
                room.world={};
                room.photo={};
                room.fires.clear();
                room.nextFireId=1;
                room.huts={};
                room.sites.clear();
                room.checkHutsMs=0;
                room.moveHuts=false;
                room.drops.clear();
                room.nextDropId=1;
                room.nextHazard=13000;
                room.lastSync=0;
            }
            if (room.photo.state.kind==Peak::Done) { ClosePhoto(room,false); }
            room.allReached=false;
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
    // if (!realm.refreshLobby) { return; } // 名单即时更新，大厅人数合并刷新。
    if (!realm.refreshLobby && !realm.lobbyPending) { return; }
    const bool changed=realm.refreshLobby;
    if (changed) { realm.lobbyPending=true; }
    realm.refreshLobby=false;
    auto& rooms=realm.rooms;
    const auto now=std::chrono::steady_clock::now();
    if (now>=realm.nextLobby)
    {
        realm.lobbyPending=false;
        realm.nextLobby=now+std::chrono::milliseconds(750);
        auto lobbyData=Occupancy(id);
        for (Peer peer=0;peer<sessions.size();++peer)
        {
            auto& session=sessions[peer];
            if (!session.connected || session.realm!=id || session.room!=lobby) { continue; }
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
    if (!changed) { return; }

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
            roster.huts=room.huts;
            for (const auto& p:room.drops)
            {
                if (room.world.ms-p.ms<dropLifeMs) { roster.drops.push_back(p); }
            }
            for (auto& fire:room.fires)
            {
                if (fire.endMs>room.world.ms) { roster.fires.push_back(fire); }
            }
            for (Peer peer:recipients)
            {
                roster.members.push_back(sessions[peer].player);
                if (sessions[peer].rescue.id) { roster.rescues.push_back(sessions[peer].rescue); }
            }
            for (Peer peer:recipients)
            {
                // 成员变化后同一个站位可能已经换人。重发当前姿态，无需等待远处玩家下次移动。
                sessions[peer].motion.sent={};
                roster.self=sessions[peer].player.id;
                roster.fireUses=sessions[peer].fireUses;
                roster.inventory=sessions[peer].inventory;
                roster.ticket=sessions[peer].ticket; // 不放进公共成员列表。
                // 已经收到过名单的玩家仍有原凭据，发包失败时走与意外掉线相同的处理。
                if (!network.Send(peer,Encode(roster))) { Remove(peer,true); continue; }
                // 重连者先收到名单，再恢复同一轮合影的下载。已接收者不重复下发。
                const auto& player=sessions[peer].player;
                auto& photo=room.photo;
                if (sessions[peer].resumed && photo.participants[player.slot]==player.id &&
                    (photo.state.kind==Peak::Done || (photo.state.kind==Peak::Sharing && !(photo.saved&(1u<<player.slot)))))
                { PeakMessage(room,photo.state,peer); }
                sessions[peer].resumed=false;
            }
        }
    }
    // 刷新移至 Update 末尾，和本轮的移动包一起提交。
    // network.Flush();
}

// 按接收者分别合包。三脚架附近的队友仍然用近景频率，放置者走远也不影响取景。
static MotionRange RangeFor(const Motion& viewer,const Motion& target,MotionRange previous)
{
    if (!viewer.id || target.gait==Gait::Slide) { return MotionRange::Near; }
    auto distanceSquared=[&](const auto& eye)
    {
        float dx=eye.x-target.x,dy=eye.y-target.y,dz=eye.z-target.z;
        return dx*dx+dy*dy+dz*dz;
    };
    auto distance=distanceSquared(viewer);
    if (viewer.stand.placed) { distance=std::min(distance,distanceSquared(viewer.stand)); }
    // 离开时稍微放宽距离，避免玩家在分界线附近频繁换档。
    const float nearLimit=previous==MotionRange::Near?36.f:30.f;
    const float middleLimit=previous==MotionRange::Far?90.f:102.f;
    if (distance<=nearLimit*nearLimit) { return MotionRange::Near; }
    return distance<=middleLimit*middleLimit?MotionRange::Middle:MotionRange::Far;
}

void RoomServer::PublishMotions()
{
    using namespace std::chrono;
    const auto now=steady_clock::now();
    if (now<nextMotionCheck) { return; }
    nextMotionCheck=now+milliseconds(8);
    for (auto& [id,realm]:realms)
    for (auto& mountain:realm.rooms)
    for (auto& room:mountain)
    {
        if (room.peers.size()<2) { room.pendingActions=0; continue; }
        // 关键状态不等普通位置的带宽时隙。短时间连续开关取最后状态，避免可靠队列积压。
        const bool urgent=room.pendingActions && now>=room.nextAction;
        bool retryActions=false;
        for (Peer peer:room.peers)
        {
            auto& viewer=sessions[peer].motion;
            if (viewer.nextBatch==steady_clock::time_point{})
            {
                // 多间房同时开局时，按入房流水号分散首轮发送时间，减小出口瞬间排队。
                viewer.nextBatch=now+milliseconds(((sessions[peer].player.id>>8)*37u)%125);
            }
            if (!urgent && now<viewer.nextBatch) { continue; }
            MotionBatch batch;
            std::size_t count=0;
            for (Peer other:room.peers)
            {
                if (other==peer) { continue; }
                const bool pending=(room.pendingActions & (1u<<sessions[other].player.slot))!=0;
                if (pending!=urgent) { continue; }
                const auto& source=sessions[other].motion;
                auto& sent=viewer.sent[sessions[other].player.slot];
                if (!source.latest.id || source.revision==sent.revision || now-source.received>seconds(2)) { continue; }
                const auto range=RangeFor(viewer.latest,source.latest,sent.range);
                // 起步、急停、传送、开灯和相机动作无需等到下个远景周期。
                const bool priority=urgent || sent.revision<source.actionRevision || sent.range!=range;
                if (!priority && now<sent.due) { continue; }
                auto& pose=batch[count++];
                pose=source.latest;
                pose.range=range;
                const auto interval=milliseconds(range==MotionRange::Near?125:range==MotionRange::Middle?333:1000);
                // 混合远近队友时沿用原周期，网络恢复时不补发积压的历史帧。
                sent.due=priority || now-sent.due>=interval ? now+interval : sent.due+interval;
                sent.range=range;
                sent.revision=source.revision;
            }
            if (!count) { continue; }
            auto data=EncodeMotionBatch(sessions[peer].player.id,batch,count);
            if (!network.Send(peer,data,!urgent))
            {
                // 本轮没有交给 ENet 的关键状态仍需重试，不能当作已经发出。
                viewer.sent={};
                if (urgent) { retryActions=true; }
                continue;
            }
            // 38 字节含 IPv4、UDP 和 ENet 头。大包按实际长度拉开发送间隔，不积压旧坐标。
            if (urgent)
            {
                // 只从下一轮位置预算扣除，连续操作不能把普通移动无限推迟。
                viewer.actionBytes=std::min<std::size_t>(viewer.actionBytes+data.size()+38,128);
            }
            else
            {
                auto spacing=((data.size()+38+viewer.actionBytes)*1000+motionBudget-1)/motionBudget;
                viewer.actionBytes=0;
                viewer.nextBatch=now+milliseconds(std::max<std::size_t>(125,spacing));
            }
        }
        if (urgent)
        {
            if (!retryActions) { room.pendingActions=0; }
            room.nextAction=now+milliseconds(80);
        }
    }
}

// 空闲房间只需定期校时。灾害开始和结束仍在下一次巡检广播。
void RoomServer::PublishWorlds()
{
    auto now=std::chrono::steady_clock::now();
    if (now<nextWorldCheck) { return; }
    nextWorldCheck=now+std::chrono::milliseconds(100);
    sharingRooms=0;
    for (auto& [id,realm]:realms)
    {
        auto& rooms=realm.rooms;
        for (int i=0;i<mountainCount;++i)
        {
            for (std::size_t j=0;j<rooms[i].size();++j)
            {
                auto& room=rooms[i][j];
                if (!room.held.empty() && std::erase_if(room.held,[&](const HeldSeat& s)
                {
                    if (now<s.expires) { return false; }
                    PeakLeave(room,s.player,false);
                    return true;
                }))
                {
                    realm.refreshLobby=true;
                    if (room.peers.empty() && room.held.empty()) { room.photo={}; }
                }
                if (room.peers.empty()) { continue; }
                UpdateRescues(room);
                auto ms=room.ElapsedMs();
                TickPeak(room,ms);
                UpdateShelters(realm,room,ms);
                auto& world=room.world;
                const bool ended=world.site && ms-world.hazardMs>=warningMs+hazardDurationMs[i];
                // if (ms-room.lastSync<1000) { continue; } // 旧版每秒校时，灾害开始时会重置 lastSync。
                if (!ended && ms-room.lastSync<worldSyncMs) { continue; }
                if (ended) { world={}; }
                room.lastSync=ms;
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

bool RoomServer::Update(std::uint32_t waitMs)
{
    // 网络异常时只让当前环境暂缓重试，不阻塞其他环境。
    if (consecutiveErrors && std::chrono::steady_clock::now()<retryAfter)
    {
        if (waitMs) { std::this_thread::sleep_until(retryAfter); }
        return true;
    }
    for (int i=0;i<128;++i)
    {
        // auto event=network.Poll(i==0?20:0); // 等待统一放在目录循环，避免每个环境额外等待 20 毫秒。
        auto event=network.Poll(i==0?waitMs:0);
        if (event.type==Event::None) { consecutiveErrors=0; break; }
        // 旧版单次收包错误就 return false，短时网卡异常不应让所有房间退出。
        if (event.type==Event::Error)
        {
            if (++consecutiveErrors==1) { std::fprintf(stderr,"收包异常，正在恢复网络服务。\n"); }
            if (consecutiveErrors>reconnectSeconds*10) { return false; }
            // std::this_thread::sleep_for(std::chrono::milliseconds(100)); // 多环境共用主循环。
            retryAfter=std::chrono::steady_clock::now()+std::chrono::milliseconds(100);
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
    PublishMotions();
    PublishWorlds();
    // 没有进退房时 Publish 会直接返回，移动包也应在本轮发出。
    network.Flush();
    return true;
}
}
