#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>

namespace kese {

// 单张平行光阴影图：硬边，不做 PCF
class ShadowMap {
public:
    bool init(int size = 2048);
    void destroy();
    void bindForWrite() const;
    GLuint texture() const { return mDepthTex; }
    int size() const { return mSize; }
    const glm::mat4& lightMatrix() const { return mLightMatrix; }
    void setLightMatrix(const glm::mat4& m) { mLightMatrix = m; }

private:
    GLuint mFbo = 0;
    GLuint mDepthTex = 0;
    int mSize = 0;
    glm::mat4 mLightMatrix{1.0f};
};

} // namespace kese
