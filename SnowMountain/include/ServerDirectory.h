#pragma once
#include "SnowNet/RoomClient.h"
#include <deque>

// 每个环境只有一个入口，游戏服名称与编号由该入口的服务器下发。
struct ServerEnvironment
{
    std::string key,name,ip;
    std::uint16_t port=0;
    snow::net::RoomClient connection;

    bool Available() const;
};

struct ServerDirectory
{
    std::deque<ServerEnvironment> entries;
    int active=-1;
    double retryAt=0;
    void Open(double now);
    void Close();
    void Refresh(double now);
    void StopBrowsing();
    void UpdateProbes(double now);
    bool Checking() const;
    int FirstAvailable() const;
    bool Choose(int index,std::uint8_t realm);
    // 返回需要玩家手选的环境编号。等待探测或自动选择成功时返回 -1。
    int AutoSelect();
    void Remember();
    snow::net::RoomClient& Client();

private:
    std::string preferredKey;
    int preferredRealm=0;
    double checkUntil=0;
};
