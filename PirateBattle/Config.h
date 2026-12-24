#pragma once
#include "Sea.h"
// 只改这里的默认值，时间单位为秒。弹夹容量为 1 时，每发都需要完整装填。
struct GameConfig
{
    int enemyCount = 10;          // 整局敌船总数，0 保留占岛练习
    int waveCount = 3;            // 波次按 1、2、3… 分配，至少每波一艘
    float spawnInterval=.6f, waveBreak=3.f; // 逐艘入场间隔、清场后休整时间
    float spawnDistance=18.f;     // 从玩家周围的空旷水域入场
    int islandHeal=2;             // 每个据点首次占领时恢复的船体值
    int playerHP = 10;
    int enemyHP = 3;
    int victoryIslands = 3;        // 仅占岛练习使用
    float captureDistance = 8.f;

    int playerMagazine = 5;        // 玩家每夹弹数
    float playerInterval = 0.25f;  // 夹内射击间隔
    float playerReload = 0.5f;    // 打空后整夹装填时间
	int enemyMagazine = 1;	  // 敌船每夹弹数
	float enemyInterval = 0.55f;// 夹内射击间隔
    float enemyReload = 3.6f;
    float enemyFirstDelay = 2.5f;  // 每艘敌船入场后的首次开火延迟
    float enemyRange = 21.f;

    float shotSpeed = 21.f;
    float shotLifetime = 1.08f;
    // float lockSpeedScale = .5f; // 独立炮塔不再限制船速
    int damage = 1;                // 双方单发伤害

    // 地图、出生点和边界
    int islandCount=5, seed=0; // 0 为每局随机
    float minRadius=19, maxRadius=29, angleJitter=.14f;
    float boundary=42, warningDistance=3, islandRadius=5.5f, shipDistance=3.4f;
    float islandBounce=1.25f, edgeBounce=1.3f;
    Vector2 playerStart{0,0}, starts[3]{{6,-12},{-16,-4},{13,12}};
    float playerYaw=0, enemyYawOffset=.8f, innerRadius=9, outerRadius=36;
    int innerCapacity=12;

    // 舵、阻力、浮力
    // 原倒航比例 reverse=.58f。按《战舰世界》32 节驱逐舰换算。
    float reverse=(32.f/4.f+4.9f)/32.f;
    float thrust=3.6f, drag=.24f, quadraticDrag=.042f, lateralDrag=1.45f;
    float rudderRate=3, steerForce=2.05f, turnDrag=1.48f, waveTurn=1.9f;
    float lowGrip=.58f, gripSpeed=4, slopeForce=3, bank=.12f;
    float bow=1.45f, beam=.8f, heaveRate=9, pitchRate=7, rollRate=6;

    // 玩家转速单位为度/秒。响应和回正数值越大，起转和停转越快。
    float playerTurnSpeed=125, playerTurnResponse=10, playerTurnStop=22;
    float playerCourseFollow=.8f; // 0 保留原航向惯性，1 让速度方向完全跟随船头
    float playerSideDrag=3.5f, playerBank=.065f;
    // 旧版纵向阻力和浪推会拖慢起步，并让船在松键后持续漂移。
    // float playerCoastDrag=.65f, playerBrake=1.1f, playerWavePush=.35f;
    // 旧版匀加速接近限速，缺少高速水阻和入弯掉速。
    // float playerMaxSpeed=8.5f, playerAcceleration=8.f, playerReverseAcceleration=5.f;
    // float playerCoastDeceleration=4.8f, playerBrakeDeceleration=14.f;
    // 按 Minetest Game 船只的推力与转速换算，推导见 README。
    float playerMaxSpeed=6.95f, playerAcceleration=6.71f; // 米/秒、米/秒²
    float playerTurnRetention=.84f; // 满舵时的目标航速比例
    float playerCoastAssist=.53f;   // 松键辅助减速占推力的比例

    // 敌船瞄准、绕岛和距离控制
    float avoidRadius=5.4f, detour=8, aimGain=2.2f, turnBrake=1.5f, rudderBrake=.4f;
    float retreatDistance=6, chaseDistance=12, retreat=-.48f, chase=.76f;
    float stopAngle=1.15f, fireCos=.996f, lead=1;

