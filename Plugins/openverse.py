"""按 CC0 标签搜索图像、音乐或音效，保留原始来源供复核。"""
import argparse
import json
from urllib.parse import urlencode
from _web import read_json

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("kind", choices=["images", "audio"])
parser.add_argument("query")
args = parser.parse_args()
params = urlencode({"q": args.query, "license": "cc0", "page_size": 10})
data = read_json(f"https://api.openverse.org/v1/{args.kind}/?{params}")
fields = ["title", "creator", "license", "license_url", "foreign_landing_url", "url"]
print(json.dumps([{k: item.get(k) for k in fields} for item in data["results"]
                  if item.get("license") == "cc0"]))
