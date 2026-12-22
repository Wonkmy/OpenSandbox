# 游戏循环、渲染、输入和动画

在新应用的 Scene.h 集中配置生命、速度、冷却等参数，Scene.cpp 管理本局状态。重开复用同一初始化逻辑，避免每局重新加载 GPU 资源。

1. main.cpp 负责窗口、ImGui 和帧统计。沿用已有上下文生命周期，确保场景资源在 GLFW 窗口销毁前释放。保留 Preview 的输入与截图位置。
2. 在 ImGui::NewFrame 后用 ImGui::IsKeyDown 处理持续移动，IsKeyPressed 处理单次动作。鼠标开火要避开 io.WantCaptureMouse。位移乘以秒为单位的 dt。
3. 通过 Scene::LoadModel 参考 FBX 和 OBJ 加载。应用素材用 std::filesystem::path(ASSET_DIR) / "ship.obj"。检查 model.warnings 和 extent。加载外部动画先检查 GetAnimation()，LoadExternal 成功后再 Select。
4. 应用 Shader 使用 SHADER_DIR。材质和天空使用 OpenSandboxRender 中的 LoadMaterialProgram 和 Environment。不要把本机目录写死到源码。
5. 将开始、游戏中、结束界面接入 Scene::Panel，保持输入状态与结算状态一致。当前模板未提供统一音频播放接口，导入声音后仍需接入播放器。
