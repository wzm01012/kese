#include "gfx/ShadowMap.h"
#include "core/Log.h"

namespace kese {

bool ShadowMap::init(int size) {
    mSize = size;
    glGenTextures(1, &mDepthTex);
    glBindTexture(GL_TEXTURE_2D, mDepthTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, mSize, mSize, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    const float border[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, border);
    glBindTexture(GL_TEXTURE_2D, 0);

    glGenFramebuffers(1, &mFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, mFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, mDepthTex, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (status != GL_FRAMEBUFFER_COMPLETE) {
        logError("阴影图帧缓冲不完整 status=0x%04X", status);
        return false;
    }
    logInfo("阴影图就绪：%dx%d（硬边，无 PCF）", mSize, mSize);
    return true;
}

void ShadowMap::destroy() {
    if (mFbo) glDeleteFramebuffers(1, &mFbo);
    if (mDepthTex) glDeleteTextures(1, &mDepthTex);
    mFbo = mDepthTex = 0;
    mSize = 0;
}

void ShadowMap::bindForWrite() const {
    glBindFramebuffer(GL_FRAMEBUFFER, mFbo);
    glViewport(0, 0, mSize, mSize);
}

} // namespace kese
