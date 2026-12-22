#pragma once
#include <glad/glad.h>

namespace kese {

// 场景颜色图（单附件）+ 后处理链路的两张中间图（FXAA / 调色·暗角）
class RenderTargets {
public:
    bool ensureSize(int width, int height);
    void destroy();

    int width() const { return mWidth; }
    int height() const { return mHeight; }

    GLuint sceneFbo = 0;
    GLuint colorTex = 0;

    GLuint fxaaFbo = 0;
    GLuint fxaaTex = 0;

    GLuint gradeFbo = 0;
    GLuint gradeTex = 0;

private:
    GLuint createTexture(GLenum internalFormat, GLenum format, GLenum type);
    bool checkFbo(const char* tag) const;

    int mWidth = 0;
    int mHeight = 0;
    GLuint mDepthRb = 0;
};

} // namespace kese
