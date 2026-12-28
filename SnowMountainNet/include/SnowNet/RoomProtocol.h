#pragma once
#include "Transport.h"
#include <array>
#include <string>
#include <string_view>

namespace snow::net
{
inline constexpr std::uint16_t defaultPort=27850;
inline constexpr std::uint8_t roomCount=5;
inline constexpr std::uint8_t roomCapacity=6;
inline constexpr std::uint8_t lobby=255;
// 协议房间号与单机 routes 数组下标相同，命令行显示 1~5。
inline constexpr std::array<const char*,roomCount> mountains={"雾杉峰","银脊山","星落峰","沉月岭","天穹峰"};

struct Member
{
    std::uint32_t id=0;
    std::string name;
    bool operator==(const Member&) const=default;
};

enum class Op : std::uint8_t { Counts=1, Join, Roster, Leave, Rejected };
enum class Rejection : std::uint8_t { Full=1, BadRoom, BadName };
using Counts=std::array<std::uint8_t,roomCount>;

struct Message
{
    Op op;
    Counts counts{};
    std::uint8_t room=lobby;
    std::string name;
    std::uint32_t self=0;
    std::vector<Member> members;
    Rejection reason=Rejection::Full;
};

bool ValidNickname(std::string_view name);
Bytes Encode(const Message& message);
bool Decode(const Bytes& bytes,Message& message);
}
