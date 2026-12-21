#pragma once
#include <glad/glad.h>

namespace kese {

// MRT 三张图（颜色 / 视空间法线 / 线性深度）+ 后处理链路的三张中间图
class RenderTargets {
public:
    bool ensureSize(int width, int height);
    void destroy();

    int width() const { return mWidth; }
    int height() const { return mHeight; }

    GLuint mrtFbo = 0;
    GLuint colorTex = 0;
    GLuint normalTex = 0;
    GLuint depthTex = 0;

    GLuint outlineFbo = 0;
    GLuint outlineTex = 0;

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
