#pragma once
#include "SnowNet/RoomProtocol.h"
#include <chrono>
#include <filesystem>
#include <map>

namespace snow::net
{
// 启动时把配置展开成每座山各房间的人数上限，服务端运行期间不再读取文件。
struct RealmConfig
{
    std::uint8_t id=0;
    std::string name;
    std::array<std::vector<std::uint8_t>,mountainCount> capacities;
};

struct EnvironmentConfig
{
    EnvironmentInfo info;
    std::vector<RealmConfig> realms;
};

bool LoadServerConfig(const std::filesystem::path& file,std::vector<EnvironmentConfig>& entries,int& outboundMbps);

class RoomServer
{
public:
    bool Start(const EnvironmentConfig& config,const char* bindIp);
    bool Update(std::uint32_t waitMs=0);
    std::uint64_t CollectTraffic(unsigned& connections,unsigned& playing);
    void SetMotionBudget(unsigned bytesPerSecond) { motionBudget=bytesPerSecond; }
    unsigned SharingRooms() const { return sharingRooms; }
    void SetPhotoBudget(unsigned rate) { photoRate=rate; }

private:
    struct Delivery
    {
        std::uint32_t revision=0;
        MotionRange range=MotionRange::Near;
        std::chrono::steady_clock::time_point due{};
    };
    struct MotionState
    {
        Motion latest;
        std::uint32_t revision=0,actionRevision=0;
        std::size_t actionBytes=0;
        std::chrono::steady_clock::time_point received{},nextBatch{};
        std::array<Delivery,maxRoomPlayers> sent{}; // 按接收者各自的同房站位记录。
    };
    struct Session
    {
        Member player;
        MotionState motion;
        Rescue rescue;
        ResumeTicket ticket{};
        std::uint8_t realm=0;
        std::uint8_t mountain=lobby;
        std::uint8_t room=lobby;
        std::chrono::steady_clock::time_point window{};
        std::chrono::steady_clock::time_point nextWhistle{};
        std::chrono::steady_clock::time_point nextGesture{};
        std::uint32_t fireUses=0;
        std::chrono::steady_clock::time_point nextFire{};
        Inventory inventory{};
        Inventory retryKit{};
        std::chrono::steady_clock::time_point nextSupply{};
        bool connected=false;
        bool resumed=false;
        unsigned requests=0,updates=0,photoParts=0;
    };
    // 旧版 std::array<Session,64> sessions 和按山标脏的 changed 无法覆盖多房间。
    struct HeldSeat
    {
        Member player;
        ResumeTicket ticket;
        std::chrono::steady_clock::time_point expires;
        Rescue rescue;
        std::chrono::steady_clock::time_point nextWhistle{};
        std::uint32_t fireUses=0;
        std::chrono::steady_clock::time_point nextGesture{};
        Inventory inventory{};
        Inventory retryKit{};
    };
    struct SummitPhoto
    {
        PeakEvent state;
        std::array<std::uint32_t,maxRoomPlayers> participants{};
        std::array<unsigned,maxRoomPlayers> offsets{};
        unsigned requests=0,ready=0,saved=0,failed=0,total=0,credit=0,nextSlot=0;
        Bytes image;
    };
    struct Room
    {
        std::uint8_t capacity=0;
        std::vector<Peer> peers;
        std::vector<HeldSeat> held; // 掉线保留席位，不向失效连接发送任何数据。
        bool changed=false;
        unsigned pendingActions=0; // 需要优先可靠广播的站位，每人一位。
        std::chrono::steady_clock::time_point nextAction{};
        std::chrono::steady_clock::time_point started{};
        RoomWorld world{};
        SummitPhoto photo;
        std::vector<Campfire> fires;
        std::uint32_t nextFireId=1;
        Shelters huts{};
        std::vector<ShelterSite> sites;
        bool allReached=false,moveHuts=false;
        std::uint32_t checkHutsMs=0;
        std::vector<GroundItem> drops;
        std::uint32_t nextDropId=1;
        std::uint32_t nextHazard=13000,lastSync=0;

        std::uint32_t ElapsedMs() const;
    };
    // 旧版全服只有一套 rooms。每个游戏服独占房间实体、席位、时钟和灾害。
    struct Realm
    {
        std::string name;
        std::array<std::vector<Room>,mountainCount> rooms;
        bool refreshLobby=false;
        bool lobbyPending=false;
        std::chrono::steady_clock::time_point nextLobby{};
        std::uint32_t nextId=0;
    };
    std::vector<Session> sessions;
    std::map<std::uint8_t,Realm> realms;
    Bytes realmList;
    // std::uint32_t nextId=1; // 全局流水号改为每服独立分配。
    Transport network;
    unsigned nextPhotoId=0,photoRate=64000,sharingRooms=0;
    void PeakMessage(Room& room,PeakEvent event,Peer only=maxConnections);
    void HandlePeak(Peer peer,const Message& msg);
    void TickPeak(Room& room,std::uint32_t ms);
    void ClosePhoto(Room& room,bool success);
    void PeakLeave(Room& room,const Member& player,bool temporary);
    unsigned motionBudget=1000; // 每名接收者每秒的移动包字节数，启动后按总出口调整。

    // bool LoadRooms(const std::filesystem::path& config); // 原来每个环境重复读取同一份房间配置。
    Bytes Occupancy(std::uint8_t id) const;
    void Handle(Peer peer,const Bytes& data,bool realtime);
    void TendFire(Peer peer,const Campfire& target);
    void HandleSupply(Peer peer,SupplyEvent event);
    void PlaceShelters(Realm& realm,Room& room);
    void UpdateShelters(Realm& realm,Room& room,std::uint32_t ms);
    void AssistPlayer(Peer peer,const Message& request);
    void CancelHelp(Room& room,std::uint32_t helper);
    bool CanHelp(const Session& helper,const Rescue& r,std::uint32_t ms) const;
    void UpdateRescues(Room& room,bool publish=false);
    void Leave(Peer peer,bool temporary=false);
    void Remove(Peer peer,bool keepSeat=false);
    bool Resume(Peer peer,const Message& request);
    unsigned consecutiveErrors=0;
    std::chrono::steady_clock::time_point retryAfter{};
    void Publish(std::uint8_t id,Realm& realm);
    void PublishMotions();
    std::chrono::steady_clock::time_point nextMotionCheck{};
    void PublishWorlds();
    std::chrono::steady_clock::time_point nextWorldCheck{};
};
}
