"""OpenSandbox 本地命令行，使用 Python 3.10+ 标准库。"""
import argparse
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
APPS = ROOT / "Sources/Applications"
BUILD = ROOT / "build/osb"
OUT = ROOT / "out"
EXAMPLE = "PirateBattle"
# 引擎只提供模板和库，外部工程保存在智能体当前工作区。
WORK = Path.cwd().resolve()
if WORK != ROOT:
    APPS = WORK
    BUILD = WORK / ".opensandbox/build"
    OUT = WORK / "out"


def catalog(folder, suffix):
    return {p.stem: p for p in sorted((ROOT / folder).glob("*" + suffix))
            if p.is_file() and not p.name.startswith("_")}


def project(name):
    if not re.fullmatch(r"[A-Za-z][A-Za-z0-9_]*", name) or Path(name).is_reserved():
        raise ValueError("项目名须以英文字母开头，只含字母、数字、下划线，且非保留名")
    if name.lower() == EXAMPLE.lower():
        return ROOT / "Sources/Applications" / EXAMPLE
    path = APPS / name
    if path.resolve().parent != APPS.resolve():
        raise ValueError("项目路径越界")
    return path


def execute(args, cwd=ROOT):
    # 编译信息走 stderr，stdout 留给智能体读取 JSON。
    subprocess.run(args, cwd=cwd, stdout=sys.stderr, check=True)


def build(app, config):
    cmake = shutil.which("cmake") or Path(os.environ["ProgramFiles"]) / "CMake/bin/cmake.exe"
    # 不同游戏隔离 CMake 缓存，避免互相加载对方的构建配置。
    directory = BUILD / app.name if WORK != ROOT else BUILD
    execute([cmake, "-S", ROOT, "-B", directory, "-DOSB_PORTABLE=ON",
             "-DOSB_APP_DIR:PATH=" + (app.as_posix() if WORK != ROOT else ""),
             "-DOPENSANDBOX_BUILD_FRAMEWORK=OFF", "-DOPENSANDBOX_BUILD_FLUID_TOOL=OFF",
             "-DCMAKE_BUILD_TYPE=" + config])
    execute([cmake, "--build", directory, "--config", config, "--target", app.name])
    exe = directory / "bin" / config / (app.name + ".exe")
    if not exe.is_file():
        raise FileNotFoundError(exe)
    return exe


def stage(app, exe, folder):
    # 每次使用新目录，避免旧资产混入发布包或覆盖正在运行的程序。
    folder.mkdir(parents=True, exist_ok=True)
    dest = Path(tempfile.mkdtemp(prefix=app.name + "-", dir=folder))
    shutil.copy2(exe, dest)
    shutil.copy2(ROOT / "LICENSE", dest / "OpenSandbox-LICENSE.txt")
    shutil.copytree(ROOT / "Sources/OpenSandboxRender/Shaders", dest / "RenderShaders")
    for name in ("Shaders", "Assets"):
        if (app / name).is_dir():
            shutil.copytree(app / name, dest / name)
    if app.name != EXAMPLE:
        resources = app / "Res" if (app / "Res").is_dir() else ROOT / "Res"
        shutil.copytree(resources, dest / "Res")
    return dest / exe.name


