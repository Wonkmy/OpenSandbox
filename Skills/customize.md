# 自定义技能和插件

- 在 Skills 下增删改 UTF-8 Markdown，例如 racing.md。首行写适用场景，正文写项目约定和操作步骤。新增文档由主 Skill 根据目录选择。修改后让智能体重新读取对应文档。
- 在 Plugins 下增删改 Python 文件，文件名就是命令名。以下代码保存为 Plugins/local.py 即可调用。下划线开头的文件供内部复用，不对外注册。
- 两类文件均直接放在对应目录第一层。删除或改名会改变 list 结果，无需改注册表。替换内置插件可保留命令名和参数，改变用法时同步调整相关技能文档。

```python
import json
from pathlib import Path

print(json.dumps([p.name for p in Path("Res").glob("*.fbx")]))
```

```powershell
python CLI/osb.py list
python CLI/osb.py plugin local
```

CLI 用当前 Python 在仓库根目录启动插件，透传参数与退出码。建议 stdout 输出 JSON，错误写 stderr，失败返回非零。插件有本地进程权限，仅运行已信任的代码。list 只读取文件名。
