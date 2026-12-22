# 预览、输入和错误定位

仅在允许执行时使用。preview 启动一个新隐藏窗口，在最后一帧交换缓冲之前读取画面，随后退出。需要可用的图形环境。

```powershell
python CLI/osb.py preview PirateBattle
python CLI/osb.py preview PirateBattle --frames 120 --click 640 450 --key W
```

先查看首张 BMP，再用截图中按钮的实际坐标替换示例坐标。点击使用 ImGui 窗口坐标，左上角为原点，注意显示缩放。第 3 帧按下左键，第 4 帧释放，第 5 帧起按住一个英文字母。模拟步长 1/60 秒，支持 5 到 3600 帧，超时 90 秒。每次从初始状态开始，仅影响 ImGui 输入。

读取返回的 image、log、state。drawCalls 和 triangles 来自渲染驱动，不能用来推断游戏胜负或真实帧率。若画面空白，先检查日志中的模型和着色器路径，再检查镜头及绘制时机。若编译失败，优先看 stderr 中第一处编译或链接错误。
