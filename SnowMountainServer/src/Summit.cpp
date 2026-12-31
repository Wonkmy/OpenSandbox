#include "RoomServer.h"
#include <algorithm>
#include <random>

namespace snow::net
{
void RoomServer::PeakMessage(Room& room,PeakEvent event,Peer only)
{
    if (room.peers.empty()) { return; }
    const auto& first=sessions[room.peers.front()];
    Message msg{Op::Summit,first.realm};
    msg.mountain=first.mountain;
    msg.room=first.room;
    msg.peak=event;
    const auto bytes=Encode(msg);
    for (auto peer:room.peers)
    {
        if (only!=maxConnections && only!=peer) { continue; }
        const auto& m=sessions[peer].player;
        if (event.kind!=Peak::Reached && event.kind!=Peak::Departed &&
            room.photo.participants[m.slot]!=m.id) { continue; }
        network.Send(peer,bytes);
    }
}

void RoomServer::ClosePhoto(Room& room,bool success)
{
    auto& p=room.photo;
    auto end=p.state;
    end.kind=success?Peak::Done:Peak::Closed;
    PeakMessage(room,end);
    auto members=p.participants;
    p={}; // 只在分发期间缓存底片，不在服务器落盘。
    if (success) { p.state=end; p.participants=members; }
}

void RoomServer::PeakLeave(Room& room,const Member& m,bool temporary)
{
    if (!temporary) { PeakMessage(room,{Peak::Departed,0,m.id,0}); }
    auto& p=room.photo;
    if (p.participants[m.slot]!=m.id) { return; }
    if (p.state.kind==Peak::Sharing)
    {
        // 保留掉线成员的原席位。恢复连接后只给本人重新传输。
        p.ready&=~(1u<<m.slot);
        p.offsets[m.slot]=0;
        if (!temporary) { p.participants[m.slot]=0; }
    }
    else if (p.state.kind==Peak::Done) { if (!temporary) { ClosePhoto(room,false); } }
    else { ClosePhoto(room,false); }
}

void RoomServer::HandlePeak(Peer peer,const Message& msg)
{
    auto& s=sessions[peer];
    auto& realm=realms.at(s.realm);
    auto& room=realm.rooms[s.mountain][s.room];
    auto& p=room.photo;
    auto& m=s.player;
    const auto ms=room.ElapsedMs();
    const unsigned bit=1u<<m.slot;
    const auto& e=msg.peak;
    if (e.actor!=m.id && e.kind!=Peak::Part) { return; }
    if (e.kind==Peak::Reach)
    {
        // 地形和触旗判定由客户端负责，服务端只接受本次入房的第一份个人成绩。
        if (m.summitMs || !e.ms || s.rescue.state==Condition::Down || s.rescue.state==Condition::Failed) { return; }
        m.summitMs=e.ms;
        room.checkHutsMs=0;
        UpdateShelters(realm,room,ms);
        room.changed=realm.refreshLobby=true;
        PeakMessage(room,{Peak::Reached,0,m.id,ms});
        return;
    }
    if (!m.summitMs) { return; }
    if (e.kind==Peak::Request)
    {
        if (room.peers.size()<2) { return; }
        std::array<std::uint32_t,maxRoomPlayers> present{};
        for (auto other:room.peers)
        {
            const auto& player=sessions[other].player;
            if (!player.summitMs) { return; }
            present[player.slot]=player.id;
        }
        if (p.state.kind==Peak::Done && present!=p.participants) { p={}; }
        if (p.state.kind==Peak::Closed)
        {
            p.participants=present;
            p.state={Peak::Collect,++nextPhotoId,0,ms};
            PeakMessage(room,p.state);
        }
        if (p.state.kind==Peak::Collect && present==p.participants) { p.requests|=bit; }
        return;
    }
    if (p.participants[m.slot]!=m.id || e.token!=p.state.token || p.state.kind==Peak::Done) { return; }
    if (p.state.kind==Peak::Sharing)
    {
        if (e.kind==Peak::Ready) { p.ready|=bit; }
        if (e.kind==Peak::Saved) { p.saved|=bit; }
        // 某台电脑写盘失败时，其他人继续接收原图。失败者可在本轮结束后重新发起。
        if (e.kind==Peak::Missed) { p.failed|=bit; p.ready&=~bit; }
        return;
    }
    if (e.kind==Peak::Ready && p.state.kind==Peak::Gather) { p.ready|=bit; return; }
    if (m.id!=p.state.actor) { return; }
    if (e.kind==Peak::Missed && p.state.kind==Peak::Cheer)
    {
        // 画幅里有人缺席，仅允许原摄影者重新构图，不重选或重复传送。
        p.state={Peak::Frame,p.state.token,m.id,ms};
        PeakMessage(room,p.state);
        return;
    }
    if (e.kind==Peak::Cancel) { ClosePhoto(room,false); return; }
    if (e.kind==Peak::Shutter && p.state.kind==Peak::Frame)
    {
        // 所有人根据同一个房间时刻举手，留出抬臂和消息传输时间再曝光。
        p.state={Peak::Cheer,p.state.token,m.id,ms};
        PeakMessage(room,p.state);
        return;
    }
    if (e.kind!=Peak::Part || p.state.kind!=Peak::Cheer) { return; }
    if ((p.total && p.total!=e.actor) || !AppendPrint(p.image,e,msg.chunk)) { ClosePhoto(room,false); return; }
    p.total=e.actor;
    if (p.image.size()==p.total)
    {
        p.state={Peak::Sharing,p.state.token,m.id,ms};
        p.ready=bit;
        p.offsets[m.slot]=p.total;
        PeakMessage(room,p.state);
    }
}

void RoomServer::TickPeak(Room& room,std::uint32_t ms)
{
    auto& p=room.photo;
    auto& state=p.state;
    if (state.kind==Peak::Closed || state.kind==Peak::Done) { return; }
    unsigned elapsed=ms-state.ms,mask=0;
    for (unsigned i=0;i<maxRoomPlayers;++i)
    {
        if (p.participants[i]) { mask|=1u<<i; }
    }
    if (state.kind==Peak::Collect && elapsed>=1200)
    {
        // 每个申请人只有一张票。窗口内有新成员加入则重新等待全员登顶。
        std::vector<unsigned> candidates;
        for (auto peer:room.peers)
        {
            auto& m=sessions[peer].player;
            if (p.participants[m.slot]!=m.id || !m.summitMs) { ClosePhoto(room,false); return; }
            if (p.requests&(1u<<m.slot)) { candidates.push_back(m.id); }
        }
        if (candidates.empty()) { ClosePhoto(room,false); return; }
        static std::mt19937 random(std::random_device{}());
        unsigned chosen=candidates[std::uniform_int_distribution<std::size_t>(0,candidates.size()-1)(random)];
        state={Peak::Gather,state.token,chosen,ms};
        PeakMessage(room,state);
    }
    else if (state.kind==Peak::Gather && (p.ready&mask)==mask)
    {
        state={Peak::Frame,state.token,state.actor,ms};
        PeakMessage(room,state);
    }
    else if (state.kind==Peak::Sharing)
    {
        if (((p.saved|p.failed)&mask)==mask)
        {
            ClosePhoto(room,!p.failed);
            // 出片时加入的新玩家未参加本次拍摄，下次全员登顶后仍可合影。
            for (auto peer:room.peers)
            {
                const auto& m=sessions[peer].player;
                if (p.state.kind==Peak::Done && p.participants[m.slot]!=m.id) { ClosePhoto(room,false); break; }
            }
            return;
        }
        // 多间房同时合影时带宽会被平分。只给连续无进展的传输计超时。
        if (elapsed>180000) { ClosePhoto(room,false); return; }
        ++sharingRooms;
        // 每 100ms 补充出口额度，按站位轮流投递，慢网不挤占其他房间的同步。
        p.credit=std::min(24000u,p.credit+photoRate/10);
        unsigned skipped=0;
        while (p.credit>=1200 && skipped<maxRoomPlayers)
        {
            unsigned slot=p.nextSlot++%maxRoomPlayers;
            ++skipped;
            auto& offset=p.offsets[slot];
            if (!(p.ready&(1u<<slot)) || offset>=p.total) { continue; }
            for (auto peer:room.peers)
            {
                const auto& dest=sessions[peer];
                if (dest.player.id!=p.participants[slot]) { continue; }
                Message part{Op::Summit,dest.realm};
                part.mountain=dest.mountain; part.room=dest.room;
                part.peak={Peak::Part,state.token,p.total,offset};
                auto end=std::min(p.total,offset+printChunk);
                part.chunk.assign(p.image.begin()+offset,p.image.begin()+end);
                if (!network.Send(peer,Encode(part),false,true)) { return; }
                offset=end;
                state.ms=ms;
                p.credit-=1200;
                skipped=0;
                break;
            }
        }
    }
    else if (elapsed>(state.kind==Peak::Frame?90000u:30000u)) { ClosePhoto(room,false); }
}
}
