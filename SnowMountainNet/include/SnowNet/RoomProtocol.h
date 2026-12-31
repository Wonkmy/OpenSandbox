#pragma once
#include "Transport.h"
#include <array>
#include <string>
#include <string_view>

namespace snow::net
{
// 所有环境的游戏端口统一，目录只下发 IP，不允许覆盖端口。
inline constexpr std::uint16_t gamePort=27850;
inline constexpr std::uint16_t directoryPort=27849;
inline constexpr std::uint8_t maxRoomPlayers=6;
// 旧版一座山只有一个固定的六人房，现由服务器下发各山的房间列表。
// inline constexpr std::uint8_t roomCount=5,roomCapacity=6;
inline constexpr std::uint8_t mountainCount=5;
inline constexpr std::uint8_t lobby=255;
inline constexpr int reconnectSeconds=30;
inline constexpr int whistleCooldown=5; // 每名登山者独立计时，单位为秒。
inline constexpr std::uint32_t fireKitMs=24000;
inline constexpr float fireRadius=3.5f,fireHeight=1.85f;
inline constexpr std::uint32_t downLimitMs=60000,assistMs=3000,riseMs=1350;
inline constexpr float assistRadius=2.f;
using ResumeTicket=std::array<std::uint32_t,4>; // 只在本人连接中传输，不写入存档。
// 山脉下标仍对应单机 routes，房间号在每座山内单独从 0 开始。
inline constexpr std::array<const char*,mountainCount> mountains={"雾杉峰","银脊山","星落峰","沉月岭","天穹峰"};

struct RoomInfo
{
    std::uint8_t players=0,capacity=0,held=0;
    bool Full() const { return players+held>=capacity; }
    bool operator==(const RoomInfo&) const=default;
};
using RoomList=std::vector<RoomInfo>;
using RoomDirectory=std::array<RoomList,mountainCount>;

struct Appearance
{
    std::array<std::uint8_t,4> style{}; // 头、冲锋衣、裤子、鞋
    std::array<std::uint8_t,4> color{4,7,21,1};
    bool operator==(const Appearance&) const=default;
};

struct Member
{
    std::uint32_t id=0;
    std::string name;
    std::uint8_t slot=0; // 固定的营地站位，不随其他成员离开而改变。
    Appearance look;
    std::uint32_t summitMs=0; // 本次入房首次登顶的个人用时，0 表示尚未登顶。
    bool operator==(const Member&) const=default;
};

// 房间时间决定太阳、云层和天气阶段；灾害从同一个时间点开始预警。
struct RoomWorld
{
    std::uint32_t ms=0,hazardMs=0;
    float x=0,z=0;
    std::uint8_t site=0; // 0 无事件，落石用 1～10 表示上坡方向，寒潮、白障用 1。
};
inline constexpr std::uint32_t warningMs=4000;
inline constexpr std::uint32_t worldSyncMs=5000;
inline constexpr std::array<std::uint32_t,mountainCount> hazardDurationMs={0,0,3800,10000,13000};
// 游戏服编号来自配置，不用列表顺序定位。0 表示尚未选服。
struct RealmInfo
{
    std::uint8_t id=0;
    std::string name;
};
// 环境状态来自服务端。忙碌仅作提示，能否进入具体房间仍由实际余位决定。
enum class EnvironmentStatus : std::uint8_t { Closed, Open, Busy, Unavailable };
struct EnvironmentInfo
{
    std::string key,name;
    // std::uint16_t port=0; // 旧目录按端口区分同机环境。
    std::string ip;
    EnvironmentStatus status=EnvironmentStatus::Closed;
    bool Enabled() const { return status==EnvironmentStatus::Open || status==EnvironmentStatus::Busy; }
};
bool ValidEnvironmentKey(std::string_view key);
bool ValidGameIp(std::string_view ip);
enum class Op : std::uint8_t { Counts=1, Join, Roster, Leave, Rejected, World, Resume, Realms, SelectRealm, Environments, Whistle,
                               TendFire, Fires, Assist, Rescues, Gesture, Summit, Supply, Supplied };

// 物资下标与背包一致，工具、添柴等动作不作为可转让物品。
using Inventory=std::array<std::uint8_t,6>;
inline constexpr Inventory itemLimit{6,5,4,1,1,1};
inline constexpr unsigned maxDrops=24,dropLifeMs=180000,dropFlightMs=420,stoveMs=45000;
inline constexpr float hutX=5.2f,hutZ=4.2f;
struct Shelter
{
    float x=0,y=0,z=0;
    std::uint32_t endMs=0;
    std::uint8_t repair=0;
    bool placed=false;
};
using Shelters=std::array<Shelter,2>;
inline constexpr unsigned maxSites=10;
struct ShelterSite
{
    float x=0,y=0,z=0;
    bool low=false; // 山脚和山腰分开抽取。
};
struct GroundItem
{
    float x=0,y=0,z=0;
    std::uint32_t id=0,ms=0;
    std::uint8_t item=0;
    // 只有刚抛出的通知携带起点，后加入者直接看到地上的物资。
    float fromX=0,fromY=0,fromZ=0;
    bool airborne=false;
    float groundY=0; // 只在丢出请求携带，供服务端在庇护所换址时恢复地面高度。
};
enum class Supply : std::uint8_t { Site, Repair, Fuel, Drop, Take, Consume };
enum class SupplyError : std::uint8_t { None, Range, Empty, Full, Gone, Busy, Finished };
struct SupplyEvent
{
    Supply action=Supply::Site;
    GroundItem point;
    SupplyError error=SupplyError::None;
};

// 可靠控制消息与照片分片分流。普通移动包不携带登顶信息。
enum class Peak : std::uint8_t
{
    Reach, Request, Ready, Shutter, Cancel, Saved, Missed,
    Reached, Departed, Collect, Gather, Frame, Cheer, Sharing, Done, Closed, Part
};
struct PeakEvent
{
    Peak kind=Peak::Closed;
    std::uint32_t token=0,actor=0,ms=0; // 合影轮次、摄影者、房间时刻。Part 末两项是总长度、偏移。
};
constexpr unsigned printLimit=384*1024,printChunk=1100,assemblyMs=5000,exposureMs=1300;
bool AppendPrint(Bytes& dst,const PeakEvent& event,const Bytes& chunk);
enum class Rejection : std::uint8_t { Full=1, BadRoom, BadName, Expired };
// 单座山总人数可能超过 255。
using Counts=std::array<std::uint16_t,mountainCount>;

// 顺时针从正上方开始，与轮盘图集的八个格子一一对应。
enum class Gesture : std::uint8_t { Wave, Follow, Wait, Danger, Thanks, Come, Photo, Cheer, None };
inline constexpr unsigned gestureMs=3000;
struct GestureEvent
{
    std::uint32_t id=0,ms=0;
    Gesture kind=Gesture::None;
};

// 一次鸣哨只发一个可靠事件。房间内的身份、时刻由服务端填写。
struct Whistle
{
    std::uint32_t id=0,ms=0;
    float x=0,y=0,z=0;
    bool distress=false;
};

enum class Assist : std::uint8_t { Down, Begin, Cancel, Finish, GiveUp, Restart };
enum class Condition : std::uint8_t { Standing, Down, Revived, Failed };
// 倒地时锁定脚底，所有端按房间时钟播放同一段动作。起身后保留记录，直到本局重开。
struct Rescue
{
    std::uint32_t id=0,downAt=0,helper=0,helpAt=0,roseAt=0;
    float x=0,y=0,z=0;
    Condition state=Condition::Standing;
    bool Rising(std::uint32_t now) const { return state==Condition::Revived && int(now-roseAt)<int(riseMs); }
};

// 毫秒时间戳都相对于开房时刻。添柴只延长熄灭时间，保留最初点火时刻。
struct Campfire
{
    std::uint32_t id=0,litMs=0,endMs=0,fedMs=0;
    float x=0,y=0,z=0;
};
enum class FireError : std::uint8_t { None, Expired, Nearby, Full, Range };

struct Message
{
    Op op;
    std::uint8_t realm=0;
    std::vector<RealmInfo> realms;
    std::string environment;
    std::vector<EnvironmentInfo> environments;
    // Counts counts{}; // 旧协议仅包含五个总人数。
    RoomDirectory rooms;
    std::uint8_t mountain=lobby;
    std::uint8_t room=lobby;
    std::string name;
    std::uint32_t self=0;
    ResumeTicket ticket{};
    std::vector<Member> members;
    Rejection reason=Rejection::Full;
    RoomWorld world;
    Appearance look;
    Whistle whistle;
    GestureEvent gesture;
    PeakEvent peak;
    Bytes chunk;
    Campfire target; // 申请时 id=0 表示点火，非零时只允许给指定火堆添柴。
    std::vector<Campfire> fires;
    std::uint32_t fireUses=0; // 玩家本次入房以来确认消耗的包数，断线后可核对。
    FireError fireError=FireError::None;
    Assist action=Assist::Down;
    std::uint32_t patient=0;
    std::vector<Rescue> rescues;
    Inventory inventory{};
    // Shelter shelter; // v18 只允许一个地基。
    Shelters huts{};
    std::vector<ShelterSite> sites;
    std::vector<GroundItem> drops;
    SupplyEvent supply;
};

enum class Gait : std::uint8_t { Idle, Walk, Run, Slide };
enum class MotionRange : std::uint8_t { Near, Middle, Far };

// 架设期间每个移动包都附带机位，收架后恢复普通包，丢包也能自动恢复。
struct Tripod
{
    // std::uint32_t untilMs=0; // 手动快门无到期时间。
    bool placed=false;
    float x=0,y=0,z=0,yaw=0,pitch=0;
    bool operator==(const Tripod&) const=default;
};

// 脚底世界坐标独立于相机摇晃。每次传送/重开递增段号，丢包后仍能识别换位。
struct Motion
{
    std::uint32_t id=0,ms=0;
    float x=0,y=0,z=0,yaw=0,pitch=0;
    Gait gait=Gait::Idle;
    std::uint8_t segment=0;
    bool lamp=false;
    std::uint8_t camera=0,shutter=0,site=0,zoom=0; // 举机目标、快门序号、候选灾害、镜头伸出比例
    Tripod stand;
    MotionRange range=MotionRange::Near; // 下行由服务器根据接收者视点填写。
    bool operator==(const Motion&) const=default;
};

using MotionBatch=std::array<Motion,maxRoomPlayers-1>;
bool ImportantChange(const Motion& before,const Motion& after);
bool IsMotionPacket(const Bytes& data);
Bytes EncodeMotion(const Motion& pose);
bool DecodeMotion(const Bytes& data,Motion& pose);
Bytes EncodeMotionBatch(std::uint32_t receiver,const MotionBatch& poses,std::size_t count);
std::size_t DecodeMotionBatch(const Bytes& data,std::uint32_t receiver,MotionBatch& poses);
bool ValidNickname(std::string_view name);
Bytes Encode(const Message& message);
bool Decode(const Bytes& bytes,Message& message);
}
