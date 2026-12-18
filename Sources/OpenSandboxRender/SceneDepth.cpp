#include "SceneDepth.h"
#include <glad/glad.h>

void OpenSandbox::Render::SceneDepth::Capture(int x, int y, uint32_t width, uint32_t height)
{
    if (width != texture.GetWidth() || height != texture.GetHeight())
    {
        texture.Resize(width, height);
    }
    // 按目标纹理格式复制深度，保留原深度缓冲继续做水面遮挡测试。
    glCopyTextureSubImage2D(texture.GetID(), 0, 0, 0, x, y, width, height);
}
