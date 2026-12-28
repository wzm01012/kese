#include "gfx/Pipeline.h"
#include "core/Log.h"
#include "core/Profiler.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <vector>
#include <glm/gtc/matrix_inverse.hpp>
#include <glm/gtc/type_ptr.hpp>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

namespace kese {
namespace {
constexpr GLuint kCameraBinding = 0;
constexpr GLuint kMaterialBinding = 1;
constexpr GLuint kAlbedoBinding = 3;   // 0=阴影图 / 1,2=描边输入，贴图放 3 号单元避免互相覆盖
constexpr GLuint kNormalBinding = 4;   // V1.10.39：武器法线 / 高光 / 自发光
constexpr GLuint kSpecBinding = 5;
constexpr GLuint kEmissiveBinding = 6;
} // namespace

bool Pipeline::init(const std::string& shaderDir) {
    const std::string dir = shaderDir + "/";
    if (!mToon.loadFromFiles(dir + "mesh.vert", dir + "toon.frag")) return false;
    if (!mFlat.loadFromFiles(dir + "mesh.vert", dir + "flat.frag")) return false;
    if (!mTransparent.loadFromFiles(dir + "mesh.vert", dir + "transparent.frag")) return false;
    if (!mShadowPass.loadFromFiles(dir + "shadow.vert", dir + "shadow.frag")) return false;
    if (!mOutline.loadFromFiles(dir + "fullscreen.vert", dir + "outline.frag")) return false;
    if (!mFxaa.loadFromFiles(dir + "fullscreen.vert", dir + "fxaa.frag")) return false;
    if (!mGrade.loadFromFiles(dir + "fullscreen.vert", dir + "grade.frag")) return false;
    if (!mPresent.loadFromFiles(dir + "fullscreen.vert", dir + "present.frag")) return false;
    if (!mBloomBright.loadFromFiles(dir + "fullscreen.vert", dir + "bloom_bright.frag")) return false;
    if (!mBloomBlur.loadFromFiles(dir + "fullscreen.vert", dir + "bloom_blur.frag")) return false;
    if (!mSky.loadFromFiles(dir + "fullscreen.vert", dir + "sky.frag")) return false;

    glGenBuffers(1, &mCameraUbo);
    glBindBuffer(GL_UNIFORM_BUFFER, mCameraUbo);
    glBufferData(GL_UNIFORM_BUFFER, sizeof(CameraBlock), nullptr, GL_DYNAMIC_DRAW);
    glBindBufferBase(GL_UNIFORM_BUFFER, kCameraBinding, mCameraUbo);

    glGenBuffers(1, &mMaterialUbo);
    glBindBuffer(GL_UNIFORM_BUFFER, mMaterialUbo);
    glBufferData(GL_UNIFORM_BUFFER, sizeof(MaterialBlock), nullptr, GL_DYNAMIC_DRAW);
    glBindBufferBase(GL_UNIFORM_BUFFER, kMaterialBinding, mMaterialUbo);
    glBindBuffer(GL_UNIFORM_BUFFER, 0);

    glGenVertexArrays(1, &mEmptyVao);

    if (!mShadow.init(2048)) return false;
    if (!mWhite.createWhite()) {
        logError("默认白贴图创建失败");
        return false;
    }
    // V1.10.39：PBR 缺省贴图（平法线 / 中性高光 / 黑自发光），保证旧物件结果不变
    {
        ImageData img;
        img.width = img.height = 1;
        img.channels = 4;
        img.pixels = {128, 128, 255, 255};
        if (!mFlatNormal.createFromImage(img)) return false;
        img.pixels = {255, 0, 255, 255};
        if (!mNeutralSpec.createFromImage(img)) return false;
        img.pixels = {0, 0, 0, 255};
        if (!mBlack.createFromImage(img)) return false;
    }

    mToon.use();
    mToon.setInt("uShadowMap", 0);
    mToon.setInt("uAlbedo", kAlbedoBinding);
    mToon.setInt("uNormalMap", kNormalBinding);
    mToon.setInt("uSpecMap", kSpecBinding);
    mToon.setInt("uEmissiveMap", kEmissiveBinding);
    mFlat.use();
    mFlat.setInt("uShadowMap", 0);
    mFlat.setInt("uAlbedo", kAlbedoBinding);
    mFlat.setInt("uNormalMap", kNormalBinding);
    mFlat.setInt("uSpecMap", kSpecBinding);
    mFlat.setInt("uEmissiveMap", kEmissiveBinding);
    mTransparent.use();
    mTransparent.setInt("uAlbedo", kAlbedoBinding);

    mOutline.use();
    mOutline.setInt("uColorTex", 0);
    mOutline.setInt("uDepthTex", 1);
    mOutline.setInt("uNormalTex", 2);
    mOutline.setVec3("uOutlineColor", glm::vec3(0.03f, 0.035f, 0.045f));

    mFxaa.use();
    mFxaa.setInt("uSource", 0);

    mGrade.use();
    mGrade.setInt("uSource", 0);
    mGrade.setInt("uBloom", 1);

    mBloomBright.use();
    mBloomBright.setInt("uSource", 0);
    mBloomBlur.use();
    mBloomBlur.setInt("uSource", 0);
    mSky.use();
    mSky.setInt("uSource", 0);

    mPresent.use();
    mPresent.setInt("uSource", 0);
    glUseProgram(0);
    return true;
}

void Pipeline::shutdown() {
    mToon.destroy();
    mFlat.destroy();
    mTransparent.destroy();
    mShadowPass.destroy();
    mOutline.destroy();
    mFxaa.destroy();
    mGrade.destroy();
    mPresent.destroy();
    mBloomBright.destroy();
    mBloomBlur.destroy();
    mSky.destroy();
    mShadow.destroy();
    mWhite.destroy();
    mFlatNormal.destroy();
    mNeutralSpec.destroy();
    mBlack.destroy();
    mTargets.destroy();
    if (mCameraUbo) glDeleteBuffers(1, &mCameraUbo);
    if (mMaterialUbo) glDeleteBuffers(1, &mMaterialUbo);
    if (mEmptyVao) glDeleteVertexArrays(1, &mEmptyVao);
    mCameraUbo = mMaterialUbo = mEmptyVao = 0;
}

void Pipeline::uploadCameraBlock(const CameraBlock& block) {
    glBindBuffer(GL_UNIFORM_BUFFER, mCameraUbo);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(CameraBlock), &block);
    glBindBuffer(GL_UNIFORM_BUFFER, 0);
}

