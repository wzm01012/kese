#pragma once
#include <string>
#include <vector>
#include "core/Params.h"
#include "gfx/RenderTargets.h"
#include "gfx/Scene.h"
#include "gfx/Shader.h"
#include "gfx/ShadowMap.h"
#include "gfx/Texture.h"

namespace kese {

// 固定渲染队列：
// 阴影 → Opaque(写全部 MRT) → Transparent(远到近/关深度写/不写 MRT)
// → 全屏描边 → FXAA → 色阶/暗角 → 上屏（ImGui 在最后，不进后处理）
// flat 调试模式：跳过描边、色阶、暗角，只保留 FXAA，保持纯色对照
class Pipeline {
public:
    bool init(const std::string& shaderDir);
    void shutdown();

    void render(const SceneView& scene, int width, int height, const GameParams& params);
    void present(int fbWidth, int fbHeight) const;
    bool savePng(const std::string& path) const;

    const RenderTargets& targets() const { return mTargets; }
    int drawCalls() const { return mDrawCalls; }
    int triangles() const { return mTriangles; }
    float cpuSubmitMs() const { return mCpuMs; }
    const ShadowMap& shadowMap() const { return mShadow; }
    GLuint finalFbo() const { return mFinalFbo; }        // 0 = 兼容渲染直接画在默认帧缓冲
    GLuint finalTexture() const { return mFinalTex; }
    bool safeMode() const { return mSafeMode; }

private:
    struct CameraBlock {
        glm::mat4 view{1.0f};
        glm::mat4 proj{1.0f};
        glm::mat4 viewProj{1.0f};
        glm::mat4 lightViewProj{1.0f};
        glm::vec4 cameraPos{0.0f};
        glm::vec4 lightDir{0.0f};
        glm::vec4 lightColor{1.0f};
        glm::vec4 camParams{0.0f};
    };

    struct MaterialBlock {
        glm::mat4 model{1.0f};
        glm::mat4 normalMat{1.0f};
        glm::vec4 baseColor{1.0f};
        glm::vec4 matParams{0.0f};
        glm::vec4 matParams2{0.0f};   // x = PBR 开关, yz = 粗糙度/金属度倍率, w = 法线强度
        glm::vec4 anim{0.0f};         // V1.10.42：x=走路相位 y=攻击权重 z=受击权重 w=体型档
        glm::vec4 animSeg{0.0f, 1.0f, 0.52f, 0.0f};   // 脚底 Y / 局部身高 / 髋部比例
    };

    void uploadCameraBlock(const CameraBlock& block);
    void uploadMaterial(const RenderObject& obj);
    void drawObjects(const std::vector<RenderObject>& objects);
    void drawShadowCasters(const std::vector<RenderObject>& objects);
    void drawViewmodel(const SceneView& scene, Shader& surface, const GameParams& params);
    void drawFullscreen() const;
    glm::mat4 computeLightMatrix(const SceneView& scene) const;
    void renderSafe(const SceneView& scene, int width, int height, const GameParams& params);
    void checkGl(const char* stage) const;

    RenderTargets mTargets;
    ShadowMap mShadow;
    Texture mWhite;   // 无贴图物体的默认 1x1 白图（保证旧平色路径逐像素不变）
    Texture mFlatNormal;   // 默认 1x1 平法线 (0.5,0.5,1)
    Texture mNeutralSpec;  // 默认 1x1 高光 (R=粗糙 1, G=金属 0)
    Texture mBlack;        // 默认 1x1 黑（自发光）
    Shader mToon;
    Shader mFlat;
    Shader mTransparent;
    Shader mShadowPass;
    Shader mOutline;
    Shader mFxaa;
    Shader mGrade;
    Shader mPresent;
    Shader mBloomBright;   // V1.10.39
    Shader mBloomBlur;
    Shader mSky;           // V1.10.39：程序化天空

    GLuint mCameraUbo = 0;
    GLuint mMaterialUbo = 0;
    GLuint mEmptyVao = 0;

    GLuint mFinalFbo = 0;   // 最终上屏/截图的源 FBO（toon: grade，flat: fxaa）
    GLuint mFinalTex = 0;   // 对应纹理，上屏用全屏 quad 拷贝（不用 glBlitFramebuffer）
    bool mSafeMode = false;
    mutable bool mWarnedTargets = false;

    int mDrawCalls = 0;
    int mTriangles = 0;
    float mCpuMs = 0.0f;
    float mTime = 0.0f;
    mutable int mOutWidth = 0;
    mutable int mOutHeight = 0;
};

} // namespace kese