def main():
    parser = argparse.ArgumentParser(prog="osb")
    commands = parser.add_subparsers(dest="action", required=True)
    commands.add_parser("list")
    plugin = commands.add_parser("plugin")
    plugin.add_argument("name")
    plugin.add_argument("args", nargs=argparse.REMAINDER)
    for action in ("create", "build", "run", "preview", "publish", "import"):
        cmd = commands.add_parser(action)
        cmd.add_argument("project")
        if action == "import":
            cmd.add_argument("file", type=Path)
        elif action == "preview":
            cmd.add_argument("--frames", type=int, default=5)
            cmd.add_argument("--click", type=int, nargs=2, metavar=("X", "Y"))
            cmd.add_argument("--key", type=str.upper, choices=list("ABCDEFGHIJKLMNOPQRSTUVWXYZ"))
        elif action in ("build", "run"):
            cmd.add_argument("--debug", action="store_true")
    args = parser.parse_args()
    plugins = catalog("Plugins", ".py")
    if args.action == "list":
        projects = {p.parent.name for p in APPS.glob("*/CMakeLists.txt")
                    if WORK == ROOT or (p.parent / ".opensandbox-project").is_file()}
        return dict(example=EXAMPLE, projects=sorted(projects | {EXAMPLE}), workspace=WORK,
                    skills=list(catalog("Skills", ".md")), plugins=list(plugins))
    if args.action == "plugin":
        if args.name not in plugins:
            raise ValueError("未知插件，请先执行 list")
        # 仅在显式调用时加载用户插件，原样透传参数和返回码。
        sys.exit(subprocess.call([sys.executable, "-B", plugins[args.name], *args.args], cwd=WORK))

    app = project(args.project)
    if args.action == "create":
        reserved = "all all_build clean help install package run_tests zero_check edit_cache rebuild_cache glad glfw glm imgui fluidtoolonly piratebattle"
        if app.name.lower() in reserved.split() or (ROOT / "Sources" / app.name).exists():
            raise ValueError("保留项目名")
        shutil.copytree(ROOT / "Scripts/ApplicationTemplate", app)
        if WORK != ROOT:
            (app / ".opensandbox-project").touch()
        return dict(created=app)
    if WORK != ROOT and app.name != EXAMPLE and not (app / ".opensandbox-project").is_file():
        raise ValueError("当前工作区没有这个 OpenSandbox 游戏，请先执行 list")
    if not (app / "CMakeLists.txt").is_file():
        raise ValueError("项目不存在，请先执行 list")
    # 使用磁盘上的实际大小写，保证 CMake target 和示例识别一致。
    app = next(p for p in app.parent.iterdir() if p == app)
    if args.action == "import":
        if app.name.lower() == EXAMPLE.lower():
            raise ValueError("永久示例禁止导入，请创建新项目")
        assets = app / "Assets"
        assets.mkdir(exist_ok=True)
        if assets.resolve().parent != app:
            raise ValueError("资源路径越界")
        target = assets / args.file.name
        with args.file.open("rb") as source, target.open("xb") as output:
            shutil.copyfileobj(source, output)
        return dict(imported=target)

    exe = build(app, "Debug" if getattr(args, "debug", False) else "Release")
    if args.action == "build":
        return dict(binary=exe)
    if args.action == "publish":
        return dict(executable=stage(app, exe, OUT / "publish"))
    exe = stage(app, exe, BUILD / "sessions")
    log = exe.with_suffix(".log")
    with log.open("wb") as stream:
        if args.action == "run":
            process = subprocess.Popen([exe], cwd=exe.parent, stdout=stream, stderr=stream)
            return dict(pid=process.pid, log=log, executable=exe)
        if not 5 <= args.frames <= 3600:
            raise ValueError("预览帧数范围 5 到 3600")
        x, y = args.click or (-1, -1)
        try:
            subprocess.run([exe, "--osb-preview", str(args.frames), str(x), str(y), args.key or "-"],
                           cwd=exe.parent, stdout=stream, stderr=stream, check=True, timeout=90)
        except subprocess.SubprocessError as error:
            raise RuntimeError(f"{error} 日志 {log}") from error
    image = exe.parent / "preview.bmp"
    state = exe.parent / "state.json"
    if not image.exists() or not state.exists():
        raise RuntimeError(f"未收到预览数据，检查项目入口和日志 {log}")
    return dict(image=image, log=log, state=json.loads(state.read_text()))


if __name__ == "__main__":
    try:
        print(json.dumps(main(), default=str))
    except (OSError, ValueError, RuntimeError, subprocess.SubprocessError) as error:
        print(json.dumps({"error": str(error)}))
        sys.exit(1)