void Pipeline::uploadMaterial(const RenderObject& obj) {
    MaterialBlock mb;
    mb.model = obj.model;
    mb.normalMat = glm::inverseTranspose(obj.model);
    mb.baseColor = obj.color;
    mb.matParams = glm::vec4(obj.emissive, obj.alpha, 0.0f, obj.specular);
    mb.matParams2 = glm::vec4(obj.pbr ? 1.0f : 0.0f, obj.roughness, obj.metallic, obj.normalStrength);
    mb.anim = obj.anim;
    mb.animSeg = obj.animSeg;
    glBindBuffer(GL_UNIFORM_BUFFER, mMaterialUbo);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(MaterialBlock), &mb);
    glBindBuffer(GL_UNIFORM_BUFFER, 0);
}

void Pipeline::drawObjects(const std::vector<RenderObject>& objects) {
    for (const RenderObject& obj : objects) {
        if (!obj.mesh) continue;
        uploadMaterial(obj);
        glActiveTexture(GL_TEXTURE0 + kAlbedoBinding);
        glBindTexture(GL_TEXTURE_2D, (obj.albedo && obj.albedo->valid()) ? obj.albedo->id() : mWhite.id());
        if (obj.pbr) {
            glActiveTexture(GL_TEXTURE0 + kNormalBinding);
            glBindTexture(GL_TEXTURE_2D, (obj.normalMap && obj.normalMap->valid()) ? obj.normalMap->id()
                                                                                 : mFlatNormal.id());
            glActiveTexture(GL_TEXTURE0 + kSpecBinding);
            glBindTexture(GL_TEXTURE_2D, (obj.specMap && obj.specMap->valid()) ? obj.specMap->id()
                                                                              : mNeutralSpec.id());
            glActiveTexture(GL_TEXTURE0 + kEmissiveBinding);
            glBindTexture(GL_TEXTURE_2D, (obj.emissiveMap && obj.emissiveMap->valid()) ? obj.emissiveMap->id()
                                                                                      : mBlack.id());
        }
        obj.mesh->draw();
        ++mDrawCalls;
        mTriangles += obj.mesh->indexCount() / 3;
    }
    glActiveTexture(GL_TEXTURE0);
}

