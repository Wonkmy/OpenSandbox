#pragma once
#include "RoomProtocol.h"
#include <chrono>

namespace snow::net
{
enum class State { Offline, Connecting, Lobby, Joining, InRoom, Leaving };

// 供命令行和后续的游戏菜单共用。每帧调用 Update，不等待服务器回包。
class RoomClient
{
public:
    bool Connect(const char* ip,std::uint16_t port=defaultPort);
    bool Join(int room,std::string_view nickname);
    bool Leave();
    void Update();
    void Disconnect();

    State Status() const { return state; }
    const Counts& Population() const { return counts; }
    const std::vector<Member>& Players() const { return members; }
    std::uint32_t Self() const { return self; }
    std::uint8_t Room() const { return room; }
    const std::string& Error() const { return error; }

private:
    Transport network;
    State state=State::Offline;
    Counts counts{};
    std::uint8_t room=lobby;
    std::uint32_t self=0;
    std::vector<Member> members;
    std::string error;
    std::chrono::steady_clock::time_point deadline{};

    void WaitForReply(State pending);
    bool Receive(const Bytes& bytes);
    bool Fail(const char* reason);
};
}
