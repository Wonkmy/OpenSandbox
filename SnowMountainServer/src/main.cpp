#include "RoomServer.h"
#include <algorithm>
#include <atomic>
#include <csignal>
#include <cstdlib>
#include <cstdio>
#include <memory>
#include <utility>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#include <iphlpapi.h>
#else
#include <arpa/inet.h>
#include <ifaddrs.h>
#endif

// static volatile std::sig_atomic_t stopping=0; // Windows 关闭窗口时回调运行在另一线程。
static std::atomic_bool stopping=false;

#ifdef _WIN32
static std::atomic_bool stopped=false;
static BOOL WINAPI OnConsoleClose(DWORD event)
{
    if (event!=CTRL_CLOSE_EVENT) { return FALSE; }
    stopping=true;
    // 关闭窗口时回调一返回系统就会终止进程。让主线程先通过 Transport 析构通知客户端。
    for (int i=0;i<200 && !stopped;++i) { Sleep(10); }
    return TRUE;
}
#endif

// 从快捷方式、VS 或终端启动时，始终读取服务器程序旁的同一份配置。
static std::filesystem::path ConfigFile(const char* program)
{
    // 旧版按 rooms.ini 的目录寻找另一份环境配置，现在所有启动方式共用一份 JSON。
    constexpr auto filename="servers.json";
#ifdef _WIN32
    std::wstring path(32768,L'\0');
    auto length=GetModuleFileNameW(nullptr,path.data(),static_cast<DWORD>(path.size()));
    if (length && length<path.size())
    {
        path.resize(length);
        return std::filesystem::path(path).parent_path()/filename;
    }
#elif defined(__linux__)
    std::error_code error;
    auto path=std::filesystem::read_symlink("/proc/self/exe",error);
    if (!error) { return path.parent_path()/filename; }
#endif
    return std::filesystem::absolute(program).parent_path()/filename;
}

// 目录可以列出异机游戏服。只在持有对应网卡地址的机器上创建监听和房间。
static std::vector<std::string> LocalAddresses()
{
    std::vector<std::string> result;
#ifdef _WIN32
    ULONG size=0;
    if (GetIpAddrTable(nullptr,&size,FALSE)!=ERROR_INSUFFICIENT_BUFFER) { return result; }
    std::vector<unsigned char> buffer(size);
    auto table=reinterpret_cast<MIB_IPADDRTABLE*>(buffer.data());
    if (GetIpAddrTable(table,&size,FALSE)!=NO_ERROR) { return result; }
    for (DWORD i=0;i<table->dwNumEntries;++i)
    {
        auto bytes=reinterpret_cast<const unsigned char*>(&table->table[i].dwAddr);
        char ip[16];
        std::snprintf(ip,sizeof(ip),"%d.%d.%d.%d",bytes[0],bytes[1],bytes[2],bytes[3]);
        result.emplace_back(ip);
    }
#else
    ifaddrs* interfaces=nullptr;
    if (getifaddrs(&interfaces)!=0) { return result; }
    for (auto* p=interfaces;p;p=p->ifa_next)
    {
        if (!p->ifa_addr || p->ifa_addr->sa_family!=AF_INET) { continue; }
        const auto* address=reinterpret_cast<const sockaddr_in*>(p->ifa_addr);
        char ip[INET_ADDRSTRLEN];
        if (inet_ntop(AF_INET,&address->sin_addr,ip,sizeof(ip))) { result.emplace_back(ip); }
    }
    freeifaddrs(interfaces);
#endif
    return result;
}

