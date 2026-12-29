#pragma once
#include "Transport.h"
#include <array>
#include <string>
#include <string_view>

namespace snow::net
{
inline constexpr std::uint16_t defaultPort=27850;
// 旧版一座山只有一个固定的六人房，现由服务器下发各山的房间列表。
// inline constexpr std::uint8_t roomCount=5,roomCapacity=6;
inline constexpr std::uint8_t mountainCount=5;
inline constexpr std::uint8_t lobby=255;
// 山脉下标仍对应单机 routes，房间号在每座山内单独从 0 开始。
inline constexpr std::array<const char*,mountainCount> mountains={"雾杉峰","银脊山","星落峰","沉月岭","天穹峰"};

struct RoomInfo
{
    std::uint8_t players=0,capacity=0;
    bool operator==(const RoomInfo&) const=default;
};
using RoomList=std::vector<RoomInfo>;
using RoomDirectory=std::array<RoomList,mountainCount>;

struct Member
{
    std::uint32_t id=0;
    std::string name;
    bool operator==(const Member&) const=default;
};

enum class Op : std::uint8_t { Counts=1, Join, Roster, Leave, Rejected };
enum class Rejection : std::uint8_t { Full=1, BadRoom, BadName };
// 单座山总人数可能超过 255。
using Counts=std::array<std::uint16_t,mountainCount>;

struct Message
{
    Op op;
    // Counts counts{}; // 旧协议仅包含五个总人数。
    RoomDirectory rooms;
    std::uint8_t mountain=lobby;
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
