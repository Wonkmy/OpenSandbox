# 雪境之巅 · 多人联机

打开 [RaylibDemo.sln](../RaylibDemo.sln) 即可管理以下四个项目。服务器可独立构建和部署，无需显卡、场景资源或数据库。单机离线可玩。

| 项目 | 用途 |
| --- | --- |
| SnowMountain | 游戏客户端，包含单人和多人模式。 |
| SnowMountainServer | 独立控制台服务，管理连接、房间名额和成员变动，仅向同房队友转发移动数据。 |
| [SnowMountainNet](../SnowMountainNet/) | 公用网络静态库。Transport 封装 ENet，RoomProtocol 定义数据格式，RoomClient 管理客户端状态。 |
| SnowMountainRoomConsole | 手动联机工具，可查看山脉、房间列表或加入指定房间。不随单机版分发。 |

## 配置房间

项目中的 [rooms.ini](rooms.ini) 在构建时复制到服务器程序旁。服务器启动时打印实际读取的绝对路径。要调整已经部署的服务器，修改该路径下的 `rooms.ini` 并重启服务器即可，无需重新编译或修改客户端。请用 UTF-8 保存。

**协议已升级到 v3，请同时更新服务器、游戏客户端和命令行工具。** 命令行工具可占用房间名额和显示名单，不发送角色位置，因此场景中没有对应人物。

山脉编号依次为 `[1]` 雾杉峰、`[2]` 银脊山、`[3]` 星落峰、`[4]` 沉月岭、`[5]` 天穹峰。每个区段分别配置。下面示例只替换雾杉峰区段，其余四座山保留。

```ini
[1]
rooms=20      ; 雾杉峰共 20 间房，编号从 01 到 20
capacity=6    ; 默认每间最多 6 人
room.8=4      ; 可选，只有 08 号房最多 4 人
```

默认每山 20 间、每间 6 人，合计 100 间、600 个登山名额。每山房间数和每房人数范围均为 1～255。所有房间名额合计最多 4094，服务端额外预留最多 64 个大厅连接，含大厅共不超过 ENet 单主机的 4095 个连接。以上为配置上限，实际承载能力需压测。缺少配置、区段重复、房号越界或总名额超限时，服务器会提示错误并停止启动。

## Windows 游戏客户端联机

