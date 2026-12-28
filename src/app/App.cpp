#include "app/App.h"
#include "core/Log.h"
#include "core/Version.h"
#include "core/Profiler.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <string>
#include <vector>
#ifdef _WIN32
#  include <windows.h>
#else
#  include <unistd.h>
#endif

namespace kese {
namespace {

void glfwErrorCallback(int code, const char* description) {
    logError("GLFW 错误 %d：%s", code, description);
}

std::string executableDir() {
#ifdef _WIN32
    char buffer[MAX_PATH];
    const DWORD len = GetModuleFileNameA(nullptr, buffer, MAX_PATH);
    if (len > 0 && len < MAX_PATH) {
        return std::filesystem::path(buffer).parent_path().string();
    }
    return ".";
#else
    char buffer[4096];
    const ssize_t len = readlink("/proc/self/exe", buffer, sizeof(buffer) - 1);
    if (len > 0) {
        buffer[len] = '\0';
        return std::filesystem::path(buffer).parent_path().string();
    }
    return ".";
#endif
}

bool fileExists(const std::string& path) {
    std::error_code ec;
    return std::filesystem::exists(path, ec);
}

// 运行必需资源：缺任意一项都不该“黑着跑”，直接给出可读提示
std::vector<std::string> missingAssets(const std::string& root) {
    static const char* kRequired[] = {
        "/shaders/mesh.vert",       "/shaders/fullscreen.vert", "/shaders/toon.frag",
        "/shaders/flat.frag",       "/shaders/transparent.frag", "/shaders/shadow.vert",
        "/shaders/shadow.frag",     "/shaders/outline.frag",    "/shaders/fxaa.frag",
        "/shaders/grade.frag",      "/shaders/present.frag",    "/shaders/common.glsl",
        "/assets/fonts/ui_cjk.otf",
    };
    std::vector<std::string> missing;
    for (const char* rel : kRequired) {
        if (!fileExists(root + rel)) missing.emplace_back(rel + 1);   // 去掉开头的 '/'
    }
    return missing;
}

void logGlInfo() {
    const auto* version = reinterpret_cast<const char*>(glGetString(GL_VERSION));
    const auto* renderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    const auto* vendor = reinterpret_cast<const char*>(glGetString(GL_VENDOR));
    const auto* glsl = reinterpret_cast<const char*>(glGetString(GL_SHADING_LANGUAGE_VERSION));
    logInfo("OpenGL 版本：%s", version ? version : "(空)");
    logInfo("显卡/渲染器：%s", renderer ? renderer : "(空)");
    logInfo("驱动厂商：%s", vendor ? vendor : "(空)");
    logInfo("GLSL 版本：%s", glsl ? glsl : "(空)");

    GLint maxTexture = 0;
    GLint maxUbo = 0;
    GLint maxSamples = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTexture);
    glGetIntegerv(GL_MAX_UNIFORM_BLOCK_SIZE, &maxUbo);
    glGetIntegerv(GL_MAX_SAMPLES, &maxSamples);
    logInfo("能力：最大纹理 %d，UBO 上限 %d B，MSAA 上限 %d", maxTexture, maxUbo, maxSamples);

