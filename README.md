# RaylibDemo

使用安装了 C++ 桌面开发组件的 VS2022 打开根目录的 RaylibDemo.sln，选择 Debug x64。右键 RayUiEditor 或 RaylibDemo，选择“设为启动项目”，按 F5。两者默认使用 [Assets/UI/demo.json](Assets/UI/demo.json)。

解决方案包含 [raylib 6.2](https://github.com/raysan5/raylib/tree/6.2)、RayUi、四个示例程序、RayUiEditor 和《雪境之巅》的客户端、网络库、服务端及联机工具。布局读写使用随库编译的 [cJSON 1.7.19](vendor/cJSON/LICENSE)。

## 工程与输出

- 从根目录的 [RaylibDemo.sln](RaylibDemo.sln) 打开解决方案。各项目的 VS 工程文件与源码放在一起。共享相机、raylib 库工程和 [VS 输出路径](Shared/BuildPaths.props) 放在 `Shared/`。
- [SnowMountain](SnowMountain/) 是游戏客户端，服务端使用 [servers.json](SnowMountainServer/servers.json)。联机配置和操作见[服务端说明](SnowMountainServer/README.md)。
- VS 的可执行程序放在 `build/raylib-dev/<配置>/<项目>/`，联机工具与服务器同目录。静态库在该配置的 `lib/`，中间文件在 `build/raylib-dev/obj/<配置>/<项目>/`。Debug 游戏存档和照片仍在客户端程序旁，清理时请保留。
- 双击 [publish.bat](publish.bat) 发布正式版。成功后 `Publish/` 只保留本次成品、ZIP 和清单，分发时使用 `Publish/雪境之巅_Win64.zip`。具体流程见[山体编辑与正式版发布](SnowMountain/山体模型编辑.md)。
- `Local/` 存放本机制作素材、依赖源码副本和旧配置备份。不参与编译、发布或 Git 提交。

## RayUiEditor

1. 点击“新建”后首次保存会弹出 Windows 文件对话框。Ctrl+O 打开，Ctrl+S 保存，Ctrl+Shift+S 另存为。标题栏显示当前完整路径，另存成功后继续编辑新文件。也可以拖入 JSON。新建、打开其他文件或关闭前请先保存。
2. 将设计稿图片拖到窗口，设置左侧设计宽高与原图一致。顶部滑条调节参考图透明度。参考图不写入游戏布局。
3. 点击左侧组件添加到画布。在画布或图层列表选中组件，拖动移动，拖右下角调整尺寸。滚轮缩放，右键平移，Home 复位。默认吸附 8 像素，按住左 Alt 可按 1 像素调整。坐标原点为设计稿左上角。
4. 右侧输入唯一组件 ID，按回车或点击框外确认。ID 区分大小写，最长 96 个 UTF-8 字节，不能含空白或分号。点击颜色或背景的色块，在色盘中调整颜色和不透明度，点击应用或按 Esc 撤销。也可手填 `#RRGGBB` 或 `#RRGGBBAA`。列表文字用分号分隔。
5. 点击图片或字体旁的“浏览”，选择 PNG、BMP、GIF、QOI 图片或 TTF、OTF 字体。Image、Panel 和 Button 也支持按住 Shift 拖入图片。九宫格边距四边相同，0 为普通拉伸。保存时记录相对于 JSON 的资源路径，跨盘使用绝对路径。资源不会嵌入 JSON，发布时须一并携带。
6. 点击预览可体验控件，Esc 返回设计稿。保存后，正在运行的 Demo 每半秒检查一次文件变化。预览只展示控件交互，游戏点击逻辑在 [main.cpp](RaylibDemo/main.cpp) 中。

### 布局路径与发布

新界面建议保存在项目的 `Assets/UI` 下。例如将商店保存为 `Assets/UI/shop.json`，在创建窗口之后加载。

```cpp
UiLayout shopLayout;
if (!shopLayout.load("Assets/UI/shop.json"))
{
    TraceLog(LOG_ERROR, "%s", shopLayout.lastError.c_str());
}
```

- 在本工程的 `build` 目录运行时，Windows 版通过 `<项目名>/<项目名>.vcxproj` 定位仓库根目录，直接读取编辑器保存的源文件。独立运行时从 EXE 所在目录解析。可用 `UiLayout::resolvePath("Assets/UI/shop.json")` 查看实际路径。
- 只有需要布局的项目才在导入 `RayUi.props` 前的 `PropertyGroup` 中设置 `<UseRayUiLayout>true</UseRayUiLayout>`。构建时会将 `Assets/UI` 复制到输出目录并保留子目录结构。发布前重新生成，并将 EXE 和对应资源一起分发。仅使用基础控件的项目无需设置。
- 图片、字体相对各自的 JSON 查找。建议也放在 `Assets/UI` 下。外部文件和跨盘绝对路径不会自动打包。另存为会更新资源引用，游戏代码中的布局文件名需要自行同步。

### 按 ID 取组件

创建窗口后，为每个界面创建独立的 `UiLayout`。ID 只在同一布局内唯一，例如主界面和设置界面都可以有 `title`。

```cpp
// 初始化时加载一次
UiLayout demoLayout;
if (!demoLayout.load("Assets/UI/demo.json")) { return 1; }

// 每帧在 BeginDrawing() 与 EndDrawing() 之间
demoLayout.draw();
auto button = demoLayout.getComponent("start");
auto title = demoLayout.getComponent("title");
if (button && title && button->clicked)
{
    title->text = "点击";
}
```

叠加界面时，先调用 `menuLayout.draw(false)` 绘制不接受输入的底层，再调用 `settingsLayout.draw()` 绘制上层。分别用 `menuLayout.getComponent("title")` 和 `settingsLayout.getComponent("title")` 获取各自的文字。

找不到 ID 时返回 `nullptr`。热更新会替换当前布局的组件，请在每帧 `draw()` 之后重新获取指针。关闭窗口前对每个布局调用 `release()`，最后统一调用一次 `UnloadUi()`。

## RayUi 共享界面

1. 参考 [RaylibDemo.vcxproj](RaylibDemo/RaylibDemo.vcxproj)，在 `Microsoft.Cpp.props` 后导入 `..\Shared\BuildPaths.props`。在编译和链接设置之后、`Microsoft.Cpp.targets` 之前导入 `..\RayUi\RayUi.props`。子目录按实际相对路径填写。
2. 包含 [Ui.h](RayUi/include/Ui.h)，在 `InitWindow` 后调用 `InitUi()`。需要额外中文字形时改用 `InitUiWithText("项目用到的文字")`。源文件使用 UTF-8。
3. 在绘制循环中调用 `Panel`、`TextAt`、`UiSlider`、`UiListView`、`UiTextBox`、`GuiButton`、`GuiCheckBox` 等。C++ 原有的 `Slider` 布局和 F3 统计面板仍可用。关闭窗口前调用 `UnloadUi()`。

上述直接绘制接口可供 C 和 C++ 使用。C++ 项目也可包含 [UiLayout.h](RayUi/include/UiLayout.h)，通过 `UiLayout` 加载和绘制 JSON 界面。中文显示范围由加载的字形决定。

[raygui](https://github.com/raysan5/raygui/tree/592ca12771d9c473cf8ea6a6533481e2184d3c4c) 的实现只在 RayUi 项目中编译一次。应用项目不要再编译 `Gui.c` 或定义 `RAYGUI_IMPLEMENTATION`。

## PirateBattle

出航后击沉所有波次的敌船即可获胜。W/S 前进和倒船，A/D 打舵，甲板炮独立旋转并自动射击。接近金色据点按 E 占岛，每座岛可恢复 2 点船体，最多恢复至满血。R 返回开局，F3 展开帧率和 CPU 分段耗时，V 在面板打开时切换垂直同步。

- [Config.h](PirateBattle/Config.h) 中的 `enemyCount` 为整局总数，`waveCount` 为波数。默认 10 艘分为 2、3、5 艘三波。每隔 0.6 秒入场一艘，清完一波休整 3 秒。可调整 `spawnInterval`、`waveBreak`、入场距离 `spawnDistance` 和占岛恢复量 `islandHeal`。修改后重新生成项目。
- [Sea.h](Sea/Sea.h) 定义水面、光照和模型位置的共享默认值。只想修改海战时，在 GameConfig 的 `sea` 中覆盖对应字段，例如 `SeaConfig sea{.amplitude=.4f, .wavelength=9.f};`。
- 设置 `enemyCount=0` 可练习航行并在出航面板选择占岛胜利目标。将 `seed` 设为非零整数可重复岛屿布局。

甲板炮首次锁定射程内离玩家最近的敌船，直到它被击沉才换目标。红色准星表示目标在射程内，金色准星表示超出射程、保留锁定并停火。小地图金圈标记当前目标。岛屿仍会挡住炮弹。锁定不限制船速或转向。可在 `Config.h` 调整射程 `playerRange`、转速 `gunTurnSpeed`（默认每秒 720 度）、安装位置 `gunMount` 和大小 `gunScale`。

### 玩家船速的换算依据

- [《战舰世界》机动机制](https://wiki.worldofwarships.com/Ship%3AManeuvering)中，驱逐舰满舵持续航速约为直航的 84%。按其 32 节示例和倒航公式，倒航比例为 `(32/4+4.9)/32 ≈ 40.3%`。这里只借用比例，保留本项目 125°/秒的转向。
- [Minetest Game 船只代码](https://github.com/luanti-org/minetest_game/blob/master/mods/boats/init.lua#L127-L176)使用推力 2、水阻 `0.01+0.0796v²`、转速 0.9 弧度/秒，连续近似下平衡速度为 5。忽略小常数阻力，按相同转角内的加速进度换算，推力与极速之比 `k=(2-0.01)/5 × (125π/180)/0.9 ≈ 0.965/秒`。
- 本地图从占岛线到碰撞边缘有 8−5.5=2.5 米。按反推减速度 `a(1+(v/V)²)`，满速刹停距离为 `V ln(2)/(2k)`，因此取极速 V=6.95 米/秒，推力加速度 a=6.71 米/秒²。松键辅助制动取推力的 53%，让满速滑行约一个船长（3.8 米）。这两项距离是本地图的设计目标。
- F3 查看沿船头的有符号速度。无碰撞、不开炮时，理论上直航约 1.5 秒达到九成极速，满舵目标约 5.84 米/秒（侧滑会有少量损失），倒航约 −2.80 米/秒。

## IslandWater

WASD 平移，左键旋转，右键在视平面拖动，滚轮缩放，Home 复位。Tab 隐藏面板，空格暂停。点击面板顶部切换风浪、水体光学、天空、礁石和调色选项。隐藏海岛，开启礁石可单独观察接触泡沫。调高海平面观察岸线泡沫，切换随机海岛检查植被和塔楼位置。调节只影响当前实验。

## PerlinTerrain

默认俯视无限地形。WASD 沿相机朝向平移，左键旋转，右键拖动，滚轮缩放。默认移动速度 25，视距 90。打开“地形与生态”调整种子、高度、群岛、树木或生态后点击重建。“平坦世界”是有限的 64 × 48 地图。

Tab 或 F4 切换第一人称与俯视。俯视不改变角色位置。第一人称按 Esc 释放或重新捕获鼠标，WASD 移动，Shift 加速，空格跳跃。0.3 秒内双击空格切换飞行。飞行时长按空格上升，松开后悬停，WASD 保持高度平移。再次双击恢复重力。左键挖掘，右键放置，数字键 1 到 5 选材，T 种树，F 整平，G 生成起伏。水方块沿用原项目的实体碰撞。重建、切换平坦世界或退出都会清除本局编辑。

## 性能与手动检查

- 在俯视模式持续按 W，观察坐标和可见区块随镜头变化。转动相机再按 W，确认沿新的朝向移动。第一人称挖掉方块后，离开再回来检查编辑是否保留。
- 地形按视锥生成区块，静止时复用可见列表。每页实例缓冲 16 MiB。支持 OpenGL 4.3 多重间接绘制时显示 MDI，否则按区块实例化。若显示“兼容网格”，检查 exe 旁的 Sea/Shaders 和控制台着色器日志。原版保留历史区块，持续探索时缓存会增长，重建世界会释放缓存。
- 三个程序按 F3 显示统计，V 或勾选框切换垂直同步。帧耗时、场景 CPU 和 GPU 分别统计最近 120 个有效样本，场景绘制计数不含界面。海战中操作统计面板不影响自动开炮。

## 资源

海战和海岛共用 [Kenney Pirate Kit](Sea/Assets/License.txt) 的 OBJ、材质和贴图。构建时自动将 `Sea/Assets` 和 `Sea/Shaders` 复制到对应程序目录，移动 exe 时保留旁边的 Sea 文件夹。地形噪声与原海战向量计算沿用 [GLM](vendor/glm/copying.txt)。所有依赖均在仓库内。
