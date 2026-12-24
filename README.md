# RaylibDemo

使用安装了 C++ 桌面开发组件的 VS2022 打开根目录的 RaylibDemo.sln，选择 Debug x64，按 F5 运行。窗口应显示 raylib 6.2，按 Esc 退出。

解决方案包含一个 [raylib 6.2](https://github.com/raysan5/raylib/tree/6.2) 静态库和四个程序。原 RaylibDemo 的入口仍为 `main.c`。右键要运行的程序，选择“设为启动项目”，按 F5。三个新程序使用 C++20 和 [raygui](https://github.com/raysan5/raygui/tree/592ca12771d9c473cf8ea6a6533481e2184d3c4c)，中文界面优先使用 Windows 等线字体。

## PirateBattle

在出航面板选择目标岛数。W/S 前进和倒船，A/D 打舵，按住左键沿船头射击。接近金色据点后按 E 升旗。R 返回开局，F3 展开帧率和 CPU 分段耗时，V 在面板打开时切换垂直同步。

- [Config.h](PirateBattle/Config.h) 集中设置游戏参数。修改后重新生成项目。默认 3 艘敌船，5 座岛，先占 3 座获胜。设置 `enemyCount=0` 可练习航行，`seed` 设为非零整数可重复岛屿布局。
- [Sea.h](Sea/Sea.h) 定义水面、光照和模型位置的共享默认值。只想修改海战时，在 GameConfig 的 `sea` 中覆盖对应字段，例如 `SeaConfig sea{.amplitude=.4f, .wavelength=9.f};`。
- 手动检查时可将胜利目标调为 1，观察占岛后结算和再次出航。将 `playerMagazine` 调为 3 可区分夹内射击间隔和整夹装填。

## IslandWater

右键拖动环绕相机，滚轮缩放，Tab 隐藏面板，空格暂停。点击面板顶部切换风浪、水体光学和天空参数。调高海平面观察岸线泡沫，切换随机海岛检查植被和塔楼位置。调节只影响当前实验。

## PerlinTerrain

调整种子、地形、群岛、树木和生态后点击重建。右键拖动环视，滚轮缩放。Tab 切换第一人称，WASD 移动，Shift 加速，空格跳跃。左键挖掘，右键放置，数字键 1 到 5 选材，T 种树，F 整平，G 生成起伏。水方块沿用原项目的实体碰撞。重建、切换平坦世界或退出都会清除本局编辑。

## 资源

海战和海岛共用 [Kenney Pirate Kit](Sea/Assets/License.txt) 的 OBJ、材质和贴图。构建时自动将 `Sea/Assets` 和 `Sea/Shaders` 复制到对应程序目录，移动 exe 时保留旁边的 Sea 文件夹。地形噪声与原海战向量计算沿用 [GLM](vendor/glm/copying.txt)。所有依赖均在仓库内。
