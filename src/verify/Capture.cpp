#include "app/App.h"
#include "core/Log.h"

#include <cstdio>
#include <algorithm>
#include <vector>
#include <glad/glad.h>
#include "stb_image_write.h"
#include <filesystem>
#include <string>

namespace kese {

// 固定机位导出：3/5/10 m × flat/toon，再补两张不同描边宽度，全部 1920x1080
bool App::exportCompareSequence(const std::string& outDir, int width, int height) {
    std::filesystem::create_directories(outDir);

    const bool savedToon = mParams.toonShading;
    const float savedWidth = mParams.outlineWidthPx;
    const bool savedCompare = mCompareMode;
    const int savedDistance = mCompareDistance;

    bool ok = true;
    const int distances[3] = {3, 5, 10};

    for (int distance : distances) {
        for (int mode = 0; mode < 2; ++mode) {
            mParams.toonShading = (mode == 1);
            mParams.outlineWidthPx = 1.5f;
            setCompareMode(true, distance);

            SceneView scene;
            mGame->buildScene(scene, false);
            scene.camera = compareCamera(distance);
            mPipeline.render(scene, width, height, mParams);

            char name[512];
            std::snprintf(name, sizeof(name), "%s/compare_%dm_%s.png", outDir.c_str(), distance,
                          mode == 1 ? "toon" : "flat");
            ok = mPipeline.savePng(name) && ok;
        }
    }

    // 描边宽度对照（同一机位 5m，toon）
    const float widths[2] = {0.8f, 3.0f};
    for (float w : widths) {
        mParams.toonShading = true;
        mParams.outlineWidthPx = w;
        setCompareMode(true, 5);

        SceneView scene;
        mGame->buildScene(scene, false);
        scene.camera = compareCamera(5);
        mPipeline.render(scene, width, height, mParams);

        char name[512];
        std::snprintf(name, sizeof(name), "%s/compare_5m_toon_w%.1f.png", outDir.c_str(), w);
        ok = mPipeline.savePng(name) && ok;
    }

    mParams.toonShading = savedToon;
    mParams.outlineWidthPx = savedWidth;
    setCompareMode(savedCompare, savedDistance);

    // —— 回归机位：掠射角（地面 / 天花板）与墙角，检查不得整片黑 ——
    auto makeCam = [](const glm::vec3& pos, const glm::vec3& target) {
        Camera cam;
        cam.position = pos;
        const glm::vec3 dir = glm::normalize(target - pos);
        cam.yawDeg = glm::degrees(std::atan2(dir.x, -dir.z));
        cam.pitchDeg = glm::degrees(std::asin(glm::clamp(dir.y, -1.0f, 1.0f)));
        cam.fovYDeg = 60.0f;
        return cam;
    };
    auto shoot = [&](const Camera& cam, const std::string& file) {
        SceneView scene;
        mGame->buildScene(scene, false);
        scene.camera = cam;
        mPipeline.render(scene, width, height, mParams);
        ok = mPipeline.savePng(outDir + "/" + file) && ok;
    };

    mParams.toonShading = true;
    mParams.outlineWidthPx = 1.5f;

    // 贴地掠射：相机压到 0.45 m，几乎平视，地面一路延伸到远端墙
    shoot(makeCam(glm::vec3(2.6f, 0.45f, 8.6f), glm::vec3(-1.6f, 1.9f, -9.0f)), "regress_floor_grazing.png");
    // 天花板掠射：从 0.5 m 高度仰视，天花板以大角度掠过
    shoot(makeCam(glm::vec3(2.6f, 0.5f, 6.2f), glm::vec3(-1.2f, 4.2f, -8.0f)), "regress_ceiling_grazing.png");
    // 墙角：站进左后角，同时看到两面墙与地面衔接
    shoot(makeCam(glm::vec3(-12.6f, 1.5f, 7.6f), glm::vec3(-15.0f, 3.4f, -10.0f)), "regress_corner.png");

    // 描边来源调试图：红=平面项、蓝=粗深度项、绿=法线项
    mParams.outlineDebug = 1;
    shoot(compareCamera(5), "regress_outline_debug.png");
    mParams.outlineDebug = 0;

    // 可读性：最大房间尺寸（50x40）下地面/墙/掩体仍须分得清
    const float savedW = mParams.roomWidth;
    const float savedD = mParams.roomDepth;
    mParams.roomWidth = 50.0f;
    mParams.roomDepth = 40.0f;
    rebuildRoomIfNeeded();
    {
        SceneView scene;
        mGame->buildScene(scene, false);
        scene.camera = compareCamera(10);
        mPipeline.render(scene, width, height, mParams);
        ok = mPipeline.savePng(outDir + "/regress_room_large.png") && ok;
    }
    mParams.roomWidth = savedW;
    mParams.roomDepth = savedD;
    rebuildRoomIfNeeded();

    logInfo("对比图导出%s：%s（%dx%d）", ok ? "完成" : "部分失败", outDir.c_str(), width, height);
    return ok;
}

// V1.10.3：新地图跑图截图——俯视看水量与悬崖围合，地面视角看边界，桥机位看跨水木桥
bool App::exportMapShots(const std::string& outDir, int width, int height) {
    std::filesystem::create_directories(outDir);

    const int savedLevel = mGame->levelIndex();
    mGame->chooseLevel(2);   // 第三关 · 雾沼湿地

    auto makeCam = [](const glm::vec3& pos, const glm::vec3& target, float fovDeg) {
        Camera cam;
        cam.position = pos;
        const glm::vec3 dir = glm::normalize(target - pos);
        cam.yawDeg = glm::degrees(std::atan2(dir.x, -dir.z));
        cam.pitchDeg = glm::degrees(std::asin(glm::clamp(dir.y, -1.0f, 1.0f)));
        cam.fovYDeg = fovDeg;
        return cam;
    };
    auto shoot = [&](const Camera& cam, const std::string& file) {
        // 只画地图本体（不带出生点 / 刷怪点标记，避免截图里把标记误认成水塘）
        SceneView scene;
        scene.camera = cam;
        scene.worldExtent = mRoom.worldExtent();
        scene.lightDir = mRoom.lightDir();
        scene.lightColor = mRoom.lightColor();
        scene.lightIntensity = mRoom.lightIntensity();
        scene.clearColor = mRoom.clearColor();
        mRoom.buildRenderObjects(scene.opaque, scene.transparent, 0.0f, cam.position);
        const glm::vec3 eye = cam.position;
        auto dist2 = [&](const RenderObject& o) {
            const glm::vec3 d = glm::vec3(o.model[3]) - eye;
            return glm::dot(d, d);
        };
        std::sort(scene.transparent.begin(), scene.transparent.end(),
                  [&](const RenderObject& a, const RenderObject& b) { return dist2(a) > dist2(b); });
        mPipeline.render(scene, width, height, mParams);
        return mPipeline.savePng(outDir + "/" + file);
    };

    bool ok = true;
    // 俯视：整块沼泽场地（草地 / 泥地为主体，少量水塘 + 溪流 + 木桥，四周悬崖）
    ok = shoot(makeCam(glm::vec3(0.0f, 37.0f, 1.4f), glm::vec3(0.0f, 0.0f, 0.0f), 60.0f), "marsh_top.png") && ok;
    // 地面视角：玩家出生点平视，前方是泥径、芦苇与远处悬崖
    ok = shoot(makeCam(glm::vec3(0.0f, 1.62f, 15.2f), glm::vec3(0.8f, 1.10f, -12.0f), 60.0f), "marsh_ground.png") && ok;
    // 木桥机位：斜看跨溪木板桥与两岸芦苇
    ok = shoot(makeCam(glm::vec3(0.4f, 1.55f, 0.2f), glm::vec3(5.4f, 0.35f, -4.6f), 58.0f), "marsh_bridge.png") &&
               ok;

    mGame->chooseLevel(savedLevel);   // 恢复原关卡，避免影响后续逻辑
    logInfo("地图跑图截图%s：%s（%dx%d）", ok ? "完成" : "部分失败", outDir.c_str(), width, height);
    return ok;
}

} // namespace kese

