<p align="center">
  <img src=".github/brand/banner.png" alt="OpenSandbox" width="830">
</p>

<p align="center">
  <img src="https://img.shields.io/badge/C%2B%2B-20-feb168?style=flat-square&logo=cplusplus&logoColor=ffffff&labelColor=5486a4" alt="C++20">
  <img src="https://img.shields.io/badge/OpenGL-4.6-feb168?style=flat-square&logo=opengl&logoColor=ffffff&labelColor=5486a4" alt="OpenGL 4.6">
  <img src="https://img.shields.io/badge/platform-Windows-feb168?style=flat-square&labelColor=5486a4" alt="Windows">
  <img src="https://img.shields.io/badge/licence-MIT-feb168?style=flat-square&labelColor=5486a4" alt="MIT licence">
</p>

<p align="center">
  <a href="#features">Features</a> |
  <a href="#experiments">Experiments</a> |
  <a href="#architecture">Architecture</a> |
  <a href="#dependencies">Dependencies</a> |
  <a href="#building-from-sources">Building From Sources</a>
</p>

OpenSandbox is a personal OpenGL wrapper and framework, built to learn and experiment with modern OpenGL.

<p align="center">
  <img src=".github/screenshots/deferred.png" alt="OpenSandbox running the Deferred experiment: coloured point lights over a field of cubes, with the sandbox and profiler panels">
</p>

## OpenSandbox Skill

### Windows 快速安装

1. 下载并解压，双击 **安装.bat**。仓库开发版直接双击 Install.bat。组件缺失时确认后通过 WinGet 安装，首次可能需数 GB 空间及管理员确认。
2. 重启 Codex 或 Claude Code，在自己的工作区说「用 OpenSandbox 做一款收集金币的航海游戏」。不需要打开引擎目录。若没有自动匹配，在 Codex 用 `$opensandbox`，Claude Code 用 `/opensandbox`。

分发版安装在 %LOCALAPPDATA%\OpenSandbox\0.3，安装成功后可移除下载和解压文件。游戏保存在当前工作区的独立文件夹。开发版原地注册。默认使用 Python 3.10+、CMake 3.20+、Visual Studio C++ 和 Windows SDK。游戏需要支持 OpenGL 4.6 的显卡和驱动。手动体验海盗示例可在安装目录双击 TestOpenSandbox.bat 选 2。