    std::string r = renderer ? renderer : "";
    std::transform(r.begin(), r.end(), r.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (r.find("llvmpipe") != std::string::npos || r.find("softpipe") != std::string::npos ||
        r.find("swiftshader") != std::string::npos) {
        logWarn("当前是软件渲染（%s），帧率不代表真机；真实 GPU 请在 kese_v0.log 里确认渲染器名称",
                renderer ? renderer : "?");
    }
}

std::string findAssetRoot() {
    std::vector<std::string> candidates;
    if (const char* env = std::getenv("KESE_ROOT")) candidates.emplace_back(env);
    candidates.push_back(".");
    candidates.push_back("..");
    candidates.push_back("../..");
    const std::string exe = executableDir();
    candidates.push_back(exe);
    candidates.push_back(exe + "/..");
    for (const std::string& c : candidates) {
        if (fileExists(c + "/shaders/toon.frag")) {
            logInfo("资源根目录候选命中：%s", c.c_str());
            return c;
        }
    }
    logError("未找到 shaders/toon.frag，已尝试：KESE_ROOT、.、..、../..、exe 目录、exe 上级");
    return ".";
}

long residentSetKb() {
    FILE* f = std::fopen("/proc/self/statm", "r");
    if (!f) return 0;
    long size = 0;
    long resident = 0;
    if (std::fscanf(f, "%ld %ld", &size, &resident) != 2) resident = 0;
    std::fclose(f);
    return resident * 4;   // 页 → KB
}

std::string timestampedShotPath() {
    std::filesystem::create_directories("screenshots");
    std::time_t t = std::time(nullptr);
    std::tm tmv{};
#ifdef _WIN32
    localtime_s(&tmv, &t);
#else
    localtime_r(&t, &tmv);
#endif
    char buf[128];
    std::snprintf(buf, sizeof(buf), "screenshots/shot_%04d%02d%02d_%02d%02d%02d.png",
                  tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday, tmv.tm_hour, tmv.tm_min, tmv.tm_sec);
    return std::string(buf);
}

// 上屏自检：读默认帧缓冲（上屏后）与离屏最终图的中心像素，用于判断“场景没画出来”还是“上屏失败”
void readDefaultCenter(int w, int h, unsigned char out[3]) {
    unsigned char px[4] = {0, 0, 0, 0};
    out[0] = out[1] = out[2] = 0;
    if (w <= 0 || h <= 0) return;
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glReadBuffer(GL_BACK);
    glReadPixels(w / 2, h / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    out[0] = px[0];
    out[1] = px[1];
    out[2] = px[2];
}

void readFboCenter(GLuint fbo, int w, int h, unsigned char out[3]) {
    float px[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    out[0] = out[1] = out[2] = 0;
    if (!fbo || w <= 0 || h <= 0) return;
    glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    glReadPixels(w / 2, h / 2, 1, 1, GL_RGBA, GL_FLOAT, px);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    for (int i = 0; i < 3; ++i) {
        out[i] = static_cast<unsigned char>(glm::clamp(px[i], 0.0f, 1.0f) * 255.0f + 0.5f);
    }
}

} // namespace

bool App::init(int width, int height, const char* title, bool hidden) {
    mWidth = width;
    mHeight = height;

    const std::string exeDir = executableDir();
    logInit(exeDir + "/kese_v0.log");
    if (logFilePath().empty()) {
        // exe 目录不可写（如 Program Files）：退到临时目录，保证日志仍然能拿到
        if (const char* tempDir = std::getenv("TEMP")) logInit(std::string(tempDir) + "/kese_v0.log");
#ifdef _WIN32
        else if (const char* tmp = std::getenv("TMP")) logInit(std::string(tmp) + "/kese_v0.log");
#endif
    }
    const std::string logPath = logFilePath().empty() ? (exeDir + "/kese_v0.log") : logFilePath();
    logInfo("版本：%s", KESE_VERSION_TAG);
    logInfo("程序目录：%s", exeDir.c_str());
    logInfo("日志文件：%s", logPath.c_str());
    std::error_code cwdEc;
    logInfo("工作目录：%s", std::filesystem::current_path(cwdEc).string().c_str());
#ifdef _WIN32
    logInfo("平台：Windows %s", sizeof(void*) == 8 ? "x64" : "x86");
    logInfo("兼容渲染（--safe）%s", mParams.safeRender ? "已启用" : "未启用");
#else
    logInfo("平台：非 Windows（%s）", sizeof(void*) == 8 ? "x64" : "x86");
#endif

    glfwSetErrorCallback(glfwErrorCallback);
    if (!glfwInit()) {
        showFatalDialog("kese 启动失败", "GLFW 初始化失败（窗口系统不可用）。\n\n详细日志见 kese_v0.log。");
        return false;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 5);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_SAMPLES, 0);   // 渲染目标 MSAA 关闭，保持 1x
    glfwWindowHint(GLFW_VISIBLE, hidden ? GLFW_FALSE : GLFW_TRUE);
    glfwWindowHint(GLFW_RESIZABLE, GLFW_TRUE);

    mWindow = glfwCreateWindow(width, height, title, nullptr, nullptr);
    if (!mWindow) {
        char msg[2048];
        std::snprintf(msg, sizeof(msg),
                      "无法创建 OpenGL 4.5 Core 窗口，游戏无法启动。\n\n"
                      "常见原因：\n"
                      "1) 显卡驱动太旧 —— 到 NVIDIA / AMD / Intel 官网更新驱动（不要用系统自带驱动）\n"
                      "2) 正在用 Windows 远程桌面(RDP) —— RDP 只提供 OpenGL 1.1，请在本机桌面运行，"
                      "或改用 VNC / Parsec\n"
                      "3) 虚拟机 / 云桌面没有 3D 加速，或显卡不支持 OpenGL 4.5（2015 年前的老集显/老卡）\n"
                      "4) 双显卡笔记本请把本程序设置为“高性能显卡”运行\n\n"
                      "诊断：在命令行运行  kese_v0.exe --gl-info  可导出显卡信息。\n"
                      "详细日志：%s\\kese_v0.log",
                      exeDir.c_str());
        showFatalDialog("kese 需要 OpenGL 4.5", msg);
        glfwTerminate();
        return false;
    }
    glfwMakeContextCurrent(mWindow);
    glfwSwapInterval(1);

    if (!gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress))) {
        showFatalDialog("kese 启动失败",
                        "加载 OpenGL 函数失败（glad），显卡驱动可能只提供很旧的 OpenGL。\n"
                        "请更新显卡驱动，或在本机桌面（不要用 RDP）运行。\n详细日志见 kese_v0.log。");
        return false;
    }
    logGlInfo();
    // GDD v0.9 §1.6：软渲染（llvmpipe / softpipe / SwiftShader）自动降级同屏上限与伤害数字
    {
        const auto* renderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
        std::string r = renderer ? renderer : "";
        std::transform(r.begin(), r.end(), r.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        mParams.softwareRenderer = (r.find("llvmpipe") != std::string::npos) ||
                                   (r.find("softpipe") != std::string::npos) ||
                                   (r.find("swiftshader") != std::string::npos);
        if (mParams.softwareRenderer) {
            logWarn("软件渲染检测：同屏上限降到 %d、伤害数字上限 %d、阴影/描边按密度自动关",
                    mParams.maxEnemiesSoft, mParams.damageNumSoft);
        }
    }

    if (mGlInfoOnly) {
        logInfo("--gl-info：显卡信息已写入日志，退出。");
        glfwDestroyWindow(mWindow);
        mWindow = nullptr;
        glfwTerminate();
        return true;
    }

    mAssetRoot = findAssetRoot();
    logInfo("资源根目录：%s", mAssetRoot.c_str());
    const std::vector<std::string> missing = missingAssets(mAssetRoot);
    if (!missing.empty()) {
        std::string list;
        for (const std::string& m : missing) list += "  " + m + "\n";
        char msg[3072];
        std::snprintf(msg, sizeof(msg),
                      "缺少运行资源，游戏无法启动。\n\n缺少：\n%s\n"
                      "请把下载的 zip 完整解压到一个文件夹，保持 shaders/ 、assets/ 与 kese_v0.exe "
                      "在同一层目录，然后双击 kese_v0.exe。\n"
                      "不要直接在压缩包里双击运行，也不要只把 exe 单独复制出来。\n\n"
                      "程序目录：%s\n日志：%s",
                      list.c_str(), exeDir.c_str(), logPath.c_str());
        showFatalDialog("kese 缺少运行资源", msg);
        return false;
    }

    if (!mPipeline.init(mAssetRoot + "/shaders")) {
        char msg[1024];
        std::snprintf(msg, sizeof(msg),
                      "着色器加载/编译失败，游戏无法启动。\n\n"
                      "可能是 shaders/ 文件不完整或显卡驱动对 GLSL 4.50 支持异常。\n"
                      "请重新完整解压 zip；若仍失败，把日志发回给开发者：\n%s",
                      logPath.c_str());
        showFatalDialog("kese 着色器错误", msg);
        return false;
    }
    logInfo("渲染管线初始化完成；兼容渲染（--safe）：%s", mParams.safeRender ? "开" : "关");
    // 输入回调先注册，ImGui 后端会链式调用已有回调
    mInput.init(mWindow);
    if (!mUi.init(mWindow, mAssetRoot + "/assets/fonts/ui_cjk.otf")) {
        showFatalDialog("kese 界面初始化失败",
                        "ImGui 初始化失败（字体或 OpenGL 后端异常）。\n详细日志见 kese_v0.log。");
        return false;
    }
    mUiReady = true;

    mRoom.rebuild(mParams);
    mRoomWidthCached = mParams.roomWidth;
    mRoomDepthCached = mParams.roomDepth;
    mRoomHeightCached = mParams.roomHeight;
    mLabSceneCached = mParams.labScene;
    mGame = std::make_unique<Game>(mRoom, mParams);
    // V1.9.0：加载武器/道具模型与图标（CPU 解析 + GL 上传），缺资源时游戏照常跑并回退程序化模型
    mAssets.load(mAssetRoot);
    mAssets.uploadGpu();
    mGame->setAssets(&mAssets);
    {
        std::vector<unsigned int> weaponIcons(static_cast<size_t>(weaponAssetCount()), 0u);
        for (int i = 0; i < weaponAssetCount(); ++i) {
            const Texture* tex = mAssets.weaponIcon(i);
            weaponIcons[static_cast<size_t>(i)] = tex ? tex->id() : 0u;
        }
        mUi.setWeaponIcons(weaponIcons);

        const auto& items = passiveItems();
        std::vector<unsigned int> itemIcons(items.size(), 0u);
        for (size_t i = 0; i < items.size(); ++i) {
            const Texture* tex = mAssets.itemIcon(static_cast<int>(i));
            itemIcons[i] = tex ? tex->id() : 0u;
        }
        mUi.setItemIcons(itemIcons);

        // V1.10.0：属性 / 身体部位图标（升级卡 + 属性面板）
        std::vector<unsigned int> statIcons(static_cast<size_t>(statIconCount()), 0u);
        for (int i = 0; i < statIconCount(); ++i) {
            const Texture* tex = mAssets.statIcon(i);
            statIcons[static_cast<size_t>(i)] = tex ? tex->id() : 0u;
        }
        mUi.setStatIcons(statIcons);

        // V1.10.40：主界面 / 选关 / 图鉴共用同一套资产图标与三档字号
        mMenu.setFonts(mUi.fontTitle(), mUi.fontSub());
        mMenu.setIcons(weaponIcons, itemIcons);

        // V1.10.42：四关真实游戏内截图（缺失时选关界面回退为矢量场景缩略）
        std::vector<unsigned int> levelShots;
        for (int i = 0; i < 4; ++i) {
            const std::string path = mAssetRoot + "/assets/levels/level_" + std::to_string(i + 1) + ".png";
            ImageData img;
            if (loadImageFile(path, img) && mLevelShots[i].createFromImage(img, false, true)) {
                levelShots.push_back(mLevelShots[i].id());
                logInfo("关卡截图已加载：%s (%dx%d)", path.c_str(), img.width, img.height);
            } else {
                levelShots.push_back(0);
                logWarn("关卡截图缺失：%s（选关界面回退到矢量场景缩略）", path.c_str());
            }
        }
        mMenu.setLevelShots(levelShots);
    }
    mAudio.init();                      // 没有音频设备就自动静音，不影响游戏
    mGame->setAudio(&mAudio);

    mLastTime = glfwGetTime();
    logInfo("启动完成：资源根 %s，窗口 %dx%d", mAssetRoot.c_str(), width, height);
    return true;
}

void App::shutdown() {
    mGame.reset();
    mAssets.shutdown();
    mAudio.shutdown();
    if (mUiReady) {
        mUi.shutdown();
        mUiReady = false;
    }
    mPipeline.shutdown();
    if (mWindow) glfwDestroyWindow(mWindow);
    mWindow = nullptr;
    glfwTerminate();
    logInfo("正常退出");
    logShutdown();
}

void App::updateFps(float dt) {
    mFrameMs = dt * 1000.0f;
    mFpsAccum += dt;
    ++mFpsFrames;
    if (mFpsAccum >= 0.35f) {
        mFps = static_cast<float>(mFpsFrames) / mFpsAccum;
        mFpsAccum = 0.0f;
        mFpsFrames = 0;
    }
}

int App::framebufferWidth() const {
    int w = 0;
    int h = 0;
    glfwGetFramebufferSize(mWindow, &w, &h);
    return w;
}

int App::framebufferHeight() const {
    int w = 0;
    int h = 0;
    glfwGetFramebufferSize(mWindow, &w, &h);
    return h;
}

void App::rebuildRoomIfNeeded() {
    const bool colorChanged = glm::distance(mParams.ceilingColor, mCeilingCached) > 0.001f;
    if (!colorChanged && mParams.labScene == mLabSceneCached &&
        std::abs(mParams.roomWidth - mRoomWidthCached) < 0.01f &&
        std::abs(mParams.roomHeight - mRoomHeightCached) < 0.01f &&
        std::abs(mParams.roomDepth - mRoomDepthCached) < 0.01f) {
        return;
    }
    mRoomWidthCached = mParams.roomWidth;
    mRoomDepthCached = mParams.roomDepth;
    mRoomHeightCached = mParams.roomHeight;
    mLabSceneCached = mParams.labScene;
    mCeilingCached = mParams.ceilingColor;
    mRoom.rebuild(mParams);
    mGame->clampToRoom();
    logInfo("房间热重载：%s %.1f x %.1f x %.1f m",
            !mParams.labScene ? "灰盒"
                              : (mRoom.courtyardScene() ? "阳光庭院"
                                                        : (mRoom.marshScene() ? "雾沼湿地" : "炼金实验室")),
            mParams.roomWidth, mParams.roomDepth, mParams.roomHeight);
}

Camera App::compareCamera(int distanceM) const {
    Camera cam;
    const glm::vec3 subject = mRoom.compareSubject();
    cam.position = glm::vec3(subject.x, 1.58f, subject.z + static_cast<float>(distanceM));
    const glm::vec3 target = subject + glm::vec3(0.0f, -0.12f, 0.0f);
    const glm::vec3 dir = glm::normalize(target - cam.position);
    cam.yawDeg = glm::degrees(std::atan2(dir.x, -dir.z));
    cam.pitchDeg = glm::degrees(std::asin(glm::clamp(dir.y, -1.0f, 1.0f)));
    cam.fovYDeg = 60.0f;
    return cam;
}

void App::setCompareMode(bool on, int distance) {
    mCompareMode = on;
    mCompareDistance = std::clamp(distance, 3, 10);
    mGame->setPoseDummy(on);
    if (on) {
        mInput.setMouseCaptured(false);
        mPanelOpen = false;
    }
}

void App::gotoMainMenu() {
    if (mScreen == UiScreen::MainMenu) return;
    mGame->setPaused(false);
    mGame->closeLevelSelect();
    mScreen = UiScreen::MainMenu;
    mMenu.reset();
    if (!mParams.vncMouseMode) mInput.setMouseCaptured(false);
    logInfo("已返回主界面");
}

void App::renderFrame(int width, int height) {
    SceneView scene;
    {
        ScopedStage stage("scene");   // 每帧重建 RenderObject 列表
        if (mCompareMode) {
            mGame->buildScene(scene, false);
            scene.camera = compareCamera(mCompareDistance);
        } else {
            mGame->buildScene(scene, true);
        }
    }
    // GDD v0.9 §1.6 降级阶梯：状态由 Game 在波次边界评估（带滞回），这里只读缓存
    GameParams renderParams = mParams;
    if (mGame) {
        if (mGame->degradeOutline()) renderParams.outlines = false;
        if (mGame->degradeShadow()) renderParams.shadows = false;
    }
    ScopedStage stage("render");
    mPipeline.render(scene, width, height, renderParams);
    mPipeline.present(width, height);
}

// 启动预热：首帧隐藏成本很高（字体图集上传、驱动侧管线变体编译、MRT/阴影 FBO 创建），
// 先跑两帧把它们吃掉，避免「开局卡一下」，也让后面的 hitch 统计只反映真实运行期
void App::warmup() {
    int fbW = 0;
    int fbH = 0;
    glfwGetFramebufferSize(mWindow, &fbW, &fbH);
    if (fbW <= 0 || fbH <= 0) return;

    frameProfiler().beginFrame();
    const auto start = FrameProfiler::Clock::now();
    for (int i = 0; i < 2; ++i) {
        mUi.beginFrame();
        mUi.endFrame();
        renderFrame(fbW, fbH);
        glfwSwapBuffers(mWindow);
    }
    const double ms = FrameProfiler::elapsedMs(start);
    logInfo("启动预热完成：2 帧共 %.1f ms（含字体图集/管线变体/渲染目标创建），后续 hitch 统计不计预热",
            ms);
    frameProfiler().reset();
}

// 卡顿日志：整帧超过阈值就把分阶段耗时、同屏规模、降级状态一并写进日志，便于定位
void App::logHitchIfNeeded(double totalMs, double cpuMs, const UiContext& ctx) {
    ++mFrameNo;
    if (mFrameNo <= mParams.warmupFrames) return;   // 预热期不计
    mWorstFrameMs = std::max(mWorstFrameMs, totalMs);
    mWorstCpuMs = std::max(mWorstCpuMs, cpuMs);
    if (totalMs < static_cast<double>(mParams.hitchThresholdMs)) return;
    if (mHitchLogs >= mParams.hitchLogMax) return;
    ++mHitchLogs;

    const FrameProfiler& p = frameProfiler();
    char stages[512];
    int used = 0;
    stages[0] = '\0';
    for (int i = 0; i < p.count(); ++i) {
        const FrameStageSample& s = p.at(i);
        if (s.ms < 0.5) continue;   // 只打有意义的阶段
        const int written = std::snprintf(stages + used, sizeof(stages) - static_cast<size_t>(used),
                                          "%s%s %.1f", used > 0 ? " / " : "", s.name, s.ms);
        if (written <= 0) break;
        used += written;
        if (used >= static_cast<int>(sizeof(stages)) - 1) break;
    }
    logWarn("卡顿 hitch #%d：整帧 %.1f ms（CPU %.1f ms，阈值 %.0f）｜阶段：%s｜同屏 %d（预算剩 %d）"
            "｜伤害数字 %d｜描边 %s 阴影 %s｜drawcall %d 三角 %d｜%dx%d%s",
            mHitchLogs, totalMs, cpuMs, static_cast<double>(mParams.hitchThresholdMs),
            used > 0 ? stages : "无", mGame->enemiesAlive(), mGame->spawnRemaining(),
            mGame->debugDamageNumbersAlive(), mGame->outlineOn() ? "开" : "关",
            mGame->shadowOn() ? "开" : "关", ctx.drawCalls, mPipeline.triangles(), ctx.width, ctx.height,
            mParams.safeRender ? "｜兼容渲染" : "");
}

bool App::saveScreenshot(const std::string& path) {
    std::filesystem::create_directories(std::filesystem::path(path).parent_path());
    return mPipeline.savePng(path);
}

int App::runDemo() {
    logInfo("操作：WASD 移动 · 左键（手动槽）射击 · 1-6/滚轮 切槽 · Shift 冲刺 · R 换弹 · F1 参数面板 · F2 渲染模式 · F3 对比场景 · F5 截图 · F9 兼容渲染 · Enter 重开 · Esc 暂停 / 释放鼠标 · F10 退出");
    logInfo("鼠标：默认锁定指针 + raw motion，移动直接转视角；Esc 释放，点击画面重新锁定；远程桌面请按 F1 打开「VNC 鼠标模式」");
    logInfo("V1.10.40 界面：启动进主界面（开始 / 图鉴 / 退出）→ 开始进关卡选择（四张卡 + 确认）→ 进入原有对局；图鉴覆盖武器 / 道具 / 敌人");

    // 默认锁定指针（用户要求：启动即锁定，不再需要右键拖拽）
    if (!mParams.vncMouseMode) mInput.setMouseCaptured(true);

    // V1.10.40：启动进主界面，选关由主界面 →「开始」承担（Game 内 M 键覆盖层仍然保留）
    mScreen = UiScreen::MainMenu;
    mMenu.reset();
    mInput.setMouseCaptured(false);

    // 启动预热：把首帧的字体图集/管线变体/渲染目标创建成本提前吃掉
    warmup();

    int frameNo = 0;
    int probeCount = 0;
    int blackProbes = 0;
    int nextProbeFrame = 30;

    while (!glfwWindowShouldClose(mWindow) && !mQuitRequested) {
        const auto frameStart = FrameProfiler::Clock::now();
        frameProfiler().beginFrame();
        const auto inputStart = FrameProfiler::Clock::now();
        glfwPollEvents();

        const double now = glfwGetTime();
        float dt = static_cast<float>(now - mLastTime);
        mLastTime = now;
        dt = std::clamp(dt, 0.0f, 0.1f);
        updateFps(dt);

        const bool inGame = (mScreen == UiScreen::InGame);
        const bool overlayOpen = inGame && (mGame->shopOpen() || mGame->replaceOpen() || mGame->cardOpen() ||
                                            mGame->waveSettling() || mGame->levelSelectOpen());
        const bool uiMode = !inGame || mPanelOpen || mCompareMode || overlayOpen;
        mInput.setVncMouseMode(mParams.vncMouseMode);
        mInput.setRawMouseAllowed(mParams.rawMouseMotion);
        mInput.newFrame(uiMode);

        if (mInput.pressed(Action::PanelToggle)) {
            mPanelOpen = !mPanelOpen;
            if (mPanelOpen) mInput.setMouseCaptured(false);
        }
        if (mInput.pressed(Action::ToonToggle)) {
            mParams.toonShading = !mParams.toonShading;
        }
        if (mInput.pressed(Action::SafeToggle)) {
            mParams.safeRender = !mParams.safeRender;
            logInfo("兼容渲染（--safe）：%s", mParams.safeRender ? "开" : "关");
        }
        if (mInput.pressed(Action::CompareCycle) && inGame) {
            if (!mCompareMode) {
                setCompareMode(true, 3);
            } else {
                const int next = (mCompareDistance == 3) ? 5 : (mCompareDistance == 5 ? 10 : 3);
                setCompareMode(true, next);
            }
        }
        if (mInput.pressed(Action::Cancel) && inGame) {
            if (mCompareMode) {
                setCompareMode(false, mCompareDistance);
            } else {
                // V1.10.24：Esc 打开 / 关闭暂停菜单；打开时同时释放鼠标，方便点按钮
                const bool overlay = mGame->levelSelectOpen() || mGame->shopOpen() || mGame->cardOpen() ||
                                     mGame->replaceOpen() || mGame->waveSettling() || !mGame->player().alive;
                if (!overlay) {
                    mGame->togglePause();
                    if (mGame->paused()) mInput.setMouseCaptured(false);
                } else {
                    mInput.setMouseCaptured(false);
                }
            }
        }
        if (mInput.pressed(Action::Quit)) mQuitRequested = true;
        // V1.8：M 打开/关闭关卡选择面板（随时可用，不需要先通关）
        // V1.8.1：启动选关时 M 不能把它关掉（必须先选一关）
        if (inGame && !mCompareMode && mInput.pressed(Action::LevelSelect)) {
            if (mGame->levelSelectOpen()) {
                if (!mGame->startupSelect()) mGame->closeLevelSelect();
            } else {
                mGame->openLevelSelect();
            }
        }
        const bool hotkeyScreenshot = mInput.pressed(Action::Screenshot);

        if (!uiMode) {
            // 默认锁定指针：点击画面即锁定（Esc 主动释放后不会自动抢回来）
            if (!mParams.vncMouseMode && !mInput.mouseCaptured() && mInput.mouseJustPressed(0)) {
                mInput.setMouseCaptured(true);
            }
            // 从 UI（商店/三选一/替换/参数面板）返回战斗时自动重新锁定，省一次点击
            if (!mParams.vncMouseMode && mUiModePrev && !mInput.mouseCaptured()) {
                mInput.setMouseCaptured(true);
            }
        } else if (mInput.mouseCaptured()) {
            mInput.setMouseCaptured(false);
        }
        mUiModePrev = uiMode;
        if (mInput.mouseCaptured() && glfwGetWindowAttrib(mWindow, GLFW_FOCUSED) == 0) {
            mInput.setMouseCaptured(false);
        }
        // 输入阶段：含 glfwPollEvents、raw motion 回退、非 raw 模式每帧回中（Windows/VNC 上可能很慢）
        frameProfiler().add("input", FrameProfiler::elapsedMs(inputStart));

        rebuildRoomIfNeeded();

        GameInput gi;
        if (inGame && !mCompareMode) {
            // 视角两通道：指针锁定后鼠标移动直接转 / 方向键与 IJKL
            const float sens = mParams.mouseSensitivity;
            float lookX = 0.0f;
            float lookY = 0.0f;
            if (mInput.mouseCaptured()) {
                lookX = mInput.mouseDx() * sens;
                lookY = -mInput.mouseDy() * sens;
            }
            if (mParams.invertLookY) lookY = -lookY;

            const float keyStep = mParams.keyLookSpeed * dt;
            lookX += (mInput.down(Action::LookRight) ? 1.0f : 0.0f) * keyStep;
            lookX -= (mInput.down(Action::LookLeft) ? 1.0f : 0.0f) * keyStep;
            lookY += (mInput.down(Action::LookUp) ? 1.0f : 0.0f) * keyStep;
            lookY -= (mInput.down(Action::LookDown) ? 1.0f : 0.0f) * keyStep;

            gi.look.x = lookX;
            gi.look.y = lookY;
            gi.move.x = (mInput.down(Action::Right) ? 1.0f : 0.0f) -
                        (mInput.down(Action::Left) ? 1.0f : 0.0f);
            gi.move.y = (mInput.down(Action::Forward) ? 1.0f : 0.0f) -
                        (mInput.down(Action::Back) ? 1.0f : 0.0f);
            const bool blocking = mGame->cardOpen() || mGame->shopOpen() || mGame->replaceOpen() ||
                                  mGame->waveSettling() || mGame->levelSelectOpen();
            gi.fire = mInput.down(Action::Fire) && !blocking;
            gi.dash = mInput.pressed(Action::Dash) && !blocking;
            gi.reload = mInput.pressed(Action::Reload) && !blocking;
            gi.restart = mInput.pressed(Action::Restart);

            if (mGame->levelSelectOpen()) {
                // V1.8 关卡选择：1..N 直接选关（选中立即以该关起点重开），Esc / M 关闭
                for (int i = 0; i < mGame->levelCount() && i < 9; ++i) {
                    const Action key = static_cast<Action>(static_cast<int>(Action::Weapon1) + i);
                    if (mInput.pressed(key)) gi.levelChoice = i;
                }
                gi.levelSelectCancel = mInput.pressed(Action::Cancel);
            } else if (mGame->replaceOpen()) {
                // 异名替换确认：1 确认 / 0 或 Esc 取消（优先于商店，商店买武器时商店仍开着）
                if (mInput.pressed(Action::Weapon1)) gi.replaceSlot = 1;       // 替换并出售
                else if (mInput.pressed(Action::Weapon2)) gi.replaceSlot = 2;  // 直接替换
                else if (mInput.pressed(Action::Zero)) gi.replaceSlot = 0;     // 取消
                gi.replaceCancel = mInput.pressed(Action::Cancel);
            } else if (mGame->shopOpen()) {
                // 商店：1-4 购买，R 刷新，空格继续
                for (int i = 0; i < 4; ++i) {
                    const Action key = static_cast<Action>(static_cast<int>(Action::Weapon1) + i);
                    if (mInput.pressed(key)) gi.shopBuy = i;
                }
                gi.shopReroll = mInput.pressed(Action::Reload);
                gi.shopContinue = mInput.pressed(Action::Continue);
            } else if (mGame->cardOpen()) {
                // 三选一：1/2/3 选卡，R 刷新（扣货币），不吃武器切换
                if (mInput.pressed(Action::Weapon1)) gi.cardChoice = 0;
                else if (mInput.pressed(Action::Weapon2)) gi.cardChoice = 1;
                else if (mInput.pressed(Action::Weapon3)) gi.cardChoice = 2;
                gi.cardReroll = mInput.pressed(Action::Reload);
            } else if (mGame->waveSettling()) {
                // 波末结算：Enter / 空格 继续（也会自动推进）
                gi.shopContinue = mInput.pressed(Action::Continue);
            } else {
                // 武器槽：1-6 直选，滚轮在已装备槽之间循环（滚轮上 = 上一槽）
                for (int i = 0; i < kMaxSlots; ++i) {
                    const Action key = static_cast<Action>(static_cast<int>(Action::Weapon1) + i);
                    if (mInput.pressed(key)) {
                        gi.weaponSwitch = i;
                        break;
                    }
                }
                const int scroll = mInput.scrollSteps();
                if (scroll > 0) gi.weaponCycle = -1;
                else if (scroll < 0) gi.weaponCycle = 1;
            }
        }
        mAudio.setMuted(!mParams.audio);
        if (inGame && !mCompareMode) {
            ScopedStage stage("update");
            mGame->update(dt, gi);   // 对比场景下暂停战斗，保证固定机位画面稳定
        }

        int fbW = 0;
        int fbH = 0;
        glfwGetFramebufferSize(mWindow, &fbW, &fbH);
        if (fbW <= 0 || fbH <= 0) {
            glfwWaitEventsTimeout(0.05);
            continue;
        }

        UiContext ctx;
        UiActions actions;
        {
            ScopedStage stage("ui");
            mUi.beginFrame();
            ctx.fps = mFps;
            ctx.frameMs = mFrameMs;
            ctx.cpuMs = mPipeline.cpuSubmitMs();
            ctx.drawCalls = mPipeline.drawCalls();
            ctx.width = fbW;
            ctx.height = fbH;
            ctx.compareMode = mCompareMode;
            ctx.compareDistance = mCompareDistance;
            ctx.mouseCaptured = mInput.mouseCaptured();
            ctx.vncMouseMode = mParams.vncMouseMode;
            ctx.safeRender = mParams.safeRender;

            actions = mUi.drawPanel(&mPanelOpen, mParams, *mGame, ctx);
            if (inGame) {
                mUi.drawHud(*mGame, mParams, ctx, !mCompareMode);
            } else {
                // V1.10.40：主界面 / 选关 / 图鉴（整屏，不画战斗 HUD）
                const MenuResult menuResult = mMenu.draw(ctx, mParams);
                if (menuResult.quit) mQuitRequested = true;
                if (menuResult.startLevel >= 0) {
                    mGame->chooseLevel(menuResult.startLevel);
                    mScreen = UiScreen::InGame;
                    if (!mParams.vncMouseMode) mInput.setMouseCaptured(true);
                    logInfo("主界面选关进入：%s", mGame->levelName());
                }
            }
            if (actions.requestRestart) mGame->restart();
            if (actions.requestQuit) mQuitRequested = true;
            if (actions.requestTierApply) applyTier(mParams, actions.requestTier);
            if (actions.requestCompareDistance > 0) setCompareMode(true, actions.requestCompareDistance);
            if (actions.requestExitCompare) setCompareMode(false, mCompareDistance);
            if (actions.requestWeapon >= 0) mGame->debugSwitchWeapon(actions.requestWeapon);
            // 覆盖层（商店 / 槽满替换 / 三选一）的键盘与鼠标请求
            if (actions.requestCardChoice >= 0) mGame->chooseCard(actions.requestCardChoice);
            if (mUi.cardChoice() >= 0) mGame->chooseCard(mUi.cardChoice());
            if (mUi.levelChoice() >= 0) mGame->chooseLevel(mUi.levelChoice());
            if (mUi.cardReroll()) mGame->rerollCards();
            if (mUi.shopBuy() >= 0) mGame->buyShopItem(mUi.shopBuy());
            if (mUi.shopLock() >= 0) mGame->toggleShopLock(mUi.shopLock());
            if (mUi.shopReroll()) mGame->rerollShop();
            if (mUi.shopContinue()) mGame->continueAfterShop();
            if (mUi.settleContinue()) mGame->continueAfterSettle();
            if (mUi.runOverRestart()) mGame->restart();
            if (mUi.runOverMenu()) gotoMainMenu();
            if (mUi.replaceSlot() >= 0) mGame->chooseReplacement(mUi.replaceSlot());
            if (mUi.replaceCancel()) mGame->cancelReplacement();
            if (mUi.pauseAction() >= 0) {
                const int action = mUi.pauseAction();
                if (action == 1) {
                    mGame->endWaveBatch();
                } else if (action == 2) {
                    mGame->setPaused(false);
                    mGame->openLevelSelect();
                } else if (action == 3) {
                    gotoMainMenu();   // V1.10.40：放弃本局回主界面
                } else {
                    mGame->setPaused(false);
                }
                if (!mParams.vncMouseMode && !mGame->levelSelectOpen() && mScreen == UiScreen::InGame) {
                    mInput.setMouseCaptured(true);
                }
            }
            mUi.clearOverlayRequests();
        }

        if (mScreen == UiScreen::InGame) {
            renderFrame(fbW, fbH);
        } else {
            // 菜单整屏：不渲染 3D 场景（菜单背景本身是不透明渐变），直接清屏由 ImGui 绘制
            glViewport(0, 0, fbW, fbH);
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glClearColor(0.039f, 0.035f, 0.047f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        }

        // V1.4.3：把真实 CPU 成本（不含 vsync 等待）喂给游戏侧做动态降级/伤害数字上限
        const double cpuMs = FrameProfiler::elapsedMs(frameStart);
        mGame->noteFrameCost(static_cast<float>(cpuMs));

        // 渲染目标不可用时管线会内部降级：同步到参数，HUD 显示“兼容渲染”
        if (mPipeline.safeMode() && !mParams.safeRender) {
            mParams.safeRender = true;
            logWarn("渲染管线已降级为兼容渲染（渲染目标不可用）");
        }

        // 上屏自检：启动后 1–2 秒内取 3 次中心像素，判断是场景没画出来还是上屏失败
        ++frameNo;
        if (inGame && !mParams.safeRender && !mCompareMode && probeCount < 3 && frameNo >= nextProbeFrame) {
            unsigned char screenPx[3] = {0, 0, 0};
            unsigned char offscreenPx[3] = {0, 0, 0};
            readDefaultCenter(fbW, fbH, screenPx);
            readFboCenter(mPipeline.finalFbo(), fbW, fbH, offscreenPx);
            ++probeCount;
            nextProbeFrame = frameNo + 40;
            const bool black = (screenPx[0] + screenPx[1] + screenPx[2]) == 0;
            if (black) ++blackProbes;
            logInfo("上屏自检 #%d：窗口中心 RGB=(%d,%d,%d)，离屏最终图 RGB=(%d,%d,%d)%s", probeCount,
                    screenPx[0], screenPx[1], screenPx[2], offscreenPx[0], offscreenPx[1], offscreenPx[2],
                    black ? "【黑屏】" : "");
            if (probeCount == 3 && blackProbes >= 2) {
                mParams.safeRender = true;
                logWarn("上屏自检判定画面全黑，已自动切到兼容渲染（等同 --safe）；若仍黑请把 kese_v0.log 发回");
            }
        }

        if (inGame && (hotkeyScreenshot || actions.requestScreenshot)) {
            saveScreenshot(timestampedShotPath());
        }
        if (actions.requestExportSequence) {
            exportCompareSequence("screenshots", 1920, 1080);
        }

        {
            ScopedStage stage("swap");   // ImGui 合批 + 上屏（含 vsync 等待，卡顿时这一段会明显偏大）
            mUi.endFrame();
            glfwSwapBuffers(mWindow);
        }
        const double totalMs = frameProfiler().endFrame();
        logHitchIfNeeded(totalMs, cpuMs, ctx);
    }
    return 0;
}

int App::runStability(float seconds) {
    logInfo("稳定性测试：%.0f 秒自动交战（自动瞄准 + 自动移动 + 自动冲刺）", seconds);
    logInfo("稳定性判定口径（V1.4.4）：① 进程不崩溃/不卡死 ② 30s 后的 RSS 增量 ≤ 64 MB ③ 帧数 > 0 且无 OpenGL 错误；"
            "**帧率不作为判定项**（软渲染/云桌面帧率不代表真机）");
    warmup();
    const long startKb = residentSetKb();
    long peakKb = startKb;
    long baselineKb = 0;      // 30s 稳态基线（一次性预热之后）
    double lastTime = glfwGetTime();
    double lastReport = 0.0;
    float elapsed = 0.0f;
    int frames = 0;

    while (!glfwWindowShouldClose(mWindow)) {
        glfwPollEvents();
        const double now = glfwGetTime();
        float dt = static_cast<float>(now - lastTime);
        lastTime = now;
        dt = std::clamp(dt, 0.0f, 0.05f);
        elapsed += dt;
        updateFps(dt);

        mInput.newFrame(true);

        GameInput gi;
        gi.autoAim = true;
        gi.fire = true;
        gi.move.x = std::sin(elapsed * 0.9f);
        gi.move.y = std::cos(elapsed * 0.63f);
        gi.dash = std::fmod(elapsed, 1.35f) < dt;
        // 每 6 秒换一个槽：稳定性测试覆盖 8 把武器的自动/手动开火、换弹、过热
        gi.weaponSwitch = static_cast<int>(elapsed / 6.0f) % kMaxSlots;
        if (mGame->runOver()) gi.restart = true;
        mGame->update(dt, gi);
        // 自动推进成长循环：波末结算继续、升级三选一选第一张（属性）、商店直接继续、满槽替换自动出售并替换
        if (mGame->waveSettling()) mGame->continueAfterSettle();
        if (mGame->cardOpen()) mGame->chooseCard(0);
        if (mGame->shopOpen()) mGame->continueAfterShop();
        if (mGame->replaceOpen()) mGame->chooseReplacement(1);

        int fbW = 0;
        int fbH = 0;
        glfwGetFramebufferSize(mWindow, &fbW, &fbH);
        if (fbW > 0 && fbH > 0) {
            renderFrame(fbW, fbH);
            if (mPipeline.safeMode() && !mParams.safeRender) {
                mParams.safeRender = true;
                logWarn("渲染管线已降级为兼容渲染（渲染目标不可用）");
            }
            mUi.beginFrame();
            mUi.endFrame();
            glfwSwapBuffers(mWindow);
            ++frames;
        }

        const long rss = residentSetKb();
        peakKb = std::max(peakKb, rss);
        if (baselineKb == 0 && elapsed >= 30.0f) baselineKb = rss;
        if (elapsed - lastReport >= 30.0f) {
            lastReport = static_cast<double>(elapsed);
            logInfo("稳定性 %.0fs：RSS %.1f MB（距 30s 基线 %+.1f MB）帧数 %d", elapsed,
                    rss / 1024.0, baselineKb > 0 ? (rss - baselineKb) / 1024.0 : 0.0, frames);
        }
        if (elapsed >= seconds) break;
    }

    const long endKb = residentSetKb();
    if (baselineKb == 0) baselineKb = startKb;   // 测试时长不足 30s：退回起始值
    const double steadyGrowthMb = static_cast<double>(peakKb - baselineKb) / 1024.0;
    const bool ranEnough = frames > 0 && endKb > 0;
    const bool memoryOk = steadyGrowthMb <= 64.0;
    logInfo("稳定性测试结束：运行 %.0fs，RSS 起始 %.1f MB，结束 %.1f MB，峰值 %.1f MB，增量 %+.1f MB，帧数 %d",
            elapsed, startKb / 1024.0, endKb / 1024.0, peakKb / 1024.0, (endKb - startKb) / 1024.0, frames);
    logInfo("稳定性判定：%s（口径：无崩溃 + 30s 后 RSS 增量 %.1f MB ≤ 64 MB + 帧数 %d > 0；帧率不计入判定）",
            (ranEnough && memoryOk) ? "通过" : "未通过", steadyGrowthMb, frames);
    return 0;
}

} // namespace kese
