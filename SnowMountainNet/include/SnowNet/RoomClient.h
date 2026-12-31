#pragma once
#include "RoomProtocol.h"
#include <chrono>

namespace snow::net
{
enum class State { Offline, Connecting, RealmList, Selecting, Lobby, Joining, InRoom, Leaving, Reconnecting };

// 游戏和命令行共用。每帧调用 Update，不等待服务器回包。
class RoomClient
{
public:
    bool Connect(const char* ip,std::string_view environment={});
    const std::vector<RealmInfo>& Realms() const { return realms; }
    std::uint8_t RealmId() const { return realm; }
    bool SelectRealm(std::uint8_t id);
    bool Join(int mountain,int room,std::string_view nickname,const Appearance& look={},const int* pack=nullptr);
    // 兼容只指定山脉的旧调用，默认加入该山的 01 号房。
    bool Join(int mountain,std::string_view nickname) { return Join(mountain,0,nickname); }
    bool Leave();
    void SendMotion(Motion pose,bool important=false);
    const std::vector<Motion>& Movements() const { return movements; }
    bool SendWhistle(float x,float y,float z);
    bool SendGesture(Gesture kind);
    const GestureEvent* GestureOf(std::uint32_t id) const;
    void ClearGestures() { gestures={}; gesturePendingUntil={}; }
    bool SendPeak(Peak action,std::uint32_t value=0);
    const PeakEvent& PeakState() const { return peak; }
    const std::vector<Member>& PhotoGroup() const { return photoGroup; }
    bool PrintSaved() const { return savedToken && savedToken==peak.token; }
    std::vector<std::string> TakePeakNotices();
    void UploadPrint(Bytes image);
    Bytes TakePrint();
    bool SendAssist(Assist action,std::uint32_t id);
    const std::vector<Rescue>& Rescues() const { return rescues; }
    const Rescue* RescueOf(std::uint32_t id) const;
    const std::vector<Whistle>& Whistles() const { return whistles; }
    bool TendFire(const Campfire& target);
    const std::vector<Campfire>& Fires() const { return fires; }
    std::uint32_t FireUses() const { return fireUses; }
    FireError TakeFireError();
    bool SendSupply(Supply action,GroundItem point={});
    const Inventory& Items() const { return inventory; }
    const Shelters& Huts() const { return huts; }
    void SendSites(const std::vector<ShelterSite>& sites);
    const std::vector<GroundItem>& Drops() const { return drops; }
    std::vector<SupplyEvent> TakeSupplies();
    const RoomWorld& World() const { return world; }
    double WorldSeconds() const;
    void Update();
    void Disconnect();
    void RetryNow();
    int SecondsLeft() const;
    int Attempts() const { return attempts; }
    bool WaitingToRetry() const { return state==State::Reconnecting && !dialing; }
    std::uint32_t PingMs() const { return network.RoundTripMs(); }
    double SyncAge() const;
    unsigned RosterRevision() const { return rosterRevision; }

    State Status() const { return state; }
    Counts Population() const;
    const RoomDirectory& Rooms() const { return rooms; }
    const std::vector<Member>& Players() const { return members; }
    std::uint32_t Self() const { return self; }
    std::uint8_t Mountain() const { return mountain; }
    std::uint8_t Room() const { return room; }
    const std::string& Error() const { return error; }

private:
    Transport network;
    State state=State::Offline;
    // Counts counts{}; // 总人数从房间列表求和，避免维护两份状态。
    std::vector<RealmInfo> realms;
    std::uint8_t realm=0;
    RoomDirectory rooms;
    std::uint8_t mountain=lobby;
    std::uint8_t room=lobby;
    std::uint32_t self=0;
    std::vector<Member> members;
    std::vector<Motion> movements;
    std::vector<Whistle> whistles;
    std::array<GestureEvent,maxRoomPlayers> gestures{};
    std::chrono::steady_clock::time_point gesturePendingUntil{};
    PeakEvent peak;
    std::vector<Member> photoGroup;
    unsigned savedToken=0;
    std::chrono::steady_clock::time_point nextRequest{};
    std::vector<std::string> peakNotices;
    Bytes print;
    std::size_t uploaded=0;
    unsigned printSize=0;
    std::chrono::steady_clock::time_point nextPart{};
    void PumpPrint();
    void ReceivePeak(const Message& msg);
    std::vector<Rescue> rescues;
    std::vector<Campfire> fires;
    std::uint32_t fireUses=0;
    FireError fireError=FireError::None;
    bool firePending=false;
    Inventory inventory{};
    Shelters huts{};
    std::vector<GroundItem> drops;
    std::vector<SupplyEvent> supplies;
    bool supplyPending=false;
    std::chrono::steady_clock::time_point nextSupply{};
    std::chrono::steady_clock::time_point nextFire{};
    std::string error;
    std::string serverIp;
    std::string environmentKey;
    // std::uint16_t serverPort=0; // 首次连接与断线重连都固定使用 gamePort。
    ResumeTicket ticket{};
    unsigned rosterRevision=0;
    int attempts=0;
    bool dialing=false,resumeSent=false;
    std::chrono::steady_clock::time_point retryAt{},attemptEnd{};
    void ClearRoom();
    void ConnectionLost();
    void UpdateReconnect();
    std::chrono::steady_clock::time_point deadline{},clockAnchor{};
    RoomWorld world{};
    double anchorSeconds=0,correction=0;
    void SyncWorld(const RoomWorld& sample);

    void WaitForReply(State pending);
    bool Receive(const Bytes& bytes);
    bool Fail(const char* reason);
};
}
