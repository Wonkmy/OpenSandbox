#include "SnowNet/Transport.h"
#include <charconv>
#define NOMINMAX
#include <enet/enet.h>

namespace snow::net
{
static_assert(maxConnections==ENET_PROTOCOL_MAXIMUM_PEER_ID);

std::uint16_t ParsePort(std::string_view text)
{
    if (text.empty()) { return 0; }
    std::uint16_t value=0;
    auto end=text.data()+text.size();
    auto parsed=std::from_chars(text.data(),end,value);
    return parsed.ec==std::errc{} && parsed.ptr==end?value:0;
}

Transport::~Transport()
{
    Close();
}

bool Transport::Open(std::uint16_t listenPort,std::size_t capacity)
{
    Close();
    if (enet_initialize()!=0) { return false; }
    ENetAddress address{ENET_HOST_ANY,listenPort};
    // 原来只开一个可靠通道。通道 1 单独传有序、无需重发的移动数据。
    host=enet_host_create(listenPort?&address:nullptr,capacity,2,0,0);
    if (!host)
    {
        enet_deinitialize();
        return false;
    }
    // v5 名单上限 27 + 255 * (4 + 1 + 8 + 1 + 48) 字节，仍在 16 KiB 内。
    // host->maximumPacketSize=512;
    // host->maximumWaitingData=16*1024;
    host->maximumPacketSize=16*1024;
    host->maximumWaitingData=64*1024;
    return true;
}

bool Transport::Listen(std::uint16_t port,std::size_t capacity)
{
    return port && capacity && Open(port,capacity);
}

bool Transport::Connect(const char* ip,std::uint16_t port)
{
    if (!ip || !port || !Open(0,1)) { return false; }
    ENetAddress address{ENET_HOST_ANY,port};
    // 第一阶段使用 IPv4 地址，避免同步 DNS 查询阻塞后续的游戏主循环。
    if (enet_address_set_host_ip(&address,ip)!=0 || !enet_host_connect(host,&address,2,0))
    {
        Close();
        return false;
    }
    Flush();
    return true;
}

Event Transport::Poll(std::uint32_t waitMs)
{
    Event result;
    if (!host) { return result; }
    ENetEvent event{};
    int count=enet_host_service(host,&event,waitMs);
    if (count<0) { result.type=Event::Error; return result; }
    if (!count) { return result; }
    result.peer=event.peer->incomingPeerID;
    switch (event.type)
    {
    case ENET_EVENT_TYPE_CONNECT:
        enet_peer_ping_interval(event.peer,1000);
        enet_peer_timeout(event.peer,8,4000,9000);
        result.type=Event::Connected;
        break;
    case ENET_EVENT_TYPE_RECEIVE:
        result.type=Event::Received;
        result.realtime=event.channelID==1;
        if (event.packet->dataLength)
        {
            result.bytes.assign(event.packet->data,event.packet->data+event.packet->dataLength);
        }
        enet_packet_destroy(event.packet);
        break;
    case ENET_EVENT_TYPE_DISCONNECT:
        result.type=Event::Disconnected;
        break;
    default: break;
    }
    return result;
}

bool Transport::Send(Peer peer,const Bytes& bytes,bool realtime)
{
    if (!host || peer>=host->peerCount || bytes.empty() || bytes.size()>host->maximumPacketSize) { return false; }
    auto packet=enet_packet_create(bytes.data(),bytes.size(),realtime?0:ENET_PACKET_FLAG_RELIABLE);
    if (!packet) { return false; }
    // 只有投递成功后，数据包的所有权才交给 ENet。
    if (enet_peer_send(&host->peers[peer],realtime?1:0,packet)!=0)
    {
        enet_packet_destroy(packet);
        return false;
    }
    return true;
}

std::uint32_t Transport::RoundTripMs() const
{
    // 只有客户端调用。尚未收到确认包时不用 ENet 的默认延时。
    if (!host || !host->peerCount || !host->peers[0].lastReceiveTime) { return 0; }
    return host->peers[0].roundTripTime;
}

void Transport::Flush()
{
    if (host) { enet_host_flush(host); }
}

void Transport::Drop(Peer peer)
{
    if (host && peer<host->peerCount) { enet_peer_disconnect_now(&host->peers[peer],0); }
}

void Transport::Close()
{
    if (!host) { return; }
    for (std::size_t i=0;i<host->peerCount;++i)
    {
        if (host->peers[i].state==ENET_PEER_STATE_CONNECTED) { Drop(static_cast<Peer>(i)); }
    }
    enet_host_destroy(host);
    host=nullptr;
    enet_deinitialize();
}
}
