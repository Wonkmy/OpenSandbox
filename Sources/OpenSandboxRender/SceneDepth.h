#pragma once
#include <OpenSandbox/Resources/Texture2D.h>

namespace OpenSandbox::Render
{
    class SceneDepth
    {
    public:
        // 在不透明物体绘制完成后，截取当前单采样读帧缓冲的视口。
        void Capture(int x, int y, uint32_t width, uint32_t height);
        const Resources::Texture2D& Texture() const { return texture; }

    private:
        Resources::Texture2D texture{1, 1, Settings::EInternalFormat::DEPTH24, false, "Scene depth"};
    };
}
