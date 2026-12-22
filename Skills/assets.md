# CC0 资源和公开代码

先检查项目 Assets，再按需查询外部来源。逐项核对来源页、作者和许可，保留记录。缺少明确许可的素材先使用占位资源。以下命令按需选择，先用 list 确认插件仍然存在。

```powershell
python CLI/osb.py plugin openverse audio "ocean waves"
python CLI/osb.py plugin openverse images "pirate flag"
python CLI/osb.py plugin polyhaven search wood
python CLI/osb.py plugin polyhaven texture concrete_floor_01
python CLI/osb.py import Harbor out/assets/concrete_floor_01_diff_1k.jpg
python CLI/osb.py import Harbor out/assets/concrete_floor_01_diff_1k.json
python CLI/osb.py plugin github "ship physics language:C++ license:mit"
python CLI/osb.py plugin blender Res/Hero_01.fbx
```

- Openverse 返回 CC0 候选及原始链接。核对来源后下载音效、音乐或图片。网络搜索失败时说明原因，可继续使用本地文件。
- [Poly Haven](https://polyhaven.com/our-api) 类型 0、1、2 分别为 HDRI、贴图、模型。texture 仅下载 1K JPG 漫反射贴图及来源 JSON，已有文件可直接复用。
- Blender 插件要求可调用 blender 或传 --blender 指定路径，使用后台模式导出静态 OBJ。骨骼动画保留 FBX。检查 MTL 和关联贴图的相对路径。
- import 每次复制一个文件到项目 Assets，不覆盖同名资源。模型的材质、纹理和许可需一起导入。导入后在场景代码中显式引用。
- GitHub 搜索只返回仓库摘要。先读 LICENSE 和目标文件，优先参考玩法思路，记录使用的版本和来源。不要运行下载项目的脚本。
