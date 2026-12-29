#pragma once
#include "SnowNet/RoomClient.h"
#include <deque>
#include <memory>

// 每个 IP 独立握手获取游戏服。目录更新顺序时，已连接的会话跟着环境移动。
struct ServerEnvironment : snow::net::EnvironmentInfo
{
    std::unique_ptr<snow::net::RoomClient> connection;
    double probeUntil=0;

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
    void Probe(int index,double now);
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
    snow::net::Transport catalog;
    bool fetching=false;
    void ProbeRooms(double now);
    std::string preferredKey;
    int preferredRealm=0;
    double checkUntil=0;
};
