# SnowMountain

地形、岩石和地标由程序生成，路线和高度均为虚构。风声、脚步和呼吸采用实时噪声合成。

地表采用 Poly Haven 的 [CC0](https://polyhaven.com/license) 材质，使用 1K 漫反射和 OpenGL 法线贴图，格式由 JPEG 转为 PNG。

- [Snow 02](https://polyhaven.com/a/snow_02)
- [Rock Face 03](https://polyhaven.com/a/rock_face_03)
- [Aerial Grass Rock](https://polyhaven.com/a/aerial_grass_rock) 草地漫反射

第一阶段场景使用以下同属 Poly Haven 的 [CC0 素材](https://polyhaven.com/license)。模型为游戏内程序生成，植被取自扫描资产的纹理通道。

- 雾杉峰使用 [Forest Leaves 03](https://polyhaven.com/a/forest_leaves_03)、[Mossy Rock](https://polyhaven.com/a/mossy_rock) 和 [Rainforest Trail](https://polyhaven.com/a/rainforest_trail)。
- 竹林入口石径使用 [Monastery Stone Floor](https://polyhaven.com/a/monastery_stone_floor) 的 2K OpenGL 法线和漫反射亮度，合并在 grove_stone.png 中。
- 银脊山使用 [Leafy Grass](https://polyhaven.com/a/leafy_grass)、[Rocky Trail](https://polyhaven.com/a/rocky_trail) 和 [Alps Field](https://polyhaven.com/a/alps_field)。
- 两地共用 [Bark Brown 02](https://polyhaven.com/a/bark_brown_02) 和 [Kloofendal 48d Partly Cloudy Pure Sky](https://polyhaven.com/a/kloofendal_48d_partly_cloudy_puresky)。
- 植被图集使用 [Jacaranda Tree](https://polyhaven.com/a/jacaranda_tree)、[Fern 02](https://polyhaven.com/a/fern_02)、[Fir Tree 01](https://polyhaven.com/a/fir_tree_01)、[Island Tree 01](https://polyhaven.com/a/island_tree_01)、[Flower Gazania](https://polyhaven.com/a/flower_gazania)。
- 地表法线图的透明通道存放粗糙度。植被图集包含颜色、透明度和 OpenGL 法线。天空及水面倒影使用缩小的全景贴图。

摄影模式的单反机身与手套素材 `field_camera.png` 使用 OpenAI 图像生成工具制作，背屏实时显示游戏画面。

界面使用 [Noto Sans SC](https://github.com/google/fonts/tree/main/ofl/notosanssc) 的 550 字重子集。字体版权和 SIL Open Font License 见 SnowMountain/Data/OFL.txt。
游戏使用 raylib，许可见 raylib-LICENSE.txt。

选山、补给站及出发前菜单使用独立绘制的 SVG 插画和图标。矢量图读取与光栅化使用 [NanoSVG](https://github.com/memononen/nanosvg/tree/239e102ec2c691f2902e20ace2ed36ee4a35cfe6)，版权归 Mikko Mononen 所有。源码及许可保留在 vendor/nanosvg。
