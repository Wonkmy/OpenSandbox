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

static int Run(std::vector<std::string> args)
{
    // 旧命令默认选配置中的第一个服。加 --realm 编号 可指定游戏服。
    int realm=0;
    if (args.size()>1 && args[1]=="--realm")
    {
        realm=args.size()>2?ParsePort(args[2]):0;
        if (realm<1 || realm>255) { std::fprintf(stderr,"请指定 1~255 的游戏服编号。\n"); return 1; }
        args.erase(args.begin()+1,args.begin()+3);
    }
    const char* ip=args.size()>1?args[1].c_str():"127.0.0.1";
    // 兼容旧命令中的 27850 占位，不能借此切换到其他端口。
    if (args.size()>2 && ParsePort(args[2])!=gamePort)
    {
        std::fprintf(stderr,"游戏端口固定为 UDP %u。\n",unsigned(gamePort));
        return 1;
    }
    // 旧格式“山脉 昵称”仍进入 01 号房。只指定山脉时持续查看该山的房间列表。
    // int room=args.size()==5?ParsePort(args[3]):0;
    int mountain=args.size()>=4?ParsePort(args[3]):0;
    int room=args.size()==6?ParsePort(args[4]):1;
    if (args.size()>6 || (args.size()>=4 && (mountain<1 || mountain>mountainCount)) || !room)
    {
        std::fprintf(stderr,"用法：SnowMountainRoomConsole [--realm 服号] [IPv4] [27850] [山脉编号 1-5] [房间编号 昵称]\n");
        return 1;
    }
    std::signal(SIGINT,[](int){ stopping=1; });
    std::signal(SIGTERM,[](int){ stopping=1; });
    std::printf("连接 %s:%u，按 Ctrl+C 离开。\n",ip,unsigned(gamePort));
    RoomClient client;
    if (!client.Connect(ip)) { std::fprintf(stderr,"%s\n",client.Error().c_str()); return 1; }
    State previous=State::Offline;
    Counts counts{};
    RoomList list;
    std::vector<Member> members;
    while (!stopping)
    {
        client.Update();
        if (!client.Error().empty()) { std::fprintf(stderr,"%s\n",client.Error().c_str()); return 1; }
        auto state=client.Status();
        if (state==State::RealmList)
        {
            if (!realm) { realm=client.Realms().front().id; }
            for (const auto& info:client.Realms())
            {
                std::printf("%s %02d 服  %s\n",info.id==realm?">":" ",info.id,info.name.c_str());
            }
            if (!client.SelectRealm(static_cast<std::uint8_t>(realm)))
            {
                std::fprintf(stderr,"%s\n",client.Error().c_str());
                return 1;
            }
        }
        if (state==State::Lobby && !mountain && (previous!=state || counts!=client.Population()))
        {
            counts=client.Population();
            for (int i=0;i<mountainCount;++i)
            {
                const auto& rooms=client.Rooms()[i];
                int seats=0;
                for (const auto& info:rooms) { seats+=info.capacity; }
                std::printf("%d %s  %zu 间房  %d/%d\n",i+1,mountains[i],rooms.size(),counts[i],seats);
            }
            std::printf("\n");
        }
        else if (state==State::Lobby && mountain && list!=client.Rooms()[mountain-1])
        {
            // 房间间转移不一定改变本山总人数，因此比较每间房的状态。
            list=client.Rooms()[mountain-1];
            std::printf("%s  共 %zu 间房\n",mountains[mountain-1],list.size());
            for (std::size_t i=0;i<list.size();++i)
            {
                const auto& info=list[i];
                const char* status=info.Full()?"已满":info.held?"有保留席位":info.players?"可加入":"空闲";
                std::printf("  %02zu 号房  %d/%d  %s",i+1,info.players,info.capacity,status);
                if (info.held) { std::printf("  保留 %d 席",info.held); }
                std::printf("\n");
            }
            // 旧版 client.Join(room-1,args[4]) 仅传山脉编号。
            if (args.size()>=5 && !client.Join(mountain-1,room-1,args.back()))
            {
                std::fprintf(stderr,"%s\n",client.Error().c_str());
                return 1;
            }
        }
        if (state==State::Reconnecting && previous!=state) { std::printf("连接中断，正在恢复原房间。\n"); }
        if (state==State::InRoom && previous==State::Reconnecting) { std::printf("已恢复连接。\n"); }
        if (state==State::InRoom && members!=client.Players())
        {
            members=client.Players();
            const auto& info=client.Rooms()[client.Mountain()][client.Room()];
            std::printf("%s %02d 号房  %zu/%d\n",mountains[client.Mountain()],client.Room()+1,members.size(),info.capacity);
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