安装仅为当前 Windows 用户写入两个轻量入口，分别位于 [Codex](https://learn.chatgpt.com/docs/build-skills) 的 `~/.agents/skills/opensandbox/SKILL.md` 和 [Claude Code](https://code.claude.com/docs/en/skills) 的 `~/.claude/skills/opensandbox/SKILL.md`。Claude Code 设置了 CLAUDE_CONFIG_DIR 时使用该目录。两个入口指向同一份本地引擎。插件由 CLI 按文件名发现，安装时不会执行插件或下载依赖。

### 更新、迁移与卸载

- **Git 版**双击 Update.bat，从当前分支的上游获取更新，仅允许快进。若本地修改阻止更新，先备份并处理冲突。脚本不会强制重置或清理文件。没有上游的本地分支不能自动更新。
- **ZIP 版**从 0.1 升级时，先在旧版双击 Uninstall.bat，再安装新版。旧版自定义技能、插件及游戏留在旧目录，按需迁移。同版本重复安装沿用已有文件。卸载入口请运行安装目录里的 Uninstall.bat。
- **更换路径**先在旧目录双击 Uninstall.bat，再在新目录双击 Install.bat。卸载仅移除当前目录生成且未被修改的入口，保留引擎、插件和游戏。若原目录已丢失，手动核对上述两个入口的路径后再处理。

### 其他智能体

在智能体中指定本仓库的 [SKILL.md](SKILL.md) 作为入口，保留整个仓库。示例指令为「读取根目录 SKILL.md，用 OpenSandbox 创建一个名为 Harbor 的航海游戏，保留 PirateBattle」。

在 Windows 仓库根目录使用 Python 3.10+、CMake 和 C++20 编译工具链。

```powershell
python CLI/osb.py list
python CLI/osb.py run PirateBattle
```

[永久海盗示例](Skills/pirate-battle.md) · [创建与发布](Skills/project.md) · [后台预览](Skills/preview.md) · [自定义技能和插件](Skills/customize.md)

## Features
- Modern OpenGL 4.6 wrapped API using Direct State Access
- A single sandbox application with experiments that can be switched while running
- Shaders hot reload
- UI controls generated from the shader uniforms
- CPU and GPU profilers with nested scopes and calls per frame
- Fixed time step update
- ImGui integration
- Pipeline state with state caching
- Vertex, index, uniform and shader storage buffers, plus a generic buffer
- Persistent mapped buffers
- Framebuffers with multiple render targets
- Compute shaders
- Tessellation and geometry shaders
- Multi draw indirect
- Timer and timestamp queries
- Debug groups and object labels

## Experiments
The `Sandbox` application runs one experiment at a time, selected from its panel. Each experiment showcases one OpenGL feature.

Their shaders can be edited while the application is running: they are recompiled when saved, and every uniform that is not set by the code gets a control in the panel.

| Experiment | Showcases |
|---|---|
| `Triangle` | Buffers, vertex array, uniforms and shaders hot reload |
| `Compute` | Compute shader writing into a texture |
| `Shadows` | Shadow mapping with polygon offset clamp |
| `Deferred` | Deferred shading with multiple render targets |
| `DeferredReconstruction` | Deferred shading with the position rebuilt from the depth buffer |
| `Tessellation` | Tessellation shaders with distance based level of detail |
| `IndirectDraw` | GPU culling in a compute shader and multi draw indirect count |
| `Particles` | Particles simulated in a compute shader and drawn from a shader storage buffer |

<p align="center">
  <img src=".github/screenshots/shadows.png" alt="Shadows experiment" width="410">
  <img src=".github/screenshots/indirectdraw.png" alt="IndirectDraw experiment" width="410">
</p>

<p align="center">
  <img src=".github/screenshots/tessellation.png" alt="Tessellation experiment" width="410">
  <img src=".github/screenshots/compute.png" alt="Compute experiment" width="410">
</p>

<p align="center">
  <img src=".github/screenshots/particles.png" alt="Particles experiment" width="410">
  <img src=".github/screenshots/triangle.png" alt="Triangle experiment" width="410">
</p>

## Architecture
OpenSandbox is divided into 2 libraries and 1 application. `OpenSandboxGL` can be used without the framework.

### OpenSandboxGL
The OpenGL wrapper. It only depends on glad and GLM.

| Module | Role |
|---|---|
| `Debug` | Logging and assertions |
| `Settings` | Enumerations of the OpenGL settings |
| `Data` | Descriptors, pipeline state and results |
| `Context` | OpenGL driver |
| `Buffers` | Buffers, vertex array, framebuffer and renderbuffer |
| `Resources` | Textures, shader stages and shader programs |
| `Queries` | Timer and timestamp queries |

### OpenSandbox
The framework, built on top of `OpenSandboxGL`.

| Module | Role |
|---|---|
| `Windowing` | Windowing, built around [GLFW](https://github.com/glfw/glfw) |
| `UI` | UI, panels and uniform editor, built around [ImGui](https://github.com/ocornut/imgui) |
| `Core` | Application, sandbox and experiments |
| `Resources` | Shaders with hot reload, meshes and primitives |
| `Geometry` | Vertex |
| `Entities` | Camera |
| `Profiling` | CPU and GPU profilers |
| `Time` | Clock |

### Sandbox
The application, with one class per experiment.

## Dependencies
| Library | Use |
|---|---|
| [glad](https://github.com/Dav1dde/glad) | OpenGL functions loader |
| [GLFW](https://github.com/glfw/glfw) 3.4 | Windowing and inputs |
| [GLM](https://github.com/g-truc/glm) 1.0.1 | Mathematics |
| [ImGui](https://github.com/ocornut/imgui) 1.91.9 | GUI |
| [CMake](https://cmake.org/) | Project generation |

## Requirements
- Windows 10 or newer
- Visual Studio 2022 or newer
- CMake 3.20 or newer
- GPU supporting OpenGL 4.6

## Building From Sources
```powershell
git clone https://github.com/maxbrundev/OpenSandbox
cd OpenSandbox
.\Scripts\GenerateVisualStudioProject.bat # Generate project files for Visual Studio 2026
.\build\OpenSandbox.slnx # Open the solution in Visual Studio
```

OpenSandbox uses CMake to generate project files. To generate them, execute `GenerateVisualStudioProject.bat` located in the `Scripts` folder. By default, `GenerateVisualStudioProject.bat` generates project files for Visual Studio 2026 in the `build` folder. If you want to use Visual Studio 2022, you can execute it from the command line with an argument (e.g. `.\Scripts\GenerateVisualStudioProject.bat 2022`).

To build the OpenGL wrapper only, without the framework and its dependencies, generate with `-DOPENSANDBOX_BUILD_FRAMEWORK=OFF`.

## Licence
OpenSandbox is licenced under an MIT Licence.
