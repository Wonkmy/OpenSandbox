"""检索公开参考项目，只返回元数据。"""
import argparse
import json
from urllib.parse import urlencode
from _web import read_json

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("query", help="例如 ship physics language:C++ license:mit")
args = parser.parse_args()
params = urlencode({"q": args.query, "per_page": 8})
data = read_json("https://api.github.com/search/repositories?" + params)
print(json.dumps([dict(name=item["full_name"], url=item["html_url"],
                       license=(item.get("license") or {}).get("spdx_id"),
                       description=item["description"]) for item in data["items"]]))
