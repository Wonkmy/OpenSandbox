# PirateBattle 永久示例

唯一源工程位于 [Sources/Applications/PirateBattle](../Sources/Applications/PirateBattle)。新项目从模板创建，按需参考以下文件。

| 文件 | 可参考内容 |
| --- | --- |
| main.cpp | GLFW、ImGui、帧统计、预览接入 |
| Battle.h | GameConfig、船只、岛屿、炮弹状态 |
| Battle.cpp | Reset、Sail、Fire、Step、Update、Hud |
| Ocean.cpp | OBJ 加载、海面、跟随镜头、场景绘制 |
| Assets/License.txt | Kenney Pirate Kit 2.1 的 CC0 声明 |

手动验证时运行 `python CLI/osb.py run PirateBattle`。点击“扬帆出航”，W/S 前进倒船，A/D 转向，左键开炮，靠近岛屿按 E 占领，R 重置。默认目标为 3 座岛，检查达成目标或沉船后的再次出航。示例界面依赖系统微软雅黑字体。
