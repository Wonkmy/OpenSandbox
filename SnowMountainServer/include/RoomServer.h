#pragma once
#include "SnowNet/RoomProtocol.h"
#include <chrono>
#include <filesystem>
#include <map>

namespace snow::net
{
class RoomServer
{
public:
    bool Start(std::uint16_t port,const std::filesystem::path& config);
    bool Update();

private:
    struct Session
    {
        Member player;
        ResumeTicket ticket{};
        std::uint8_t realm=0;
        std::uint8_t mountain=lobby;
        std::uint8_t room=lobby;
        std::chrono::steady_clock::time_point window{};
        bool connected=false;
        unsigned requests=0,updates=0;
    };
    // 旧版 std::array<Session,64> sessions 和按山标脏的 changed 无法覆盖多房间。
    struct HeldSeat
    {
        Member player;
        ResumeTicket ticket;
        std::chrono::steady_clock::time_point expires;
    };
    struct Room
    {
        std::uint8_t capacity=0;
        std::vector<Peer> peers;
        std::vector<HeldSeat> held; // 掉线保留席位，不向失效连接发送任何数据。
        bool changed=false;
        std::chrono::steady_clock::time_point started{};
        RoomWorld world{};
        std::uint32_t nextHazard=13000,lastSync=0;

        std::uint32_t ElapsedMs() const;
    };
    // 旧版全服只有一套 rooms。每个游戏服独占房间实体、席位、时钟和灾害。
    struct Realm
    {
        std::string name;
        std::array<std::vector<Room>,mountainCount> rooms;
        bool refreshLobby=false;
        std::uint32_t nextId=0;
    };
    std::vector<Session> sessions;
    std::map<std::uint8_t,Realm> realms;
    Bytes realmList;
    // std::uint32_t nextId=1; // 全局流水号改为每服独立分配。
    Transport network;

    bool LoadRooms(const std::filesystem::path& config);
    Bytes Occupancy(std::uint8_t id) const;
    void Handle(Peer peer,const Bytes& data,bool realtime);
    void Leave(Peer peer);
    void Remove(Peer peer,bool keepSeat=false);
    bool Resume(Peer peer,const Message& request);
    unsigned consecutiveErrors=0;
    void Publish(std::uint8_t id,Realm& realm);
    void PublishWorlds();
    std::chrono::steady_clock::time_point nextWorldCheck{};
};
}
