"""检索 Poly Haven 资源，按 ID 下载 1K 漫反射贴图到本地缓存。"""
import argparse
import json
from pathlib import Path
import re
from urllib.parse import urlsplit
from urllib.request import urlopen
from _web import read_json, request

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("action", choices=["search", "texture"])
parser.add_argument("value")
args = parser.parse_args()
base = "https://api.polyhaven.com/"
if args.action == "search":
    results = []
    for key, asset in read_json(base + "assets").items():
        words = [key, asset["name"], *asset.get("tags", [])]
        if args.value.casefold() in " ".join(words).casefold():
            results.append(dict(id=key, name=asset["name"], type=asset["type"],
                                source="https://polyhaven.com/a/" + key, license="CC0"))
    print(json.dumps(results[:20]))
else:
    key = args.value
    if not re.fullmatch("[a-zA-Z0-9_-]+", key):
        parser.error("资源 ID 无效")
    files = read_json(base + "files/" + key)
    entry = files.get("Diffuse", {}).get("1k", {}).get("jpg")
    if not entry:
        parser.error("该资源没有 1K JPG 漫反射贴图")
    url = entry["url"]
    parts = urlsplit(url)
    if parts.scheme != "https" or parts.hostname != "dl.polyhaven.org":
        parser.error("未知下载地址")
    cache = Path("out/assets")
    cache.mkdir(parents=True, exist_ok=True)
    target = cache / (key + "_diff_1k.jpg")
    record = dict(provider="Poly Haven", source="https://polyhaven.com/a/" + key,
                  license="CC0", url=url, file=target.name)
    with urlopen(request(url), timeout=30) as response:
        data = response.read(16 * 1024 * 1024 + 1)
    if not data.startswith(b"\xff\xd8") or len(data) != entry["size"] or len(data) > 16 * 1024 * 1024:
        parser.error("下载内容或大小异常")
    with target.open("xb") as stream:
        stream.write(data)
    with target.with_suffix(".json").open("x", encoding="utf-8") as stream:
        json.dump(record, stream, indent=2)
    print(json.dumps(record))
