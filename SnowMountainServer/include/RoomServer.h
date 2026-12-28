#pragma once
#include "SnowNet/RoomProtocol.h"
#include <chrono>

namespace snow::net
{
class RoomServer
{
public:
    bool Start(std::uint16_t port);
    bool Update();

private:
    // 除了山内最多 30 人，还允许玩家停留在选山页面，不占用攀登名额。
    struct Session
    {
        Member player;
        std::uint8_t room=lobby;
        std::chrono::steady_clock::time_point window{};
        unsigned requests=0;
    };
    std::array<Session,64> sessions{};
    std::array<bool,roomCount> changed{};
    bool refreshLobby=false;
    std::uint32_t nextId=1;
    Transport network;

    Counts Occupancy() const;
    void Handle(Peer peer,const Bytes& data);
    void Leave(Peer peer);
    void Remove(Peer peer);
    void Publish();
};
}
