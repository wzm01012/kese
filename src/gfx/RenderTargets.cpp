#include "gfx/RenderTargets.h"
#include "core/Log.h"
#include "core/Profiler.h"

namespace kese {

GLuint RenderTargets::createTexture(GLenum internalFormat, GLenum format, GLenum type) {
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(internalFormat), mWidth, mHeight, 0, format, type, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    return tex;
}

bool RenderTargets::checkFbo(const char* tag) const {
    const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (status != GL_FRAMEBUFFER_COMPLETE) {
        logError("帧缓冲不完整 (%s) status=0x%04X", tag, status);
        return false;
    }
    return true;
}

void RenderTargets::destroy() {
    const GLuint textures[] = {colorTex, fxaaTex, gradeTex};
    for (GLuint t : textures) {
        if (t) glDeleteTextures(1, &t);
    }
    colorTex = fxaaTex = gradeTex = 0;

    const GLuint fbos[] = {sceneFbo, fxaaFbo, gradeFbo};
    for (GLuint f : fbos) {
        if (f) glDeleteFramebuffers(1, &f);
    }
    sceneFbo = fxaaFbo = gradeFbo = 0;

    if (mDepthRb) {
        glDeleteRenderbuffers(1, &mDepthRb);
        mDepthRb = 0;
    }
    mWidth = mHeight = 0;
}

bool RenderTargets::ensureSize(int width, int height) {
    if (width <= 0 || height <= 0) return false;
    if (width == mWidth && height == mHeight && sceneFbo != 0) return true;

    // 渲染目标（重新）创建：整条后处理链的纹理/帧缓冲分配，属于典型卡顿点，单独计时
    ScopedStage stage("rt-create");
    destroy();
    mWidth = width;
    mHeight = height;

    // —— 场景颜色（Opaque + Transparent 都画在这里）——
    colorTex = createTexture(GL_RGBA16F, GL_RGBA, GL_FLOAT);

    glGenRenderbuffers(1, &mDepthRb);
    glBindRenderbuffer(GL_RENDERBUFFER, mDepthRb);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, mWidth, mHeight);
    glBindRenderbuffer(GL_RENDERBUFFER, 0);

    glGenFramebuffers(1, &sceneFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, sceneFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colorTex, 0);
    // 深度 RBO 是 DEPTH_COMPONENT24（只有深度）：必须挂到 GL_DEPTH_ATTACHMENT。
    // 之前挂 GL_DEPTH_STENCIL_ATTACHMENT 会让 glClearBufferfi(DEPTH_STENCIL) 在严格驱动上
    // 返回 GL_INVALID_OPERATION，深度清不掉 → 场景整片过不了深度测试（表现为只剩 HUD 的黑屏）。
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, mDepthRb);
    const GLenum attachments[1] = {GL_COLOR_ATTACHMENT0};
    glDrawBuffers(1, attachments);
    if (!checkFbo("scene")) return false;

    // —— FXAA 输出 ——
    fxaaTex = createTexture(GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE);
    glGenFramebuffers(1, &fxaaFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fxaaFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, fxaaTex, 0);
    if (!checkFbo("fxaa")) return false;

    // —— 调色/暗角输出（最终上屏图）——
    gradeTex = createTexture(GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE);
    glGenFramebuffers(1, &gradeFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, gradeFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, gradeTex, 0);
    if (!checkFbo("grade")) return false;

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    logInfo("渲染目标重建：%dx%d（场景颜色 + FXAA + 调色，MSAA=1x）", mWidth, mHeight);
    return true;
}

} // namespace kese
