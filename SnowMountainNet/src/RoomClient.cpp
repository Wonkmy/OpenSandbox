#include "SnowNet/RoomClient.h"
#include <utility>
#include <algorithm>
#include <cmath>

namespace snow::net
{
// 原房间失效时只清本局身份，保留已经重新连上的大厅和服务器下发的目录。
void RoomClient::ClearRoom()
{
    mountain=lobby;
    room=lobby;
    self=0;
    ticket={};
    attempts=0;
    dialing=resumeSent=false;
    members.clear();
    peak={};
    photoGroup.clear();
    savedToken=0;
    nextRequest={};
    peakNotices.clear();
    print={};
    uploaded=printSize=0;
    movements.clear();
    whistles.clear();
    ClearGestures();
    rescues.clear();
    fires.clear();
    inventory={};
    drops.clear();
    supplies.clear();
    huts={};
    nextSupply={};
    supplyPending=false;
    fireUses=0;
    firePending=false;
    nextFire={};
    fireError=FireError::None;
    world={};
    clockAnchor={};
    anchorSeconds=correction=0;
}

void RoomClient::Disconnect()
{
    network.Close();
    state=State::Offline;
    realm=0;
    realms.clear();
    rooms={};
    ClearRoom();
    serverIp.clear();
    environmentKey.clear();
    // serverPort=0; // 取消客户端可变游戏端口。
    deadline=retryAt=attemptEnd={};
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

bool RoomClient::Connect(const char* ip,std::string_view environment)
{
    Disconnect();
    if (!ip || !ValidGameIp(ip) || !network.Connect(ip,gamePort)) { return Fail("无法连接游戏服务器"); }
    serverIp=ip;
    environmentKey=environment;
    // serverPort=port; // 只记住入房的 IP 和环境，禁止重连时跟随其他环境。
    WaitForReply(State::Connecting);
    return true;
}

// 只恢复已经确认入房的会话。主动退房、初次连接失败或错误协议都不自动占新席位。
void RoomClient::ConnectionLost()
{
    const auto now=std::chrono::steady_clock::now();
    if (state==State::InRoom)
    {
        state=State::Reconnecting;
        // 新连接从名单和服务器的拍摄状态恢复，不拼接两次连接上的照片。
        peak={};
        print.clear();
        uploaded=printSize=0;
        deadline=now+std::chrono::seconds(reconnectSeconds);
        attempts=0;
        movements.clear();
        whistles.clear();
        ClearGestures();
        error.clear();
    }
    else if (state!=State::Reconnecting)
    {
        Fail("与服务器的连接已断开");
        return;
    }
    network.Close(true);
    dialing=resumeSent=false;
    // 首次立即尝试，后续间隔 1、2、4 秒，失败不会延长整个重连窗口。
    int delay=attempts==0?0:attempts==1?1:attempts==2?2:4;
    retryAt=now+std::chrono::seconds(delay);
}

void RoomClient::RetryNow()
{
    if (WaitingToRetry()) { retryAt=std::chrono::steady_clock::now(); }
}

int RoomClient::SecondsLeft() const
{
    if (state!=State::Reconnecting) { return 0; }
    return std::max(0,int(std::chrono::ceil<std::chrono::seconds>(deadline-std::chrono::steady_clock::now()).count()));
}

double RoomClient::SyncAge() const
{
    // 旧版只看校时包。保留断线提示时限，并单独检测网络仍连通但房间不再推进的情况。
    const double age=std::chrono::duration<double>(std::chrono::steady_clock::now()-clockAnchor).count();
    return std::max(age-worldSyncMs*.001,std::min(age,network.AckAgeMs()*.001));
}

void RoomClient::UpdateReconnect()
{
    const auto now=std::chrono::steady_clock::now();
    // 原 Fail("重连超时，请重新选择房间") 允许沿用旧大厅，现在整次会话结束。
    if (now>=deadline) { Fail("重连超时"); return; }
    if (dialing)
    {
        if (now>=attemptEnd) { ConnectionLost(); }
        return;
    }
    if (now<retryAt) { return; }
    ++attempts;
    dialing=network.Connect(serverIp.c_str(),gamePort);
    if (!dialing) { ConnectionLost(); return; }
    attemptEnd=now+std::chrono::seconds(4);
}

bool RoomClient::SelectRealm(std::uint8_t id)
{
    if (state!=State::RealmList && state!=State::Lobby) { return false; }
    if (!id || std::none_of(realms.begin(),realms.end(),[&](const auto& entry){ return entry.id==id; }))
    {
        error="该游戏服未开启，请重新选择";
        return false;
    }
    if (state==State::Lobby && realm==id) { error.clear(); return true; }
    if (!network.Send(0,Encode(Message{Op::SelectRealm,id}))) { return Fail("选服请求发送失败"); }
    realm=id;
    rooms={}; // 等待新服的房间目录，期间不显示旧服人数。
    WaitForReply(State::Selecting);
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

bool RoomClient::Join(int targetMountain,int targetRoom,std::string_view nickname,const Appearance& look,const int* pack)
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
    Message msg{Op::Join,realm};
    msg.mountain=static_cast<std::uint8_t>(targetMountain);
    msg.room=static_cast<std::uint8_t>(targetRoom);
    msg.name=nickname;
    msg.look=look;
    if (pack)
    {
        for (unsigned i=0;i<itemLimit.size();++i)
        {
            msg.inventory[i]=static_cast<std::uint8_t>(std::clamp(pack[i],0,int(itemLimit[i])));
        }
    }
    if (!network.Send(0,Encode(msg))) { return Fail("进房申请发送失败"); }
    mountain=msg.mountain;
    room=msg.room;
    WaitForReply(State::Joining);
    return true;
}

void RoomClient::SendMotion(Motion pose,bool important)
{
    if (state!=State::InRoom) { return; }
    pose.id=self;
    // 关键动作丢失时由可靠通道补发，普通移动仍然只取最新位置。
    if (network.Send(0,EncodeMotion(pose),!important)) { network.Flush(); }
}

bool RoomClient::SendPeak(Peak action,std::uint32_t value)
{
    if (state!=State::InRoom) { return false; }
    auto now=std::chrono::steady_clock::now();
    if (action==Peak::Request && now<nextRequest) { return false; }
    Message msg{Op::Summit,realm};
    msg.mountain=mountain;
    msg.room=room;
    msg.peak={action,peak.token,self,value};
    if (!network.Send(0,Encode(msg))) { return false; }
    if (action==Peak::Request) { nextRequest=now+std::chrono::milliseconds(1200); }
    if (action==Peak::Saved) { savedToken=peak.token; }
    network.Flush();
    return true;
}

std::vector<std::string> RoomClient::TakePeakNotices() { return std::exchange(peakNotices,{}); }

void RoomClient::UploadPrint(Bytes image)
{
    if (peak.kind!=Peak::Cheer || peak.actor!=self || image.empty() || image.size()>printLimit) { return; }
    uploaded=0;
    print=std::move(image);
    nextPart={};
}

void RoomClient::PumpPrint()
{
    auto now=std::chrono::steady_clock::now();
    if (peak.kind!=Peak::Cheer || peak.actor!=self || uploaded>=print.size() || now<nextPart) { return; }
    // 每轮最多约 6 KiB，留出位置和交互消息的发送时间。
    nextPart=now+std::chrono::milliseconds(32);
    for (int i=0;i<6 && uploaded<print.size();++i)
    {
        Message msg{Op::Summit,realm};
        msg.mountain=mountain; msg.room=room;
        msg.peak={Peak::Part,peak.token,std::uint32_t(print.size()),std::uint32_t(uploaded)};
        auto end=std::min(print.size(),uploaded+printChunk);
        msg.chunk.assign(print.begin()+uploaded,print.begin()+end);
        if (!network.Send(0,Encode(msg),false,true)) { break; }
        uploaded=end;
    }
    network.Flush();
}

Bytes RoomClient::TakePrint()
{
    if (!printSize || print.size()!=printSize) { return {}; }
    printSize=0;
    return std::exchange(print,{});
}

void RoomClient::ReceivePeak(const Message& msg)
{
    if (state!=State::InRoom || msg.mountain!=mountain || msg.room!=room) { return; }
    const auto& e=msg.peak;
    if (e.kind==Peak::Reached || e.kind==Peak::Departed)
    {
        for (const auto& m:members)
        {
            if (m.id!=e.actor) { continue; }
            if (e.kind==Peak::Reached)
            {
                gestures[m.slot]={m.id,e.ms,Gesture::Cheer};
                peakNotices.push_back(m.name+"  成功登顶");
            }
            else { peakNotices.push_back(m.name+"  离开房间"); }
            break;
        }
        if (peakNotices.size()>12) { peakNotices.erase(peakNotices.begin()); }
        return;
    }
    if (e.kind==Peak::Part)
    {
        if (peak.kind!=Peak::Sharing || e.token!=peak.token) { return; }
        if ((printSize && printSize!=e.actor) || !AppendPrint(print,e,msg.chunk))
        {
            printSize=0;
            print.clear();
            SendPeak(Peak::Missed);
            return;
        }
        printSize=e.actor;
        return;
    }
    peak=e;
    // 锁定获批时的同伴。拍摄期间新加入的人不参与传送、欢呼或入镜检查。
    if (e.kind==Peak::Collect) { savedToken=0; }
    if (e.kind==Peak::Gather) { photoGroup=members; }
    if (e.kind==Peak::Cheer)
    {
        // 即使底片很快传完，手势仍按房间时间自然收尾。
        for (const auto& m:photoGroup) { gestures[m.slot]={m.id,e.ms,Gesture::Cheer}; }
    }
    if (e.kind==Peak::Closed || e.kind==Peak::Done) { photoGroup.clear(); }
    if (e.kind==Peak::Sharing)
    {
        if (PrintSaved()) { SendPeak(Peak::Saved); return; }
        // 摄影者同样从网络版底片生成相册原图，保证每台电脑的照片像素一致。
        if (self==e.actor && !print.empty()) { printSize=unsigned(print.size()); }
        else { print.clear(); printSize=0; SendPeak(Peak::Ready); }
    }
    else if (e.kind!=Peak::Cheer) { print.clear(); printSize=0; }
}

bool RoomClient::SendGesture(Gesture kind)
{
    if (state!=State::InRoom || kind>=Gesture::None) { return false; }
    // 高延迟时合并回包前的连按，避免占满房间控制消息的每秒限额。
    const auto now=std::chrono::steady_clock::now();
    if (now<gesturePendingUntil) { return true; }
    Message msg{Op::Gesture,realm};
    msg.mountain=mountain;
    msg.room=room;
    msg.gesture.kind=kind;
    if (!network.Send(0,Encode(msg))) { return false; }
    gesturePendingUntil=now+std::chrono::seconds(1);
    network.Flush();
    return true;
}

const GestureEvent* RoomClient::GestureOf(std::uint32_t id) const
{
    for (const auto& event:gestures) { if (event.id==id && id) { return &event; } }
    return nullptr;
}

bool RoomClient::SendWhistle(float x,float y,float z)
{
    if (state!=State::InRoom) { return false; }
    Message msg{Op::Whistle,realm};
    msg.mountain=mountain;
    msg.room=room;
    msg.whistle={0,0,x,y,z};
    if (!network.Send(0,Encode(msg))) { return false; }
    network.Flush();
    return true;
}

const Rescue* RoomClient::RescueOf(std::uint32_t id) const
{
    for (const auto& r:rescues) { if (r.id==id) { return &r; } }
    return nullptr;
}

bool RoomClient::SendAssist(Assist action,std::uint32_t id)
{
    if (state!=State::InRoom || !id) { return false; }
    Message msg{Op::Assist,realm};
    msg.mountain=mountain;
    msg.room=room;
    msg.action=action;
    msg.patient=id;
    if (!network.Send(0,Encode(msg))) { return false; }
    network.Flush();
    return true;
}

void RoomClient::SendSites(const std::vector<ShelterSite>& sites)
{
    if (state!=State::InRoom || huts[0].placed || sites.empty()) { return; }
    Message msg{Op::Supply,realm};
    msg.mountain=mountain;
    msg.room=room;
    msg.sites=sites;
    if (network.Send(0,Encode(msg))) { network.Flush(); }
}

bool RoomClient::SendSupply(Supply action,GroundItem point)
{
    auto now=std::chrono::steady_clock::now();
    if (state!=State::InRoom || supplyPending || firePending || now<nextSupply) { return false; }
    Message msg{Op::Supply,realm};
    msg.mountain=mountain;
    msg.room=room;
    msg.supply={action,point};
    if (!network.Send(0,Encode(msg))) { return false; }
    // 选址只在进山时上报，多个客户端同时上报仍只使用第一份地基。
    if (action!=Supply::Site)
    {
        supplyPending=true;
        nextSupply=now+std::chrono::milliseconds(action==Supply::Repair?560:250);
    }
    network.Flush();
    return true;
}

std::vector<SupplyEvent> RoomClient::TakeSupplies()
{
    return std::exchange(supplies,{});
}

bool RoomClient::TendFire(const Campfire& target)
{
    auto now=std::chrono::steady_clock::now();
    if (state!=State::InRoom || supplyPending || firePending || now<nextFire) { return false; }
    Message msg{Op::TendFire,realm};
    msg.mountain=mountain;
    msg.room=room;
    msg.target=target;
    if (!network.Send(0,Encode(msg))) { return false; }
    firePending=true;
    nextFire=now+std::chrono::milliseconds(650);
    network.Flush();
    return true;
}

FireError RoomClient::TakeFireError()
{
    return std::exchange(fireError,FireError::None);
}

bool RoomClient::Leave()
{
    if (state!=State::InRoom) { return false; }
    if (!network.Send(0,Encode(Message{Op::Leave,realm}))) { return Fail("离开房间失败"); }
    WaitForReply(State::Leaving);
    return true;
}

double RoomClient::WorldSeconds() const
{
    if (state!=State::InRoom && state!=State::Reconnecting) { return 0; }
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
    if (state==State::Joining || state==State::Reconnecting || estimate>current+.75)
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
    if (msg.op==Op::Realms)
    {
        if (state!=State::Connecting && state!=State::Reconnecting) { return false; }
        // 原 IP 可能已分给另一个环境，核对身份后才能选服或发送续接凭据。
        if (!environmentKey.empty() && msg.environment!=environmentKey) { return Fail("服务器环境已变更"); }
        environmentKey=msg.environment;
        realms=std::move(msg.realms);
        if (state==State::Connecting) { state=State::RealmList; return true; }

        // 断线只找原编号。配置重新排序或关服时，不能续接到别的服的同号房。
        if (std::none_of(realms.begin(),realms.end(),[&](const auto& entry){ return entry.id==realm; }))
        {
            /* 原来只清房间，保留连接重新选服。原服已关闭时旧会话整体失效。
            ClearRoom();
            rooms={};
            realm=0;
            state=State::RealmList;
            error="原游戏服已关闭，请重新选服";
            return true;
            */
            return Fail("原游戏服已关闭");
        }
        if (!network.Send(0,Encode(Message{Op::SelectRealm,realm}))) { ConnectionLost(); return true; }
        network.Flush();
        return true;
    }
    // 旧服最后一次广播可能排在选服确认前。只接收当前服的目录和房间数据。
    if (!realm || msg.realm!=realm) { return state==State::Selecting && msg.op==Op::Counts; }
    if (msg.op==Op::Counts)
    {
        // 申请尚未确认时可能先收到旧的大厅人数，不能把它误认为进房成功。
        if (state==State::InRoom) { return false; }
        if (state==State::Reconnecting)
        {
            // 新连接会先收到目录。只能用旧凭据恢复，绝不能把同号新房当作原房。
            rooms=std::move(msg.rooms);
            if (room>=rooms[mountain].size())
            {
                /* 原来保留重连时收到的目录。房间被移除后需要重新进入多人模式。
                ClearRoom();
                state=State::Lobby;
                error="原房间已关闭，请重新选房";
                return true;
                */
                return Fail("原房间已关闭");
            }
            if (resumeSent) { return true; }
            Message resume{Op::Resume,realm};
            resume.self=self;
            resume.ticket=ticket;
            resume.mountain=mountain;
            resume.room=room;
            if (!network.Send(0,Encode(resume))) { ConnectionLost(); return true; }
            network.Flush();
            resumeSent=true;
            return true;
        }
        if (state==State::Joining && room>=msg.rooms[mountain].size()) { return false; }
        rooms=std::move(msg.rooms);
        if (state!=State::Joining)
        {
            if (state!=State::Lobby) { ClearRoom(); }
            state=State::Lobby;
        }
        return true;
    }
    if (msg.op==Op::Rejected && state==State::Reconnecting)
    {
        /* 服务器重启或留位过期后，不能用新大厅接替旧会话。
        ClearRoom();
        state=State::Lobby;
        error="原房间已失效，请重新选房";
        return true;
        */
        return Fail("原房间已失效");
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
    if (msg.op==Op::Rescues)
    {
        if (state==State::InRoom && msg.mountain==mountain && msg.room==room) { rescues=std::move(msg.rescues); }
        return true;
    }
    if (msg.op==Op::Supplied)
    {
        if (state!=State::InRoom || msg.mountain!=mountain || msg.room!=room) { return true; }
        const auto& event=msg.supply;
        inventory=msg.inventory;
        if (event.action==Supply::Repair || event.action==Supply::Fuel) { huts=msg.huts; }
        if (event.error==SupplyError::None)
        {
            const auto& p=event.point;
            if (event.action==Supply::Drop)
            {
                std::erase_if(drops,[&](const GroundItem& d){ return p.ms-d.ms>=dropLifeMs; });
                drops.push_back(p);
            }
            if (event.action==Supply::Take)
            {
                std::erase_if(drops,[&](const GroundItem& d){ return p.id==d.id; });
            }
        }
        if (msg.self==self && event.action!=Supply::Site)
        {
            supplyPending=false;
            supplies.push_back(event);
        }
        else if (event.action==Supply::Repair && event.error==SupplyError::None)
        {
            // 同伴敲击的木屑在各端生成，不额外同步粒子。
            supplies.push_back(event);
        }
        return true;
    }
    if (msg.op==Op::Fires)
    {
        if (state!=State::InRoom || msg.mountain!=mountain || msg.room!=room) { return true; }
        fires=std::move(msg.fires);
        if (msg.self==self)
        {
            firePending=false;
            inventory=msg.inventory;
            fireUses=msg.fireUses;
            fireError=msg.fireError;
        }
        return true;
    }
    if (msg.op==Op::Summit) { ReceivePeak(msg); return true; }
    if (msg.op==Op::Gesture)
    {
        if (state!=State::InRoom || msg.mountain!=mountain || msg.room!=room) { return true; }
        // 用名单核对本人身份，复用站位的下一位玩家不会继承旧动作。
        for (const auto& m:members)
        {
            if (m.id!=msg.gesture.id || m.slot>=gestures.size()) { continue; }
            gestures[m.slot]=msg.gesture;
            if (m.id==self) { gesturePendingUntil={}; }
            break;
        }
        return true;
    }
    if (msg.op==Op::Whistle)
    {
        // 退房、读图和重连期间不补播。可靠包延迟太久时，声源已失去参考价值。
        if (state!=State::InRoom || msg.mountain!=mountain || msg.room!=room) { return true; }
        if (std::abs(WorldSeconds()-msg.whistle.ms*.001)<2.0) { whistles.push_back(msg.whistle); }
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
    if (state!=State::Joining && state!=State::InRoom && state!=State::Reconnecting) { return false; }
    if (state==State::Reconnecting && !resumeSent) { return false; }
    if (self && ticket!=msg.ticket) { return false; }
    SyncWorld(msg.world);
    // 读图及重连直接使用名单中的现状，玩家进退房更新名单时仍等待本人的操作回执。
    rescues=std::move(msg.rescues);
    fires=std::move(msg.fires);
    inventory=msg.inventory;
    huts=msg.huts;
    drops=std::move(msg.drops);
    if (state!=State::InRoom) { supplyPending=false; }
    fireUses=msg.fireUses;
    if (state!=State::InRoom) { firePending=false; fireError=FireError::None; }
    self=msg.self;
    ticket=msg.ticket;
    dialing=resumeSent=false;
    ++rosterRevision;
    members=std::move(msg.members);
    rooms[mountain][room].players=static_cast<std::uint8_t>(members.size());
    rooms[mountain][room].held=0; // 房内只使用在线名单，离房时由新目录刷新。
    state=State::InRoom;
    return true;
}

void RoomClient::Update()
{
    // 只保留这一轮的样本，加载画面期间也不会积压几秒钟的旧位置。
    movements.clear();
    whistles.clear();
    if (state==State::Offline) { return; }
    if (state==State::Reconnecting)
    {
        UpdateReconnect();
        if (!dialing) { return; }
    }
    // 大量延迟包集中到达时限制单帧处理量，正常 6 人房每帧只需处理数个包。
    // for (int i=0;i<512;++i)
    bool drained=false;
    for (int i=0;i<128;++i)
    {
        auto event=network.Poll();
        if (event.type==Event::None) { drained=true; break; }
        if (event.type==Event::Connected) { continue; }
        if (event.type==Event::Disconnected || event.type==Event::Error)
        {
            // 服务端正常退出会主动通知所有连接，只有未确认原因的断线才尝试续接。
            if (event.intentional) { Fail("服务器已关闭"); return; }
            // 旧版 Fail("与服务器的连接已断开") 会立即清空当前会话。
            ConnectionLost();
            return;
        }
        if (event.realtime || IsMotionPacket(event.bytes))
        {
            // 名单与移动跨通道，迟到的上一房间消息和早于名单的消息均直接忽略。
            if (state!=State::InRoom) { continue; }
#if 0 // 旧版每个包只包含一名玩家。
            Motion pose;
            if (state==State::InRoom && DecodeMotion(event.bytes,pose) && pose.id!=self &&
                std::any_of(members.begin(),members.end(),[&](const Member& m){ return m.id==pose.id; }))
            {
                movements.push_back(pose);
            }
#endif
            MotionBatch poses;
            const auto count=DecodeMotionBatch(event.bytes,self,poses);
            for (std::size_t i=0;i<count;++i)
            {
                const auto& pose=poses[i];
                if (pose.id!=self && std::any_of(members.begin(),members.end(),[&](const Member& m){ return m.id==pose.id; }))
                {
                    movements.push_back(pose);
                }
            }
            continue;
        }
        if (!Receive(event.bytes))
        {
            if (state!=State::Offline) { Fail("服务器数据无效或联机版本不一致"); }
            return;
        }
    }
    if (state==State::InRoom) { PumpPrint(); }
    // 先排空本帧已有消息，再结合 ENet 确认和房间校时判定单向失联。
    // 达到单帧上限时，校时包可能还在队列中，下一帧接着处理。
    if (drained && state==State::InRoom && SyncAge()>4.5) { ConnectionLost(); return; }
    if ((state==State::Connecting || state==State::Selecting || state==State::Joining || state==State::Leaving) &&
        std::chrono::steady_clock::now()>=deadline)
    {
        Fail("服务器响应超时");
    }
}
}
