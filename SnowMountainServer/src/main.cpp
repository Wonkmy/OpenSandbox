#include "RoomServer.h"
#include <atomic>
#include <csignal>
#include <cstdlib>
#include <cstdio>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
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
#ifdef _WIN32
    std::wstring path(32768,L'\0');
    auto length=GetModuleFileNameW(nullptr,path.data(),static_cast<DWORD>(path.size()));
    if (length && length<path.size())
    {
        path.resize(length);
        return std::filesystem::path(path).parent_path()/"rooms.ini";
    }
#elif defined(__linux__)
    std::error_code error;
    auto path=std::filesystem::read_symlink("/proc/self/exe",error);
    if (!error) { return path.parent_path()/"rooms.ini"; }
#endif
    return std::filesystem::absolute(program).parent_path()/"rooms.ini";
}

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
    // 旧版 server.Start(port) 使用固定名额，现从配置文件读取并在启动前校验。
    auto config=ConfigFile(argv[0]);
    auto path=config.u8string();
    std::printf("房间配置：%s\n",reinterpret_cast<const char*>(path.c_str()));
    if (!server.Start(port,config)) { return 1; }
#ifdef _WIN32
    // main 返回时，局部的 RoomServer 已在退出回调之前释放。
    std::atexit([]{ stopped=true; });
    SetConsoleCtrlHandler(OnConsoleClose,TRUE);
#endif
    std::signal(SIGINT,[](int){ stopping=1; });
    std::signal(SIGTERM,[](int){ stopping=1; });
    // 各山的房间数和人数上限由 RoomServer::Start 分别输出。
    std::printf("雪境之巅 | UDP 0.0.0.0:%d | Ctrl+C 停止\n",port);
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
