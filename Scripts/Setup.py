"""Windows 用户级 Skill 入口。安装不复制引擎，也不执行插件。"""
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
os.chdir(ROOT)
targets = {
    "Codex": Path.home() / ".agents/skills",
    "Claude Code": Path(os.environ.get("CLAUDE_CONFIG_DIR") or Path.home() / ".claude") / "skills",
}
# 旧入口仅用于识别未经修改的 v1 安装。
legacy = f"""---
name: opensandbox
description: 用 OpenSandbox 创建、修改、预览和发布 Windows 桌面游戏，处理 CC0 素材或参考 PirateBattle。
---

<!-- OpenSandbox managed entry v1 -->
引擎根目录为 {ROOT.as_posix()}
先读取该目录的 SKILL.md，按其中的说明选择 Skills 和 Plugins。
所有引擎命令均以该目录为工作目录。若当前项目与目标不一致，先向用户说明并停止。
"""
entry = f"""---
name: opensandbox
description: 使用 OpenSandbox 做游戏。用户描述想法后，在当前工作区创建、修改、运行或打包 Windows 游戏。
---

<!-- OpenSandbox managed entry v2 -->
引擎根目录为 {ROOT.as_posix()}
读取该目录的 SKILL.md 和按需使用的 Skills 文档。保持用户当前工作区，禁止切换到引擎目录。
在 PowerShell 中用以下命令查看项目，后续只替换末尾的 list 子命令：

    & '{Path(sys.executable).as_posix().replace("'", "''")}' '{ROOT.as_posix().replace("'", "''")}/CLI/osb.py' list

新游戏写入当前工作区的独立子目录。不要要求用户打开引擎、手动执行命令或编辑代码。
"""


def check():
    print("引擎目录", ROOT)
    missing = []
    print("Python", sys.version.split()[0])
    if sys.version_info < (3, 10):
        missing.append("Python 3.10+")
    cmake = shutil.which("cmake")
    version = subprocess.check_output([cmake, "--version"], text=True).splitlines()[0] if cmake else ""
    print(version or "未找到 CMake")
    match = re.search(r"(\d+)\.(\d+)", version)
    if not match or tuple(map(int, match.groups())) < (3, 20):
        missing.append("CMake 3.20+")
    # 普通桌面环境通常没有把 cl.exe 放在 PATH 中。
    compiler = shutil.which("cl")
    vswhere = Path(os.environ.get("ProgramFiles(x86)", "")) / "Microsoft Visual Studio/Installer/vswhere.exe"
    if not compiler and vswhere.is_file():
        compiler = subprocess.check_output([
            vswhere, "-latest", "-products", "*", "-requires",
            "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-property", "installationPath",
            "-utf8"], encoding="utf-8").strip()
    print("MSVC", compiler or "未检测到，请检查 Visual Studio 的桌面 C++ 工作负载和 Windows SDK")
    for name in ("SKILL.md", "CLI/osb.py", "CMakeLists.txt", "Scripts/ApplicationTemplate/main.cpp",
                 "Sources/Applications/PirateBattle/main.cpp", "Dependencies/glfw/CMakeLists.txt"):
        if not (ROOT / name).is_file():
            missing.append(name)
    if missing:
        raise ValueError("缺少 " + ", ".join(missing))
    print("技能", [f.stem for f in sorted(Path("Skills").glob("*.md"))])
    print("插件", [f.stem for f in sorted(Path("Plugins").glob("*.py")) if not f.name.startswith("_")])
    if not compiler:
        print("警告：仍可注册技能，编译游戏前需准备 C++20 工具链。")


def register(install):
    conflicts = []
    for name, base in targets.items():
        folder = base / "opensandbox"
        path = folder / "SKILL.md"
        # 只处理本安装位置生成且未经编辑的入口，保留其他文件和链接。
        if folder.resolve() != base.resolve() / "opensandbox" or path.is_symlink():
            conflicts.append(str(path))
            continue
        if path.exists():
            if not path.is_file() or path.read_bytes() not in (entry.encode("utf-8"), legacy.encode("utf-8")):
                conflicts.append(str(path))
                continue
            if install:
                if path.read_bytes() == legacy.encode("utf-8"):
                    path.write_bytes(entry.encode("utf-8"))
                print(name, "已安装", path)
            else:
                path.unlink()
                if not any(folder.iterdir()):
                    folder.rmdir()
                print(name, "已卸载", path)
        elif install:
            if folder.exists() and (not folder.is_dir() or any(folder.iterdir())):
                conflicts.append(str(folder))
                continue
            folder.mkdir(parents=True, exist_ok=True)
            with path.open("xb") as stream:
                stream.write(entry.encode("utf-8"))
            print(name, "已安装", path)
        else:
            print(name, "未安装")
    if conflicts:
        raise ValueError("以下位置已有其他内容或链接，已跳过，请手动核对：\n" + "\n".join(conflicts))
    print("请在智能体中重新打开会话。")


def update():
    # 仅允许当前仓库的跟踪分支快进，冲突时不重置、不暂存、不清理。
    if not (ROOT / ".git").exists():
        raise ValueError("ZIP 版请下载新版并解压到新目录，按 README 迁移自定义文件。")
    if not shutil.which("git"):
        raise ValueError("未找到 Git")
    branch = subprocess.check_output(["git", "branch", "--show-current"], text=True).strip()
    remote = subprocess.run(["git", "config", "--get", f"branch.{branch}.remote"],
                            capture_output=True, text=True).stdout.strip()
    if not branch or not remote:
        raise ValueError("当前分支没有跟踪远端，请先配置 upstream。")
    subprocess.run(["git", "fetch", "--", remote], check=True)
    subprocess.run(["git", "merge", "--ff-only", "--no-autostash", "--no-overwrite-ignore",
                    "@{upstream}"], check=True)
    print("Git 更新完成。新会话会读取当前目录的技能和插件。")


if __name__ == "__main__":
    try:
        action = sys.argv[1] if len(sys.argv) == 2 else ""
        if action in ("check", "install"):
            check()
            if action == "install":
                register(True)
        elif action == "uninstall":
            register(False)
        elif action == "update":
            update()
        else:
            raise ValueError("请选择 check / install / uninstall / update")
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        print("操作未全部完成：", error)
        sys.exit(1)
