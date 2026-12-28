# 雪境之巅 · 多人联机第一阶段

打开仓库根目录的 [SnowMountainServer.sln](../SnowMountainServer.sln)。不需要单机版、显卡、场景资源或数据库。单机游戏里暂时没有多人按钮，第二阶段再接入。

| 项目 | 用途 |
| --- | --- |
| SnowMountainServer | 独立控制台服务，负责连接、房间名额和成员变动。 |
| [SnowMountainNet](../SnowMountainNet/) | 公用网络静态库。Transport 封装 ENet，RoomProtocol 定义数据格式，RoomClient 管理客户端状态。 |
| SnowMountainRoomConsole | 手动联机工具，可停留在大厅或以指定昵称加入一座山。不随单机版分发。 |

## Windows 手动联机

用 Visual Studio 2022 选择 x64、Debug，生成解决方案。打开多个 PowerShell 窗口，在每个窗口中进入仓库下的 `build\raylib-dev\Debug\SnowMountainServer`，分别运行以下命令。Release 配置将 Debug 换为 Release。

```powershell
# 窗口 1，启动服务器。可追加端口号，默认 UDP 27850
.\SnowMountainServer.exe

# 窗口 2，只看五座山的实时人数
.\SnowMountainRoomConsole.exe

# 窗口 3、4，两名玩家加入雾杉峰
.\SnowMountainRoomConsole.exe 127.0.0.1 27850 1 小林
.\SnowMountainRoomConsole.exe 127.0.0.1 27850 1 阿松

# 窗口 5，加入银脊山
.\SnowMountainRoomConsole.exe 127.0.0.1 27850 2 云舟
```

- 大厅应显示雾杉峰 2/6、银脊山 1/6。两名雾杉峰玩家应看到彼此，云舟只能看到自己。命令行编号 1～5 依次对应雾杉峰、银脊山、星落峰、沉月岭、天穹峰。
- 再开几个窗口加入同一座山，第七人会收到“房间已满”。演示工具收到拒绝后退出，网络库仍允许客户端重新选山。
- 按 Ctrl+C 正常退房。直接关闭客户端窗口可观察掉线清理，失去连接后需要等待心跳超时。空出的名额可重新加入。停掉服务器，客户端应报告断线。
- 局域网试玩时，其他电脑把 127.0.0.1 替换为服务器的局域网 IPv4 地址。当前服务监听所有 IPv4 网卡。第一阶段用于本机或可信局域网验证，没有公网身份认证和加密，勿直接对外开放。

## Linux 独立构建

从仓库根目录使用 CMake 3.22 及以上和支持 C++20 的编译器。只构建服务器时可关闭命令行客户端。

```sh
cmake -S SnowMountainServer -B build/snow-server -DCMAKE_BUILD_TYPE=Release -DSNOW_ROOM_CONSOLE=OFF
cmake --build build/snow-server --target SnowMountainServer -j
./build/snow-server/SnowMountainServer 27850
```

## 接入约定

1. 只有选择多人模式时才创建 `snow::net::RoomClient` 并调用 `Connect(ip, port)`。主循环持续调用非阻塞的 `Update()`，使用真实时间，不能依赖暂停时会归零的单机游戏时间。
2. `Status()==State::Lobby` 时读 `Population()`。房间号是单机山脉数组下标 0～4，只有真正加入成功才占用名额。大厅和房间合计最多 64 个连接，五座山合计最多 30 名登山者。
3. 点击准备后调用 `Join(room, nickname)`。昵称为 1～12 个 UTF-8 字符，可重名。调用成功只表示申请已发送，收到包含自己 ID 的名单后才进入 `State::InRoom`。拒绝时读取 `Error()`。
4. `Players()` 返回本房完整名单，`Self()` 标识本次连接。离开房间调用 `Leave()`，收到新人数后回到大厅。退出多人模式调用 `Disconnect()`。意外断线会清空本地名单并回到 `State::Offline`。重连后 ID 可能变化。
5. 当前只使用可靠有序消息同步房间数据，不同步人物位置、动画、天气和照片。后续加载场景期间也要维持网络轮询。服务端不模拟动物、昆虫和植被。

网络依赖使用 [ENet v1.3.18](https://github.com/lsalzman/enet/tree/2662c0de09e36f2a2030ccc2c528a3e4c9e8138a)，所需源码及 [MIT 许可](../vendor/enet/LICENSE) 在仓库内。分发联机程序时保留 enet-LICENSE.txt。
