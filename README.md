# RaylibDemo

使用安装了 C++ 桌面开发组件的 VS2022 打开根目录的 RaylibDemo.sln，选择 Debug x64，按 F5 运行。窗口应显示 raylib 6.2，按 Esc 退出。

解决方案包含两个项目。raylib 将 [raylib 6.2](https://github.com/raysan5/raylib/tree/6.2) 源码编译为静态库 raylib.lib。RaylibDemo 通过项目引用自动链接该库，示例入口为 main.c。
