#pragma once
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

struct _ENetHost;

namespace snow::net
{
using Bytes=std::vector<std::uint8_t>;
using Peer=std::uint16_t;
// ENet 单个主机最多管理 4095 个连接。
inline constexpr std::size_t maxConnections=4095;
std::uint16_t ParsePort(std::string_view text);

struct Event
{
    enum Type { None, Connected, Received, Disconnected, Error } type=None;
    Peer peer=0;
    bool realtime=false,intentional=false;
    Bytes bytes;
};

// 单线程轮询。对外只暴露连接槽号，避免 ENet 和 Windows 头文件进入游戏渲染模块。
class Transport
{
public:
    Transport()=default;
    ~Transport();
    Transport(const Transport&)=delete;
    Transport& operator=(const Transport&)=delete;

    bool Listen(std::uint16_t port,std::size_t capacity,const char* bindIp=nullptr);
    std::uint16_t ListeningPort() const;
    bool Connect(const char* ip,std::uint16_t port);
    Event Poll(std::uint32_t waitMs=0);
    bool Send(Peer peer,const Bytes& bytes,bool realtime=false,bool photo=false);
    // void RelayMotion(const std::vector<Peer>& recipients,Peer sender,const Bytes& bytes); // v13 改为按接收者合包。
    std::uint32_t RoundTripMs() const;
    std::uint32_t AckAgeMs() const;
    std::uint64_t TakeOutboundBytes();
    void Flush();
    void Drop(Peer peer);
    void Close(bool keepSeat=false);

private:
    _ENetHost* host=nullptr;
    bool Open(std::uint16_t listenPort,std::size_t capacity,const char* bindIp=nullptr);
};
}