void Pipeline::drawViewmodel(const SceneView& scene, Shader& surface, const GameParams& params) {
    if (scene.viewmodel.empty()) return;
    // 关键：清掉场景深度再画手持武器，保证永远压在场景之上（不被墙/敌人切）
    glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    // 手持模型双面绘制：不同来源的 OBJ 绕序不一定一致，关剔除保证一定看得见
    glDisable(GL_CULL_FACE);
    surface.use();
    surface.setVec3("uAmbientSky", scene.ambientSky);
    surface.setVec3("uAmbientGround", scene.ambientGround);
    surface.setVec3("uFogColor", scene.fogColor);
    surface.setVec4("uFogParams", glm::vec4(scene.fogDensity, scene.fogStart, 0.0f, 0.0f));
    surface.setFloat("uShadowSoft", params.softShadows ? 1.0f : 0.0f);
    surface.setFloat("uForceLit", 1.0f);   // V1.10.39：手持武器不采样阴影，避免贴墙时整枪发黑
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, mShadow.texture());
    glActiveTexture(GL_TEXTURE0);
    drawObjects(scene.viewmodel);
    surface.setFloat("uForceLit", 0.0f);
    checkGl("手持武器");
}

void Pipeline::drawShadowCasters(const std::vector<RenderObject>& objects) {
    for (const RenderObject& obj : objects) {
        if (!obj.mesh || !obj.castShadow) continue;
        uploadMaterial(obj);
        obj.mesh->draw();
        ++mDrawCalls;
        mTriangles += obj.mesh->indexCount() / 3;
    }
}

