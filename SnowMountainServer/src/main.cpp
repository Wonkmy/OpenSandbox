#include "RoomServer.h"
#include <csignal>
#include <cstdio>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

static volatile std::sig_atomic_t stopping=0;

int main(int argc,char** argv)
{
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    using namespace snow::net;
    auto port=argc>1?ParsePort(argv[1]):defaultPort;
    if (!port || argc>2)
    {
        std::fprintf(stderr,"用法：SnowMountainServer [UDP端口 1-65535]\n");
        return 1;
    }
    RoomServer server;
    if (!server.Start(port))
    {
        std::fprintf(stderr,"无法监听 UDP %d，请检查端口是否被占用。\n",port);
        return 1;
    }
    std::signal(SIGINT,[](int){ stopping=1; });
    std::signal(SIGTERM,[](int){ stopping=1; });
    std::printf("雪境之巅 | UDP 0.0.0.0:%d | 每座山最多 %d 人 | Ctrl+C 停止\n",port,roomCapacity);
    for (int i=0;i<roomCount;++i) { std::printf("%d  %s\n",i+1,mountains[i]); }
    while (!stopping)
    {
        if (!server.Update() && !stopping)
        {
            std::fprintf(stderr,"网络服务异常，停止服务。\n");
            return 1;
        }
    }
    return 0;
}
