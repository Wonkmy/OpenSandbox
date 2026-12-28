#include "SnowNet/RoomClient.h"
#include <csignal>
#include <cstdio>
#include <thread>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

// 独立的手动联机入口。正式游戏直接复用 RoomClient，不依赖这个工具。
using namespace snow::net;
static volatile std::sig_atomic_t stopping=0;

static int Run(const std::vector<std::string>& args)
{
    const char* ip=args.size()>1?args[1].c_str():"127.0.0.1";
    auto port=args.size()>2?ParsePort(args[2]):defaultPort;
    int room=args.size()==5?ParsePort(args[3]):0;
    if (!port || args.size()==4 || args.size()>5 || (args.size()==5 && (room<1 || room>roomCount)))
    {
        std::fprintf(stderr,"用法：SnowMountainRoomConsole [IPv4] [端口] [山脉编号 1-5 昵称]\n");
        return 1;
    }
    std::signal(SIGINT,[](int){ stopping=1; });
    std::signal(SIGTERM,[](int){ stopping=1; });
    std::printf("连接 %s:%d，按 Ctrl+C 离开。\n",ip,port);
    RoomClient client;
    if (!client.Connect(ip,port)) { std::fprintf(stderr,"%s\n",client.Error().c_str()); return 1; }
    State previous=State::Offline;
    Counts counts{};
    std::vector<Member> members;
    while (!stopping)
    {
        client.Update();
        if (!client.Error().empty()) { std::fprintf(stderr,"%s\n",client.Error().c_str()); return 1; }
        auto state=client.Status();
        if (state==State::Lobby && (previous!=state || counts!=client.Population()))
        {
            counts=client.Population();
            for (int i=0;i<roomCount;++i)
            {
                std::printf("%d %s %d/%d    ",i+1,mountains[i],counts[i],roomCapacity);
            }
            std::printf("\n");
            if (room && !client.Join(room-1,args[4]))
            {
                std::fprintf(stderr,"%s\n",client.Error().c_str());
                return 1;
            }
        }
        if (state==State::InRoom && members!=client.Players())
        {
            members=client.Players();
            std::printf("%s  %zu/%d\n",mountains[client.Room()],members.size(),roomCapacity);
            for (const auto& player:members)
            {
                std::printf("  #%u %s%s\n",player.id,player.name.c_str(),player.id==client.Self()?" (我)":"");
            }
        }
        previous=state;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    if (client.Leave())
    {
        auto until=std::chrono::steady_clock::now()+std::chrono::seconds(2);
        while (client.Status()==State::Leaving && std::chrono::steady_clock::now()<until)
        {
            client.Update();
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
    return 0;
}

#ifdef _WIN32
int wmain(int argc,wchar_t** argv)
{
    // 系统代码页不一定能表示昵称，直接从 Windows 宽字符命令行转为 UTF-8。
    SetConsoleOutputCP(CP_UTF8);
    std::vector<std::string> args;
    for (int i=0;i<argc;++i)
    {
        int size=WideCharToMultiByte(CP_UTF8,0,argv[i],-1,nullptr,0,nullptr,nullptr);
        if (size<=0) { return 1; }
        std::string text(size,'\0');
        WideCharToMultiByte(CP_UTF8,0,argv[i],-1,text.data(),size,nullptr,nullptr);
        text.pop_back();
        args.push_back(text);
    }
    return Run(args);
}
#else
int main(int argc,char** argv)
{
    return Run(std::vector<std::string>(argv,argv+argc));
}
#endif
