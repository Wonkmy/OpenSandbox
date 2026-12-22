# 工程创建、运行与发布

在用户当前工作区执行。外部工作区中将下列命令的 Python 和 CLI 路径替换为安装入口提供的绝对路径。Harbor 对应当前工作区下的 Harbor 文件夹，构建缓存位于 .opensandbox/build/Harbor，发布目录为 out/publish。不要切换工作目录。

```powershell
python CLI/osb.py create Harbor
python CLI/osb.py build Harbor --debug
python CLI/osb.py run Harbor
python CLI/osb.py publish Harbor
```

- 新项目默认显示立方体和海盗船。船体从 Assets/ship-pirate-medium.fbx 自动读取 Textures/colormap.png，使用 Shaders/Ship.vert 和 Ship.frag。Scene.cpp 的 LoadShip 和 Draw 分别演示加载与绘制。
- create 复制模板并拒绝覆盖已有目录。外部游戏保留 .opensandbox-project 标记。新增 cpp 和 Shader 要登记到游戏 CMakeLists.txt。仅在引擎仓库内开发时沿用 Sources/Applications/Harbor 和下面的 build/osb 路径。
- build 在 build/osb 单独配置 CMake，只构建目标及依赖。默认 Release。编译日志在 stderr，stdout 返回 JSON。失败按退出码处理。build 的二进制尚未配齐资源。
- run 会构建并在 build/osb/sessions 创建独立副本，返回 PID 和日志。进程创建成功不代表窗口正常。每次 run 和 preview 都保留独立目录，关闭游戏后可手动清理。
- publish 在 out/publish 下创建新目录，返回 exe 路径。交付整个目录。默认包含应用 Assets、Shaders、共享 RenderShaders 和引擎许可。模板优先使用项目自己的 Res，缺少时复制根 Res 的演示资源。海盗示例不依赖根 Res。
- 对外发布前清理未使用的素材，复核演示资源、依赖和字体的分发条件，检查目标机的 MSVC 运行库。自定义依赖 DLL 及其他目录需在 CLI/osb.py 的 stage 中补充。