// —— 临时调试：把 MRT 的颜色/法线/线性深度导出为 PNG，便于定位描边问题 ——
namespace kese {
bool App::dumpDebugTextures(const std::string& outDir) {
    std::filesystem::create_directories(outDir);
    const RenderTargets& rt = mPipeline.targets();
    const int w = rt.width();
    const int h = rt.height();
    if (w <= 0) return false;

    auto save = [&](GLuint tex, const char* name, int channels, float scale, float bias) {
        std::vector<float> data(static_cast<size_t>(w) * h * 4u, 0.0f);
        glBindTexture(GL_TEXTURE_2D, tex);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_FLOAT, data.data());
        std::vector<unsigned char> out(static_cast<size_t>(w) * h * 3u);
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const size_t src = (static_cast<size_t>(y) * w + x) * 4u;
                const size_t dst = (static_cast<size_t>(h - 1 - y) * w + x) * 3u;
                for (int c = 0; c < 3; ++c) {
                    float v = data[src + c] * scale + bias;
                    if (channels == 1) v = data[src] * scale;
                    out[dst + c] = static_cast<unsigned char>(std::clamp(v, 0.0f, 1.0f) * 255.0f);
                }
            }
        }
        stbi_write_png((outDir + "/" + name).c_str(), w, h, 3, out.data(), w * 3);
    };

    save(rt.colorTex, "dbg_color.png", 4, 1.0f, 0.0f);
    save(rt.normalTex, "dbg_normal.png", 4, 0.5f, 0.5f);
    save(rt.depthTex, "dbg_depth.png", 1, 1.0f / 25.0f, 0.0f);
    save(rt.outlineTex, "dbg_outline.png", 4, 1.0f, 0.0f);
    return true;
}
} // namespace kese