1. 在 VS 2022 打开 `RaylibDemo.sln`，选择 `Debug | x64`，用「生成解决方案」一起生成客户端和服务器。只生成 SnowMountain 项目时不会生成服务器。
   - 联合调试时，在启动项中选择「SnowMountain 本机联调」并按 F5，依次启动服务器和一个客户端。若没有该选项，可在解决方案属性中选择「多个启动项目」，依次把 SnowMountainServer 和 SnowMountain 设为「启动」。详见 [Visual Studio 多项目启动配置](https://learn.microsoft.com/zh-cn/visualstudio/ide/how-to-set-multiple-startup-projects?view=vs-2022)。
   - 手动运行时，在仓库的 `build\raylib-dev\Debug` 下启动 `SnowMountainServer\SnowMountainServer.exe` 和 `SnowMountain\SnowMountain.exe`。验证同房名单时再开一个客户端，服务器只需启动一次。
2. 选择「多人模式」，默认连接本机 UDP `127.0.0.1:27850`。其他电脑点「更换服务器」，填入服务器的 IPv4 地址和端口。可粘贴或清空后输入。
3. 两个客户端都选雾杉峰 08 号房，分别输入不同昵称。停在配装页时不占名额。点「准备好并加入」后进入场景，按 Esc 查看名单，应有两人。
   - 先加入的玩家回头看营地。让另一人左右横移、后退、跑步急停、原地转过正北，再上坡和下坡。观察步伐和转向是否连贯，昵称是否正对观察者。
   - 让一人按 F 标记，走远后按 G 传送回来。观察者应看到人物在原处淡出，在目标处淡入。切换窗口或打开背包时，同伴的动作应继续更新。
4. 让一人退出房间，改进银脊山 08 号房。两个房间应各有一人。若要观察抢占最后一个空位，在服务器旁的配置中把雾杉峰 `room.8` 改成 1 后重启，两人先停在配装页，再依次加入。
5. 多人中尝试用物资、标记、拍照、登顶及断线。退房后返回选山，点「单人模式」，核对金币、库存、解锁、探索和图鉴保持原进度。停止服务器后仍应可以进入单机。

## Windows 命令行联机

用 Visual Studio 2022 选择 x64、Debug，生成解决方案。打开多个 PowerShell 窗口，在每个窗口中进入仓库下的 `build\raylib-dev\Debug\SnowMountainServer`，分别运行以下命令。Release 配置将 Debug 换为 Release。

```powershell
# 窗口 1，启动服务器。可追加端口号，默认 UDP 27850
.\SnowMountainServer.exe

# 窗口 2，只看五座山的实时人数
.\SnowMountainRoomConsole.exe

# 窗口 3，查看雾杉峰全部房间的实时人数和上限
.\SnowMountainRoomConsole.exe 127.0.0.1 27850 1

# 窗口 4、5，雾杉峰 08 号房
.\SnowMountainRoomConsole.exe 127.0.0.1 27850 1 8 小林
.\SnowMountainRoomConsole.exe 127.0.0.1 27850 1 8 阿松

# 窗口 6、7，分别加入雾杉峰 09 号房、银脊山 08 号房
.\SnowMountainRoomConsole.exe 127.0.0.1 27850 1 9 山风
.\SnowMountainRoomConsole.exe 127.0.0.1 27850 2 8 云舟
```

- 默认配置下，大厅显示雾杉峰 3/120、银脊山 1/120。雾杉峰列表显示 08 号房 2/6、09 号房 1/6。只有小林和阿松能看到彼此，另外两人各自只看到自己。
- 将雾杉峰 `room.8` 改为 2，重启服务器并重新加入，第三人进入该房会收到“房间已满”。其他房间的上限不变。演示工具收到拒绝后退出，网络库仍允许重新选房。旧命令只传山脉编号和昵称时默认加入该山的 01 号房。
- 按 Ctrl+C 正常退房。直接关闭客户端窗口可观察掉线清理，失去连接后需要等待心跳超时。空出的名额可重新加入。停掉服务器，客户端应报告断线。
- 局域网试玩时，其他电脑把 127.0.0.1 替换为服务器的局域网 IPv4 地址。当前服务监听所有 IPv4 网卡，仅用于本机或可信局域网验证，没有公网身份认证和加密，勿直接对外开放。

## Linux 独立构建

从仓库根目录使用 CMake 3.22 及以上和支持 C++20 的编译器。只构建服务器时可关闭命令行客户端。

```sh
cmake -S SnowMountainServer -B build/snow-server -DCMAKE_BUILD_TYPE=Release -DSNOW_ROOM_CONSOLE=OFF
cmake --build build/snow-server --target SnowMountainServer -j
./build/snow-server/SnowMountainServer 27850
```

## 接入约定

1. 只有选择多人模式时才调用 `snow::net::RoomClient::Connect(ip, port)`。主循环持续调用非阻塞的 `Update()`，使用真实时间，暂停时继续收包。
2. `Status()==State::Lobby` 时用 `Population()` 显示各山总人数，选山后用 `Rooms()[mountain]` 列出该山每间房的 `players` 和 `capacity`。列表由服务器下发，浏览和准备期间不占位。程序中山脉和房间下标均从 0 开始，界面、配置和命令行从 1 开始。
3. 点击准备后调用 `Join(mountain, room, nickname)`。昵称为 1～12 个 UTF-8 字符，可重名。调用成功只表示申请已发送，收到包含自己 ID 的名单后才进入 `State::InRoom`。拒绝时读取 `Error()`。用 `Mountain()` 和 `Room()` 一起识别所在房间。
4. `Players()` 返回本房完整名单，`Self()` 标识本次入房，每次重新加入分配新 ID。离开房间调用 `Leave()`，收到新人数后回到大厅。退出多人模式调用 `Disconnect()`。意外断线会清空本地名单并回到 `State::Offline`。
5. ENet 通道 0 可靠同步房间数据。通道 1 以约 20 Hz 发送有序、不重发的移动样本。调用 `SendMotion()` 上传脚底坐标、朝向和步态，`Update()` 后读取本轮 `Movements()`。服务端核对发送人的 ID 和房间，只转发给同房其他玩家。
6. 加载场景时由临时线程独占网络轮询，加载结束后交回主循环。动物、昆虫、植被始终在客户端模拟，当前天气和时间也由各客户端独立计算。

网络依赖使用 [ENet v1.3.18](https://github.com/lsalzman/enet/tree/2662c0de09e36f2a2030ccc2c528a3e4c9e8138a)，所需源码及 [MIT 许可](../vendor/enet/LICENSE) 在仓库内。分发联机程序时保留 enet-LICENSE.txt。