    // 炮口、弹道、碰撞、反馈
    float muzzle=1.95f, muzzleHeight=.75f, muzzlePitch=1.65f, recoil=.65f;
    float shotArc=4, shotIslandRadius=4.3f, hitLength=1.1f, hitRadius=.95f;
    float flashTime=.35f, knockback=.05f, impactDuration=.42f, tracer=.045f;
    // 原点线瞄准改为环形准星。
    // int dots=9;
    // float aimStart=2.5f, aimSpacing=.84f, aimHeight=.35f;
    // 玩家甲板炮的安装位置、缩放和模型炮口坐标（局部 +Z 朝前）。
    Vector3 gunMount{0,.36f,.70f};
    float gunScale=.52f, gunTurnSpeed=720.f; // 度/秒
    float gunLength=.991f, gunHeight=.645f;
    // float playerRange=muzzle+shotSpeed*shotLifetime; // 原固定船头炮
    float playerRange=gunLength*gunScale+shotSpeed*shotLifetime;
    // float aimDistance=8.f; // 取消船头手动准星
    float aimHeight=.75f, reticleRadius=18.f;

    // 镜头、界面与模拟
    int width=1280, height=800, minWidth=960, minHeight=600, fps=0;
    bool vsync=true;
    float maxFrame=.1f, step=1.f/60.f;
    Vector3 cameraOffset{0,19,15};
    float fov=54, flagLabel=5.1f, enemyLabel=3.9f, playerLabel=4.1f;
    Vector2 mapCenter{113,118};
    float mapRadius=89;
    Color navy{9,27,40,226}, gold{255,211,113,255}, cyan{95,241,220,255};
    Color red{255,102,80,255}, ivory{255,248,221,255}, health{76,232,122,255};
    int forwardKey=KEY_W, reverseKey=KEY_S, leftKey=KEY_A, rightKey=KEY_D;
    int captureKey=KEY_E, restartKey=KEY_R, statsKey=KEY_F3;
    // int fireButton=MOUSE_BUTTON_LEFT; // 改为自动开炮
    // 修改按键时可同步自定义提示。数值单位为像素。
    const char* moveHint="W / S   前进与倒船     A / D   左右打舵";
    const char* attackHint="火炮自动瞄准开炮    E   靠近占岛";
    const char* captureHint="按 E 占领据点";
    const char* footer="W S 航行    A D 转舵    自动开炮    E 占岛    R 重开    F3 统计";
    float baseMarker=7, shipMarker=4.5f, mapBow=4, mapStern=2.5f, mapBeam=2.2f;
    // float dotOutline=3.6f, dotRadius=2.1f;
    float tracerWidth=3, shellRadius=5;
    float impactY=.65f, impactStart=7, impactGrowth=24, impactWidth=4;
    Color hitColor{255,165,67,255}, splashColor{255,245,255,255}, flash{255,72,36,196};
    // 仅需对战单独调整时在这里覆盖 Sea.h 默认值。
    SeaConfig sea{};
};
inline constexpr GameConfig rules{};
static_assert(rules.enemyCount >= 0 && rules.playerHP > 0 && rules.enemyHP > 0);
static_assert(rules.waveCount>0 && rules.spawnInterval>0 && rules.waveBreak>=0 && rules.islandHeal>=0);
static_assert(rules.spawnDistance>rules.shipDistance && rules.spawnDistance<rules.boundary);
static_assert(rules.playerMaxSpeed>0 && rules.playerTurnSpeed>0 && rules.playerAcceleration>0);
static_assert(rules.playerTurnRetention>0 && rules.playerTurnRetention<=1 && rules.playerCoastAssist>=0 && rules.reverse>0);
static_assert(rules.playerMagazine > 0 && rules.enemyMagazine > 0 && rules.damage > 0);
static_assert(rules.playerInterval > 0 && rules.enemyInterval > 0 && rules.playerReload > 0 && rules.enemyReload > 0);
static_assert(rules.shotSpeed > 0 && rules.shotLifetime > 0 && rules.enemyRange > 0);
static_assert(rules.playerRange>0 && rules.gunTurnSpeed>0 && rules.gunScale>0);
static_assert(rules.victoryIslands >= 1 && rules.victoryIslands <= rules.islandCount && rules.captureDistance > rules.islandRadius);


static_assert(rules.islandCount<=26 && rules.minRadius<=rules.maxRadius && rules.innerCapacity>0);
static_assert(rules.bow>0 && rules.beam>0 && rules.gripSpeed>0 && rules.step>0 && rules.maxFrame>0);
static_assert(rules.flashTime>0 && rules.impactDuration>0 && rules.boundary>0 && rules.sea.grid>0 && rules.sea.farClip>rules.sea.nearClip);
