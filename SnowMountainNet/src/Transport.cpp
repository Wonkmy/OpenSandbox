#include "SnowNet/Transport.h"
#include <charconv>
#define NOMINMAX
#include <enet/enet.h>

namespace snow::net
{
static_assert(maxConnections==ENET_PROTOCOL_MAXIMUM_PEER_ID);
static constexpr enet_uint32 voluntaryExit=1; // 超时事件的 data 为 0。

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

bool Transport::Open(std::uint16_t listenPort,std::size_t capacity,const char* bindIp)
{
    Close();
    if (enet_initialize()!=0) { return false; }
    ENetAddress address{ENET_HOST_ANY,listenPort};
    if (bindIp && enet_address_set_host_ip(&address,bindIp)!=0)
    {
        enet_deinitialize();
        return false;
    }
    // 原来只开一个可靠通道。通道 1 单独传有序、无需重发的移动数据。
    // 旧版 listening?&address:nullptr 允许服务端绑定动态端口。现在只有客户端传入 0。
    // 第三个通道仅传合影，丢失照片分片时不阻塞救援与房间消息。
    // host=enet_host_create(listenPort?&address:nullptr,capacity,2,0,0);
    host=enet_host_create(listenPort?&address:nullptr,capacity,3,0,0);
    if (!host)
    {
        enet_deinitialize();
        return false;
    }
    // 名单、游戏服列表和环境目录均限制在 16 KiB 内。
    // host->maximumPacketSize=512;
    // host->maximumWaitingData=16*1024;
    host->maximumPacketSize=16*1024;
    host->maximumWaitingData=64*1024;
    return true;
}

bool Transport::Listen(std::uint16_t port,std::size_t capacity,const char* bindIp)
{
    // return port && capacity && Open(port,capacity); // 原先要求指定固定端口。
    return port && capacity && Open(port,capacity,bindIp) && ListeningPort()==port;
}

std::uint16_t Transport::ListeningPort() const
{
    return host?host->address.port:0;
}

bool Transport::Connect(const char* ip,std::uint16_t port)
{
    if (!ip || !port || !Open(0,1)) { return false; }
    ENetAddress address{ENET_HOST_ANY,port};
    // 第一阶段使用 IPv4 地址，避免同步 DNS 查询阻塞后续的游戏主循环。
    if (enet_address_set_host_ip(&address,ip)!=0 || !enet_host_connect(host,&address,3,0))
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
        result.intentional=event.data==voluntaryExit;
        break;
    default: break;
    }
    return result;
}

bool Transport::Send(Peer peer,const Bytes& bytes,bool realtime,bool photo)
{
    if (!host || peer>=host->peerCount || bytes.empty() || bytes.size()>host->maximumPacketSize) { return false; }
    auto packet=enet_packet_create(bytes.data(),bytes.size(),realtime?0:ENET_PACKET_FLAG_RELIABLE);
    if (!packet) { return false; }
    // 只有投递成功后，数据包的所有权才交给 ENet。
    if (enet_peer_send(&host->peers[peer],photo?2:(realtime?1:0),packet)!=0)
    {
        enet_packet_destroy(packet);
        return false;
    }
    return true;
}

#if 0 // v13 接收者各有距离档和带宽预算，不能再共用同一个裸移动包。
// 同房接收者共享 ENet 的引用计数包，六人房每份移动样本只复制一次。
void Transport::RelayMotion(const std::vector<Peer>& recipients,Peer sender,const Bytes& bytes)
{
    if (!host || recipients.size()<2 || bytes.empty() || bytes.size()>host->maximumPacketSize) { return; }
    auto* packet=enet_packet_create(bytes.data(),bytes.size(),0);
    if (!packet) { return; }
    for (Peer other:recipients)
    {
        if (other!=sender && other<host->peerCount) { enet_peer_send(&host->peers[other],1,packet); }
    }
    if (!packet->referenceCount) { enet_packet_destroy(packet); }
}
#endif

std::uint32_t Transport::RoundTripMs() const
{
    // 只有客户端调用。尚未收到确认包时不用 ENet 的默认延时。
    if (!host || !host->peerCount || !host->peers[0].lastReceiveTime) { return 0; }
    return host->peers[0].roundTripTime;
}

std::uint32_t Transport::AckAgeMs() const
{
    // 客户端使用 ENet 已有的可靠确认和空闲 ping，不为检测断线额外发包。
    if (!host || !host->peerCount || !host->peers[0].lastReceiveTime) { return UINT32_MAX; }
    return enet_time_get()-host->peers[0].lastReceiveTime;
}

std::uint64_t Transport::TakeOutboundBytes()
{
    if (!host) { return 0; }
    // ENet 统计已发送的 UDP 载荷（含确认、心跳和重传），每包补上 IPv4 和 UDP 头。
    const auto bytes=host->totalSentData+std::uint64_t(host->totalSentPackets)*28;
    host->totalSentData=host->totalSentPackets=0;
    return bytes;
}

void Transport::Flush()
{
    if (host) { enet_host_flush(host); }
}

void Transport::Drop(Peer peer)
{
    if (host && peer<host->peerCount) { enet_peer_disconnect_now(&host->peers[peer],0); }
}

void Transport::Close(bool keepSeat)
{
    if (!host) { return; }
    for (std::size_t i=0;i<host->peerCount;++i)
    {
        // 旧版 Drop 一律发送 0，无法区分主动关游戏和网络异常。
        if (host->peers[i].state==ENET_PEER_STATE_CONNECTED)
        {
            enet_peer_disconnect_now(&host->peers[i],keepSeat?0:voluntaryExit);
        }
    }
    enet_host_destroy(host);
    host=nullptr;
    enet_deinitialize();
}
}
