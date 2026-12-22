import json
import urllib.request


def request(url):
    return urllib.request.Request(url, headers={
        "User-Agent": "OpenSandbox/0.1 (https://github.com/Wonkmy/OpenSandbox; desktop game assets)"
    })


def read_json(url):
    with urllib.request.urlopen(request(url), timeout=30) as response:
        return json.load(response)
