#include "gfx/RenderTargets.h"
#include "core/Log.h"
#include "core/Profiler.h"

#include <algorithm>

namespace kese {

GLuint RenderTargets::createTexture(GLenum internalFormat, GLenum format, GLenum type, int w, int h) {
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(internalFormat), w, h, 0, format, type, nullptr);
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
    const GLuint textures[] = {colorTex, normalTex, depthTex, outlineTex, fxaaTex, gradeTex, bloomTexA, bloomTexB};
    for (GLuint t : textures) {
        if (t) glDeleteTextures(1, &t);
    }
    colorTex = normalTex = depthTex = outlineTex = fxaaTex = gradeTex = bloomTexA = bloomTexB = 0;

    const GLuint fbos[] = {mrtFbo, outlineFbo, fxaaFbo, gradeFbo, bloomFboA, bloomFboB};
    for (GLuint f : fbos) {
        if (f) glDeleteFramebuffers(1, &f);
    }
    mrtFbo = outlineFbo = fxaaFbo = gradeFbo = bloomFboA = bloomFboB = 0;

    if (mDepthRb) {
        glDeleteRenderbuffers(1, &mDepthRb);
        mDepthRb = 0;
    }
    mWidth = mHeight = 0;
    mBloomW = mBloomH = 0;
}

bool RenderTargets::ensureSize(int width, int height) {
    if (width <= 0 || height <= 0) return false;
    if (width == mWidth && height == mHeight && mrtFbo != 0) return true;

    // 渲染目标（重新）创建：一整条 MRT 链的纹理/帧缓冲分配，属于典型卡顿点，单独计时
    ScopedStage stage("rt-create");
    destroy();
    mWidth = width;
    mHeight = height;

    // —— 主 MRT：颜色 / 视空间法线 / 线性深度 ——
    colorTex = createTexture(GL_RGBA16F, GL_RGBA, GL_FLOAT, mWidth, mHeight);
    normalTex = createTexture(GL_RGBA16F, GL_RGBA, GL_FLOAT, mWidth, mHeight);
    depthTex = createTexture(GL_R32F, GL_RED, GL_FLOAT, mWidth, mHeight);

    glGenRenderbuffers(1, &mDepthRb);
    glBindRenderbuffer(GL_RENDERBUFFER, mDepthRb);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, mWidth, mHeight);
    glBindRenderbuffer(GL_RENDERBUFFER, 0);

    glGenFramebuffers(1, &mrtFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, mrtFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colorTex, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, normalTex, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT2, GL_TEXTURE_2D, depthTex, 0);
    // 深度 RBO 是 DEPTH_COMPONENT24（只有深度）：必须挂到 GL_DEPTH_ATTACHMENT。
    // 之前挂 GL_DEPTH_STENCIL_ATTACHMENT 会让 glClearBufferfi(DEPTH_STENCIL) 在严格驱动上
    // 返回 GL_INVALID_OPERATION，深度清不掉 → 场景整片过不了深度测试（表现为只剩 HUD 的黑屏）。
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, mDepthRb);
    const GLenum attachments[3] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1, GL_COLOR_ATTACHMENT2};
    glDrawBuffers(3, attachments);
    if (!checkFbo("MRT")) return false;

    // —— 描边输出 ——
    outlineTex = createTexture(GL_RGBA16F, GL_RGBA, GL_FLOAT, mWidth, mHeight);
    glGenFramebuffers(1, &outlineFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, outlineFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, outlineTex, 0);
    if (!checkFbo("outline")) return false;

    // —— FXAA 输出 ——
    fxaaTex = createTexture(GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, mWidth, mHeight);
    glGenFramebuffers(1, &fxaaFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fxaaFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, fxaaTex, 0);
    if (!checkFbo("fxaa")) return false;

    // —— 色阶/暗角输出（最终上屏图）——
    gradeTex = createTexture(GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, mWidth, mHeight);
    glGenFramebuffers(1, &gradeFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, gradeFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, gradeTex, 0);
    if (!checkFbo("grade")) return false;

    // —— V1.10.39：bloom 半分辨率乒乓图 ——
    mBloomW = std::max(1, mWidth / 2);
    mBloomH = std::max(1, mHeight / 2);
    bloomTexA = createTexture(GL_RGBA16F, GL_RGBA, GL_FLOAT, mBloomW, mBloomH);
    glGenFramebuffers(1, &bloomFboA);
    glBindFramebuffer(GL_FRAMEBUFFER, bloomFboA);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, bloomTexA, 0);
    if (!checkFbo("bloomA")) return false;

    bloomTexB = createTexture(GL_RGBA16F, GL_RGBA, GL_FLOAT, mBloomW, mBloomH);
    glGenFramebuffers(1, &bloomFboB);
    glBindFramebuffer(GL_FRAMEBUFFER, bloomFboB);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, bloomTexB, 0);
    if (!checkFbo("bloomB")) return false;

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    logInfo("渲染目标重建：%dx%d（MRT: 颜色/法线/线性深度，MSAA=1x，bloom %dx%d）", mWidth, mHeight, mBloomW, mBloomH);
    return true;
}

} // namespace kese