int main(int argc,char** argv)
{
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    using namespace snow::net;
    bool gameOnly=argc==3 && std::string_view(argv[1])=="--game" && ValidEnvironmentKey(argv[2]);
    // 云主机的公网地址可能由 NAT 映射。单区域部署时同时监听目录和游戏，仍公布配置中的公网 IP。
    bool cloud=argc==3 && std::string_view(argv[1])=="--cloud" && ValidEnvironmentKey(argv[2]);
    // if (argc!=1 && !gameOnly) // 旧版只能启动独立游戏节点。
    if (argc!=1 && !gameOnly && !cloud)
    {
        std::fprintf(stderr,"用法：SnowMountainServer [--game 环境标识 | --cloud 环境标识]，游戏端口固定 UDP %u。\n",unsigned(gamePort));
        return 1;
    }
#if 0 // 旧版命令行允许覆盖端口。各环境改按 IP 区分，不能再修改端口。
    // auto port=argc>1?ParsePort(argv[1]):defaultPort; // 旧版只启动一个环境，保留单环境端口覆盖。
    auto overridePort=argc>1?ParsePort(argv[1]):0;
    if (argc>2 || (argc>1 && (!overridePort || overridePort==directoryPort)))
    {
        std::fprintf(stderr,"用法：SnowMountainServer [UDP端口 1-65535]\n");
        return 1;
    }
    // RoomServer server; // 每个开启的环境独占一个实例，连同游戏服、房间和重连席位一起隔离。
#endif
    auto config=ConfigFile(argv[0]);
    auto path=config.u8string();
    std::printf("联机配置：%s\n",reinterpret_cast<const char*>(path.c_str()));
    std::vector<EnvironmentConfig> entries;
    int outboundMbps=3;
    if (!LoadServerConfig(config,entries,outboundMbps)) { return 1; }
    const bool singleNode=gameOnly || cloud;
    if (singleNode)
    {
        // 独立节点只托管指定环境，不能凭一个不存在的标识启动默认房间。
        std::erase_if(entries,[&](const auto& entry){ return entry.info.key!=argv[2]; });
        // 原先仅检查 IP。指定 --game 也不能绕过配置中的停服状态。
        if (entries.empty() || !entries.front().info.Enabled())
        {
            std::fprintf(stderr,"servers.json 中环境 %s 不存在、未开启或不可用。\n",argv[2]);
            return 1;
        }
    }
    Transport directory;
    Message list{Op::Environments};
    // 目录公开环境状态和可连接的地址。游戏服列表和房间规格由对应环境单独下发。
    for (const auto& entry:entries) { list.environments.push_back(entry.info); }
    if (!gameOnly)
    {
        // if (!LoadEnvironments(serverConfig,list.environments)) { return 1; } // 旧版单独读取环境列表。
        // 默认仅本机联调时，目录也只绑定回环网卡。
        bool localOnly=std::all_of(list.environments.begin(),list.environments.end(),[](const auto& info)
        {
            return info.ip.empty() || info.ip.starts_with("127.");
        });
        if (!directory.Listen(directoryPort,256,localOnly?"127.0.0.1":nullptr))
        {
            std::fprintf(stderr,"无法监听目录 UDP %u，请检查是否重复启动。\n",unsigned(directoryPort));
            return 1;
        }
    }
    // else { list.environments.push_back({argv[2],argv[2],"0.0.0.0"}); } // 旧节点用命令行临时构造环境。
#if 0 // 旧版按端口依次起服，无法让其他主机承载相同端口的不同环境。
    std::vector<EnvironmentConfig> entries;
    if (!LoadEnvironments(serverConfig,entries)) { return 1; }
    if (overridePort)
    {
        if (std::count_if(entries.begin(),entries.end(),[](const auto& e){ return e.enabled; })!=1)
        {
            std::fprintf(stderr,"命令行覆盖端口只适用于恰好开启一个环境的情况，请改用 servers.ini。\n");
            return 1;
        }
        for (auto& e:entries) { if (e.enabled) { e.info.port=overridePort; } }
    }
    Transport directory;
    if (!directory.Listen(directoryPort,256))
    {
        std::fprintf(stderr,"无法监听目录 UDP %u，请检查是否重复启动。\n",unsigned(directoryPort));
        return 1;
    }
    std::vector<std::unique_ptr<RoomServer>> servers(entries.size());
    std::size_t opened=0;
    // 先占用所有指定端口，再让系统分配动态端口。目录按原配置顺序展示。
    for (bool automatic:{false,true})
    {
        for (std::size_t i=0;i<entries.size();++i)
        {
            auto& entry=entries[i];
            auto& info=entry.info;
            if (!entry.enabled || (info.port==0)!=automatic) { continue; }
            std::printf("\n[%s] %s\n",info.key.c_str(),info.name.c_str());
            auto server=std::make_unique<RoomServer>();
            // if (!server.Start(port,config)) { return 1; } // 单个环境监听失败不能对外公布未绑定的端口。
            if (!server->Start(info.port,config,info.key))
            {
                std::fprintf(stderr,"%s 启动失败，目录中标为未开放。\n",info.name.c_str());
                info.port=0;
                entry.enabled=false;
                continue;
            }
            info.port=server->Port();
            servers[i]=std::move(server);
            ++opened;
            std::printf("%s 已监听 UDP %u\n",info.name.c_str(),unsigned(info.port));
        }
    }
    Message list{Op::Environments};
    for (const auto& entry:entries) { list.environments.push_back(entry.info); }
    auto catalog=Encode(list);
    if (catalog.empty()) { std::fprintf(stderr,"环境目录无效或超过 16 KiB。\n"); return 1; }
#endif
    auto local=LocalAddresses();
    std::vector<std::unique_ptr<RoomServer>> servers(list.environments.size());
    for (std::size_t i=0;i<servers.size();++i)
    {
        auto& info=list.environments[i];
        // if (info.ip.empty()) { continue; } // 旧版需要清空 IP 才能停服。
        if (!info.Enabled())
        {
            std::printf("\n[%s] %s  %s，跳过游戏监听。\n",info.key.c_str(),info.name.c_str(),
                        info.status==EnvironmentStatus::Closed?"未开启":"不可用");
            continue;
        }
        std::printf("\n[%s] %s  %s  %s:%u\n",info.key.c_str(),info.name.c_str(),
                    info.status==EnvironmentStatus::Busy?"忙碌":"开启",info.ip.c_str(),unsigned(gamePort));
        if (!singleNode && !info.ip.starts_with("127.") && std::find(local.begin(),local.end(),info.ip)==local.end())
        {
            std::printf("远端环境，仅加入目录。\n");
            continue;
        }
        auto server=std::make_unique<RoomServer>();
        // 旧版 Start(config,info.key,...) 会让所有本机环境复用同一份游戏服清单。
        if (!server->Start(entries[i],singleNode?nullptr:info.ip.c_str()))
        {
            if (singleNode) { return 1; }
            std::fprintf(stderr,"%s 启动失败，目录中标为不可用。\n",info.name.c_str());
            info.status=EnvironmentStatus::Unavailable;
            info.ip.clear();
            continue;
        }
        servers[i]=std::move(server);
        std::printf("游戏服务已启动。\n");
    }
    Bytes catalog;
    if (!gameOnly)
    {
        catalog=Encode(list);
        if (catalog.empty()) { std::fprintf(stderr,"环境目录无效或超过 16 KiB。\n"); return 1; }
        std::printf("目录已监听 UDP %u\n",unsigned(directoryPort));
    }
#ifdef _WIN32
    // main 返回时，局部的 RoomServer 已在退出回调之前释放。
    std::atexit([]{ stopped=true; });
    SetConsoleCtrlHandler(OnConsoleClose,TRUE);
#endif
    std::signal(SIGINT,[](int){ stopping=1; });
    std::signal(SIGTERM,[](int){ stopping=1; });
    std::printf("\n雪境之巅 | 游戏 UDP %u | Ctrl+C 停止\n",unsigned(gamePort));
    // 各环境共用本进程的出口。按整机预算预留 20% 给校时、可靠消息和重传。
    std::printf("进程出口预算 %d Mbps，包含目录及本进程的所有游戏服。\n",outboundMbps);
    auto sampled=std::chrono::steady_clock::now();
    double share=.80,peak=0;
    unsigned samples=0;
    while (!stopping)
    {
        const auto now=std::chrono::steady_clock::now();
        const auto seconds=std::chrono::duration<double>(now-sampled).count();
        if (seconds>=1.)
        {
            sampled=now;
            unsigned connections=0,playing=0;
            auto bytes=directory.TakeOutboundBytes();
            for (auto& server:servers) { if (server) { bytes+=server->CollectTraffic(connections,playing); } }
            const double mbps=bytes*8.0/seconds/1e6;
            // 可靠事件突增时只降低姿态频率，负载回落后逐步恢复，避免频繁切换。
            if (mbps>outboundMbps*.90) { share-=.08; }
            else if (mbps<outboundMbps*.80) { share+=.02; }
            share=std::clamp(share,.50,.80);
            const double perPlayer=outboundMbps*125000.*share/(playing?playing:1);
            const auto budget=static_cast<unsigned>(std::clamp(perPlayer,300.,2000.));
            // 峰顶照片占用空余出口，同一进程所有环境按正在分发的房间数平分。
            unsigned sharing=0;
            for (auto& server:servers) { if (server) { sharing+=server->SharingRooms(); } }
            double fraction=playing<60?.55:(playing<160?.28:.12);
            unsigned photoRate=unsigned(outboundMbps*125000.*fraction/(sharing?sharing:1));
            for (auto& server:servers)
            {
                if (!server) { continue; }
                server->SetMotionBudget(budget);
                server->SetPhotoBudget(photoRate);
            }
            if (mbps>peak) { peak=mbps; }
            if (++samples==10)
            {
                if (connections || peak>0)
                {
                    std::printf("[网络] 连接 %u  房内 %u  出口 %.2f Mbps  近 10 秒峰值 %.2f Mbps  移动预算 %u B/s/人\n",
                                connections,playing,mbps,peak,budget);
                }
                samples=0;
                peak=0;
            }
        }
        if (gameOnly)
        {
            if (!servers.front()->Update(4)) { return 1; }
            continue;
        }
        // 目录只下发一次公开列表，不接受选服、入房或移动消息。
        for (int i=0;i<64;++i)
        {
            auto event=directory.Poll(i==0?4:0);
            if (event.type==Event::None || event.type==Event::Error) { break; }
            if (event.type==Event::Connected)
            {
                if (!directory.Send(event.peer,catalog)) { directory.Drop(event.peer); }
            }
            else if (event.type==Event::Received) { directory.Drop(event.peer); }
        }
        directory.Flush();
        for (std::size_t i=0;i<servers.size();++i)
        {
            if (servers[i] && !servers[i]->Update() && !stopping)
            {
                // 原先网络持续异常直接 return 1。现在只关闭出错的环境，其他环境继续服务。
                auto& info=list.environments[i];
                std::fprintf(stderr,"%s 网络服务异常，已停止该环境。\n",info.name.c_str());
                servers[i].reset();
                info.status=EnvironmentStatus::Unavailable;
                info.ip.clear();
                catalog=Encode(list);
            }
        }
    }
    return 0;
}