void Pipeline::drawFullscreen() const {
    glBindVertexArray(mEmptyVao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
}

glm::mat4 Pipeline::computeLightMatrix(const SceneView& scene) const {
    const glm::vec3 dir = glm::normalize(scene.lightDir);
    const float extent = glm::clamp(scene.worldExtent, 10.0f, 80.0f);
    const glm::vec3 center(0.0f, 2.0f, 0.0f);
    const glm::vec3 eye = center - dir * (extent + 18.0f);
    const glm::mat4 view = glm::lookAt(eye, center, glm::vec3(0.0f, 1.0f, 0.0f));
    const glm::mat4 proj = glm::ortho(-extent, extent, -extent, extent, 1.0f, extent * 2.0f + 45.0f);
    return proj * view;
}

void Pipeline::render(const SceneView& scene, int width, int height, const GameParams& params) {
    const auto t0 = std::chrono::steady_clock::now();
    mDrawCalls = 0;
    mTriangles = 0;
    mTime += 1.0f / 60.0f;
    mOutWidth = width;
    mOutHeight = height;
    mSafeMode = params.safeRender;

    // 兼容渲染：不建 MRT/后处理链，直接画到默认帧缓冲（--safe / F9 / 自动降级）
    if (params.safeRender) {
        renderSafe(scene, width, height, params);
        const auto t1 = std::chrono::steady_clock::now();
        mCpuMs = std::chrono::duration<float, std::milli>(t1 - t0).count();
        return;
    }

    if (!mTargets.ensureSize(width, height)) {
        if (!mWarnedTargets) {
            mWarnedTargets = true;
            logError("渲染目标创建失败（MRT/FBO 不完整），已自动改用兼容渲染；后续不再重复记录");
        }
        mSafeMode = true;
        renderSafe(scene, width, height, params);
        const auto t1 = std::chrono::steady_clock::now();
        mCpuMs = std::chrono::duration<float, std::milli>(t1 - t0).count();
        return;
    }

    Camera cam = scene.camera;
    cam.aspect = static_cast<float>(width) / static_cast<float>(height);

    glm::mat4 lightMatrix(1.0f);
    if (params.shadows) {
        lightMatrix = computeLightMatrix(scene);
        mShadow.setLightMatrix(lightMatrix);
    }

    CameraBlock cb;
    cb.view = cam.view();
    cb.proj = cam.proj();
    cb.viewProj = cb.proj * cb.view;
    cb.lightViewProj = lightMatrix;
    cb.cameraPos = glm::vec4(cam.position, 1.0f);
    cb.lightDir = glm::vec4(glm::normalize(scene.lightDir), scene.lightIntensity);
    cb.lightColor = glm::vec4(scene.lightColor, 1.0f);
    cb.camParams = glm::vec4(mTime, 1.0f, params.outlineWidthPx, params.shadows ? 1.0f : 0.0f);
    uploadCameraBlock(cb);

    // —— 0. 阴影（硬边）——
    // V1.4.3：各 pass 单独计时，卡顿时能看出是阴影 / 主几何 / 描边 / 后处理哪一段
    auto tPass = FrameProfiler::Clock::now();
    if (params.shadows) {
        mShadow.bindForWrite();
        glClear(GL_DEPTH_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glDepthMask(GL_TRUE);
        glEnable(GL_CULL_FACE);
        glCullFace(GL_FRONT);
        glDisable(GL_BLEND);
        mShadowPass.use();
        drawShadowCasters(scene.opaque);
        glCullFace(GL_BACK);
        checkGl("阴影");
    }
    frameProfiler().add("pass:shadow", FrameProfiler::elapsedMs(tPass));
    tPass = FrameProfiler::Clock::now();

    // —— 1. Opaque：写全部 MRT ——
    glBindFramebuffer(GL_FRAMEBUFFER, mTargets.mrtFbo);
    glViewport(0, 0, width, height);
    const GLenum mrtBuffers[3] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1, GL_COLOR_ATTACHMENT2};
    glDrawBuffers(3, mrtBuffers);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);

    const float clearColor[4] = {scene.clearColor.r, scene.clearColor.g, scene.clearColor.b, 1.0f};
    const float clearNormal[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    const float clearDepth[4] = {1.0e6f, 0.0f, 0.0f, 0.0f};
    const float clearDepthBuffer[4] = {1.0f, 0.0f, 0.0f, 0.0f};
    glClearBufferfv(GL_COLOR, 0, clearColor);
    glClearBufferfv(GL_COLOR, 1, clearNormal);
    glClearBufferfv(GL_COLOR, 2, clearDepth);
    // 只有深度附件（无模板）：用 GL_DEPTH 清，避免严格驱动对 DEPTH_STENCIL 报错
    glClearBufferfv(GL_DEPTH, 0, clearDepthBuffer);

    // —— 0.5 V1.10.39：程序化天空（只写颜色附件，不碰法线/深度）——
    if (scene.skyGradient) {
        glDrawBuffers(1, mrtBuffers);
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glDisable(GL_CULL_FACE);
        glDisable(GL_BLEND);
        mSky.use();
        mSky.setMat4("uInvViewProj", glm::inverse(cb.viewProj));
        mSky.setVec3("uCameraPos", cam.position);
        mSky.setVec3("uSkyTop", scene.skyTop);
        mSky.setVec3("uSkyHorizon", scene.skyHorizon);
        mSky.setVec3("uSunDir", glm::normalize(scene.lightDir));
        mSky.setVec3("uSunColor", scene.sunColor);
        drawFullscreen();
        checkGl("天空");
        glDrawBuffers(3, mrtBuffers);
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        glEnable(GL_CULL_FACE);
        glCullFace(GL_BACK);
    }

    Shader& surface = params.toonShading ? mToon : mFlat;
    surface.use();
    surface.setVec3("uAmbientSky", scene.ambientSky);
    surface.setVec3("uAmbientGround", scene.ambientGround);
    surface.setVec3("uFogColor", scene.fogColor);
    surface.setVec4("uFogParams", glm::vec4(scene.fogDensity, scene.fogStart, 0.0f, 0.0f));
    surface.setFloat("uShadowSoft", params.softShadows ? 1.0f : 0.0f);
    surface.setFloat("uForceLit", 0.0f);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, mShadow.texture());
    drawObjects(scene.opaque);
    checkGl("Opaque/MRT");
    frameProfiler().add("pass:opaque", FrameProfiler::elapsedMs(tPass));
    tPass = FrameProfiler::Clock::now();

    // —— 2. Transparent：远到近、关深度写、只写颜色（不写 MRT 法线/深度）——
    glDrawBuffers(1, mrtBuffers);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_CULL_FACE);
    mTransparent.use();
    mTransparent.setVec3("uFogColor", scene.fogColor);
    mTransparent.setVec4("uFogParams", glm::vec4(scene.fogDensity, scene.fogStart, 0.0f, 0.0f));
    drawObjects(scene.transparent);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    checkGl("透明");
    frameProfiler().add("pass:transparent", FrameProfiler::elapsedMs(tPass));
    tPass = FrameProfiler::Clock::now();

    // —— 2.5 第一人称手持武器：清深度后单独一遍，永不被场景遮挡 ——
    if (!scene.viewmodel.empty()) {
        glBindFramebuffer(GL_FRAMEBUFFER, mTargets.mrtFbo);
        glViewport(0, 0, width, height);
        glDrawBuffers(3, mrtBuffers);
        drawViewmodel(scene, surface, params);
    }
    frameProfiler().add("pass:viewmodel", FrameProfiler::elapsedMs(tPass));
    tPass = FrameProfiler::Clock::now();

    // —— 3. 全屏描边（只采样 Opaque 的深度与法线）——
    // flat 调试模式不做描边，便于和 toon（色阶 + 描边）形成对照
    // GDD v0.9 §1.6：同屏敌人 >12 时 App 会关掉 outlines，省一遍全屏 pass
    if (params.toonShading && params.outlines) {
        glBindFramebuffer(GL_FRAMEBUFFER, mTargets.outlineFbo);
        glViewport(0, 0, width, height);
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glDisable(GL_CULL_FACE);
        mOutline.use();
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, mTargets.colorTex);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, mTargets.depthTex);
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, mTargets.normalTex);
        glActiveTexture(GL_TEXTURE0);
        mOutline.setVec2("uTexelSize", glm::vec2(1.0f / static_cast<float>(width), 1.0f / static_cast<float>(height)));
        mOutline.setFloat("uWidth", params.outlineWidthPx);
        mOutline.setFloat("uDepthEps", params.outlineDepthEps);
        mOutline.setFloat("uDepthRef", params.outlineDepthRef);
        mOutline.setFloat("uNormalEps", params.outlineNormalEps);
        mOutline.setFloat("uDepthCoarse", params.outlineDepthCoarse);
        mOutline.setMat4("uInvProj", glm::inverse(cb.proj));
        mOutline.setFloat("uResScale", 1080.0f / static_cast<float>(height));   // 高分辨率容差更小
        mOutline.setInt("uDebugMode", params.outlineDebug);
        drawFullscreen();
        checkGl("描边");
    }
    frameProfiler().add("pass:outline", FrameProfiler::elapsedMs(tPass));
    tPass = FrameProfiler::Clock::now();

    // —— 4. FXAA（MSAA 关闭，保持 1x）——
    glBindFramebuffer(GL_FRAMEBUFFER, mTargets.fxaaFbo);
    glViewport(0, 0, width, height);
    mFxaa.use();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, params.toonShading ? mTargets.outlineTex : mTargets.colorTex);
    mFxaa.setVec2("uTexelSize", glm::vec2(1.0f / static_cast<float>(width), 1.0f / static_cast<float>(height)));
    drawFullscreen();
    checkGl("FXAA");
    tPass = FrameProfiler::Clock::now();

    // —— 4.5 V1.10.39：bloom（半分辨率亮部提取 + 可分离高斯）——
    // 只对枪口火光 / 能量条 / 粒子等亮部生效；关掉即完全跳过，输出与 V1.10.38 一致
    if (params.bloom) {
        const int bw = mTargets.bloomWidth();
        const int bh = mTargets.bloomHeight();
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glDisable(GL_CULL_FACE);
        glBindFramebuffer(GL_FRAMEBUFFER, mTargets.bloomFboA);
        glViewport(0, 0, bw, bh);
        mBloomBright.use();
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, mTargets.fxaaTex);
        mBloomBright.setVec2("uTexel", glm::vec2(1.0f / static_cast<float>(width), 1.0f / static_cast<float>(height)));
        mBloomBright.setFloat("uThreshold", 0.84f);
        drawFullscreen();

        mBloomBlur.use();
        glBindFramebuffer(GL_FRAMEBUFFER, mTargets.bloomFboB);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, mTargets.bloomTexA);
        mBloomBlur.setVec2("uDir", glm::vec2(1.0f / static_cast<float>(bw), 0.0f));
        drawFullscreen();

        glBindFramebuffer(GL_FRAMEBUFFER, mTargets.bloomFboA);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, mTargets.bloomTexB);
        mBloomBlur.setVec2("uDir", glm::vec2(0.0f, 1.0f / static_cast<float>(bh)));
        drawFullscreen();
        checkGl("bloom");
    }
    frameProfiler().add("pass:bloom", FrameProfiler::elapsedMs(tPass));
    tPass = FrameProfiler::Clock::now();

    // —— 5. 色阶 + 暗角（flat 调试模式跳过调色，仅在 bloom 开启时做一次叠加拷贝）——
    if (params.toonShading || params.bloom) {
        glBindFramebuffer(GL_FRAMEBUFFER, mTargets.gradeFbo);
        glViewport(0, 0, width, height);
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glDisable(GL_CULL_FACE);
        mGrade.use();
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, mTargets.fxaaTex);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, params.bloom ? mTargets.bloomTexA : 0);
        glActiveTexture(GL_TEXTURE0);
        mGrade.setFloat("uSaturation", params.toonShading ? params.saturation : 1.0f);
        mGrade.setFloat("uContrast", params.toonShading ? params.contrast : 1.0f);
        mGrade.setFloat("uVignette", params.toonShading ? params.vignette : 0.0f);
        mGrade.setFloat("uBloomStrength", params.bloom ? 0.42f : 0.0f);
        drawFullscreen();
        mFinalFbo = mTargets.gradeFbo;
        mFinalTex = mTargets.gradeTex;
        checkGl("色阶/暗角");
    } else {
        mFinalFbo = mTargets.fxaaFbo;
        mFinalTex = mTargets.fxaaTex;
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glEnable(GL_CULL_FACE);
    frameProfiler().add("pass:post", FrameProfiler::elapsedMs(tPass));

    const auto t1 = std::chrono::steady_clock::now();
    mCpuMs = std::chrono::duration<float, std::milli>(t1 - t0).count();
}

