"""后台转换单个 FBX 为 OBJ，输出到新目录。"""
import argparse
import json
from pathlib import Path
import subprocess
import tempfile

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("file", type=Path)
parser.add_argument("--blender", default="blender", help="blender.exe 路径")
args = parser.parse_args()
source = args.file.resolve(strict=True)
if source.suffix.lower() != ".fbx":
    parser.error("仅支持 FBX")
cache = Path("out/assets")
cache.mkdir(parents=True, exist_ok=True)
target = Path(tempfile.mkdtemp(dir=cache)).resolve() / (source.stem + ".obj")
# 路径作为独立参数传入，不拼入 Python 源码。
script = """
import bpy, sys
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=sys.argv[-2])
bpy.ops.wm.obj_export(filepath=sys.argv[-1])
"""
with target.with_suffix(".log").open("wb") as log:
    subprocess.run([args.blender, "--background", "--factory-startup", "--disable-autoexec",
                    "--python-exit-code", "1", "--python-expr", script, "--", source, target],
                   stdout=log, stderr=subprocess.STDOUT, check=True)
print(json.dumps({"file": str(target.resolve(strict=True))}))