void Pipeline::renderSafe(const SceneView& scene, int width, int height, const GameParams& params) {
    Camera cam = scene.camera;
    cam.aspect = static_cast<float>(width) / static_cast<float>(height);

    CameraBlock cb;
    cb.view = cam.view();
    cb.proj = cam.proj();
    cb.viewProj = cb.proj * cb.view;
    cb.lightViewProj = glm::mat4(1.0f);
    cb.cameraPos = glm::vec4(cam.position, 1.0f);
    cb.lightDir = glm::vec4(glm::normalize(scene.lightDir), scene.lightIntensity);
    cb.lightColor = glm::vec4(scene.lightColor, 1.0f);
    cb.camParams = glm::vec4(mTime, 1.0f, params.outlineWidthPx, 0.0f);   // 阴影关
    uploadCameraBlock(cb);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width, height);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);

    glClearColor(scene.clearColor.r, scene.clearColor.g, scene.clearColor.b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    mToon.use();
    mToon.setVec3("uAmbientSky", scene.ambientSky);
    mToon.setVec3("uAmbientGround", scene.ambientGround);
    mToon.setVec3("uFogColor", scene.fogColor);
    mToon.setVec4("uFogParams", glm::vec4(scene.fogDensity, scene.fogStart, 0.0f, 0.0f));
    mToon.setFloat("uShadowSoft", 0.0f);   // 兼容渲染无阴影
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);   // uCamParams.w = 0 → 着色器不采样阴影图
    drawObjects(scene.opaque);
    checkGl("兼容渲染 Opaque");

    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_CULL_FACE);
    mTransparent.use();
    mTransparent.setVec3("uFogColor", scene.fogColor);
    mTransparent.setVec4("uFogParams", glm::vec4(scene.fogDensity, scene.fogStart, 0.0f, 0.0f));
    drawObjects(scene.transparent);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
    checkGl("兼容渲染 透明");

    // 兼容渲染路径同样清深度后画手持武器
    drawViewmodel(scene, mToon, params);

    mFinalFbo = 0;
    mFinalTex = 0;
}

void Pipeline::checkGl(const char* stage) const {
    const GLenum err = glGetError();
    if (err == GL_NO_ERROR) return;
    static bool reported[32] = {false};
    static int count = 0;
    const uintptr_t key = reinterpret_cast<uintptr_t>(stage) % 32;
    if (!reported[key] && count < 32) {
        reported[key] = true;
        ++count;
        logError("OpenGL 错误 0x%04X（阶段：%s）", err, stage);
    }
    for (int i = 0; i < 8; ++i) {
        if (glGetError() == GL_NO_ERROR) break;
    }
}

void Pipeline::present(int fbWidth, int fbHeight) const {
    if (mSafeMode) return;   // 兼容渲染已经直接画在默认帧缓冲
    if (mFinalTex == 0 || fbWidth <= 0 || fbHeight <= 0) return;

    // 用全屏 quad 采样拷贝，不依赖 glBlitFramebuffer（部分驱动在 FBO→默认帧缓冲的
    // 格式转换/缩放 blit 上会静默失败，表现为“只剩 HUD、3D 全黑”）
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, fbWidth, fbHeight);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    mPresent.use();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, mFinalTex);
    drawFullscreen();
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    checkGl("上屏拷贝");
}

bool Pipeline::savePng(const std::string& path) const {
    const int w = mSafeMode ? mOutWidth : mTargets.width();
    const int h = mSafeMode ? mOutHeight : mTargets.height();
    if (w <= 0 || h <= 0) return false;

    std::vector<unsigned char> pixels(static_cast<size_t>(w) * static_cast<size_t>(h) * 4u);
    if (mFinalFbo != 0) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, mFinalFbo);
        glReadBuffer(GL_COLOR_ATTACHMENT0);
    } else {
        // 兼容渲染没有离屏 FBO：从默认帧缓冲的后缓冲读
        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        glReadBuffer(GL_BACK);
    }
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);

    std::vector<unsigned char> flipped(pixels.size());
    const size_t stride = static_cast<size_t>(w) * 4u;
    for (int y = 0; y < h; ++y) {
        std::memcpy(&flipped[static_cast<size_t>(y) * stride],
                    &pixels[static_cast<size_t>(h - 1 - y) * stride], stride);
    }

    const int ok = stbi_write_png(path.c_str(), w, h, 4, flipped.data(), static_cast<int>(stride));
    if (!ok) {
        logError("截图写入失败：%s", path.c_str());
        return false;
    }
    logInfo("截图已保存：%s (%dx%d)", path.c_str(), w, h);
    return true;
}

} // namespace kese
