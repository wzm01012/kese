#include "app/App.h"
#include "core/Log.h"

#include <algorithm>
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
        if (fileExists(c + "/shaders/toon.frag")) return c;
    }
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

} // namespace

bool App::init(int width, int height, const char* title, bool hidden) {
    mWidth = width;
    mHeight = height;

    glfwSetErrorCallback(glfwErrorCallback);
    if (!glfwInit()) {
        logError("GLFW 初始化失败");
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
        logError("窗口/GL 上下文创建失败（需要 OpenGL 4.5 Core）");
        glfwTerminate();
        return false;
    }
    glfwMakeContextCurrent(mWindow);
    glfwSwapInterval(1);

    if (!gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress))) {
        logError("glad 加载 OpenGL 函数失败");
        return false;
    }
    logInfo("OpenGL %s | 渲染器 %s", reinterpret_cast<const char*>(glGetString(GL_VERSION)),
            reinterpret_cast<const char*>(glGetString(GL_RENDERER)));

    mAssetRoot = findAssetRoot();
    logInfo("资源根目录：%s", mAssetRoot.c_str());

    if (!mPipeline.init(mAssetRoot + "/shaders")) {
        logError("渲染管线初始化失败");
        return false;
    }
    // 输入回调先注册，ImGui 后端会链式调用已有回调
    mInput.init(mWindow);
    if (!mUi.init(mWindow, mAssetRoot + "/assets/fonts/ui_cjk.otf")) {
        logError("UI 初始化失败");
        return false;
    }

    mRoom.rebuild(mParams);
    mRoomWidthCached = mParams.roomWidth;
    mRoomDepthCached = mParams.roomDepth;
    mGame = std::make_unique<Game>(mRoom, mParams);
    mAudio.init();                      // 没有音频设备就自动静音，不影响游戏
    mGame->setAudio(&mAudio);

    mLastTime = glfwGetTime();
    return true;
}

void App::shutdown() {
    mGame.reset();
    mAudio.shutdown();
    mUi.shutdown();
    mPipeline.shutdown();
    if (mWindow) glfwDestroyWindow(mWindow);
    mWindow = nullptr;
    glfwTerminate();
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
    if (!colorChanged &&
        std::abs(mParams.roomWidth - mRoomWidthCached) < 0.01f &&
        std::abs(mParams.roomDepth - mRoomDepthCached) < 0.01f) {
        return;
    }
    mRoomWidthCached = mParams.roomWidth;
    mRoomDepthCached = mParams.roomDepth;
    mCeilingCached = mParams.ceilingColor;
    mRoom.rebuild(mParams);
    mGame->clampToRoom();
    logInfo("房间尺寸热重载：%.1f x %.1f m", mParams.roomWidth, mParams.roomDepth);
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

void App::renderFrame(int width, int height) {
    SceneView scene;
    if (mCompareMode) {
        mGame->buildScene(scene, false);
        scene.camera = compareCamera(mCompareDistance);
    } else {
        mGame->buildScene(scene, true);
    }
    mPipeline.render(scene, width, height, mParams);
    mPipeline.present(width, height);
}

bool App::saveScreenshot(const std::string& path) {
    std::filesystem::create_directories(std::filesystem::path(path).parent_path());
    return mPipeline.savePng(path);
}

int App::runDemo() {
    logInfo("操作：WASD 移动 · 鼠标左键射击 · 1-4 / 滚轮 换武器 · Shift 冲刺 · R 换弹 · F1 参数面板 · F2 渲染模式 · F3 对比场景 · F5 截图 · Enter 重开 · Esc 释放鼠标 · F10 退出");

    while (!glfwWindowShouldClose(mWindow) && !mQuitRequested) {
        glfwPollEvents();

        const double now = glfwGetTime();
        float dt = static_cast<float>(now - mLastTime);
        mLastTime = now;
        dt = std::clamp(dt, 0.0f, 0.1f);
        updateFps(dt);

        const bool uiMode = mPanelOpen || mCompareMode;
        mInput.setVncMouseMode(mParams.vncMouseMode);
        mInput.newFrame(uiMode);

        if (mInput.pressed(Action::PanelToggle)) {
            mPanelOpen = !mPanelOpen;
            if (mPanelOpen) mInput.setMouseCaptured(false);
        }
        if (mInput.pressed(Action::ToonToggle)) {
            mParams.toonShading = !mParams.toonShading;
        }
        if (mInput.pressed(Action::CompareCycle)) {
            if (!mCompareMode) {
                setCompareMode(true, 3);
            } else {
                const int next = (mCompareDistance == 3) ? 5 : (mCompareDistance == 5 ? 10 : 3);
                setCompareMode(true, next);
            }
        }
        if (mInput.pressed(Action::Cancel)) {
            if (mCompareMode) {
                setCompareMode(false, mCompareDistance);
            } else {
                mInput.setMouseCaptured(false);
            }
        }
        if (mInput.pressed(Action::Quit)) mQuitRequested = true;
        const bool hotkeyScreenshot = mInput.pressed(Action::Screenshot);

        if (!uiMode) {
            // VNC 鼠标模式下永不锁定指针，只认右键拖拽
            if (!mParams.vncMouseMode && !mInput.mouseCaptured() && mInput.mouseJustPressed(0)) {
                mInput.setMouseCaptured(true);
            }
        } else if (mInput.mouseCaptured()) {
            mInput.setMouseCaptured(false);
        }
        if (mInput.mouseCaptured() && glfwGetWindowAttrib(mWindow, GLFW_FOCUSED) == 0) {
            mInput.setMouseCaptured(false);
        }

        rebuildRoomIfNeeded();

        GameInput gi;
        if (!mCompareMode) {
            // 视角三通道：指针锁定自由视角 / 右键拖拽（VNC 友好）/ 方向键或 IJKL
            const float sens = mParams.mouseSensitivity;
            float lookX = 0.0f;
            float lookY = 0.0f;
            const bool dragging = mInput.lookDragging();
            if (mInput.mouseCaptured() || dragging) {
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
            gi.fire = mInput.down(Action::Fire);
            gi.dash = mInput.pressed(Action::Dash);
            gi.reload = mInput.pressed(Action::Reload);
            gi.restart = mInput.pressed(Action::Restart);

            // 武器切换：1-4 直选，滚轮循环（滚轮上 = 上一把）
            if (mInput.pressed(Action::Weapon1)) gi.weaponSwitch = 0;
            else if (mInput.pressed(Action::Weapon2)) gi.weaponSwitch = 1;
            else if (mInput.pressed(Action::Weapon3)) gi.weaponSwitch = 2;
            else if (mInput.pressed(Action::Weapon4)) gi.weaponSwitch = 3;

            const int scroll = mInput.scrollSteps();
            if (scroll > 0) gi.weaponCycle = -1;
            else if (scroll < 0) gi.weaponCycle = 1;
        }
        mAudio.setMuted(!mParams.audio);
        if (!mCompareMode) {
            mGame->update(dt, gi);   // 对比场景下暂停战斗，保证固定机位画面稳定
        }

        int fbW = 0;
        int fbH = 0;
        glfwGetFramebufferSize(mWindow, &fbW, &fbH);
        if (fbW <= 0 || fbH <= 0) {
            glfwWaitEventsTimeout(0.05);
            continue;
        }

        mUi.beginFrame();
        UiContext ctx;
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

        const UiActions actions = mUi.drawPanel(&mPanelOpen, mParams, *mGame, ctx);
        mUi.drawHud(*mGame, mParams, ctx, !mCompareMode);
        if (actions.requestRestart) mGame->restart();
        if (actions.requestQuit) mQuitRequested = true;
        if (actions.requestTierApply) applyTier(mParams, actions.requestTier);
        if (actions.requestCompareDistance > 0) setCompareMode(true, actions.requestCompareDistance);
        if (actions.requestExitCompare) setCompareMode(false, mCompareDistance);
        if (actions.requestWeapon >= 0) mGame->debugSwitchWeapon(actions.requestWeapon);

        renderFrame(fbW, fbH);

        if (hotkeyScreenshot || actions.requestScreenshot) {
            saveScreenshot(timestampedShotPath());
        }
        if (actions.requestExportSequence) {
            exportCompareSequence("screenshots", 1920, 1080);
        }

        mUi.endFrame();
        glfwSwapBuffers(mWindow);
    }
    return 0;
}

int App::runStability(float seconds) {
    logInfo("稳定性测试：%.0f 秒自动交战（自动瞄准 + 自动移动 + 自动冲刺）", seconds);
    const long startKb = residentSetKb();
    long peakKb = startKb;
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
        // 每 8 秒换一把武器：稳定性测试同时覆盖四把武器的开火/换弹/过热路径
        gi.weaponSwitch = static_cast<int>(elapsed / 8.0f) % kWeaponCount;
        if (mGame->demoFinished() || !mGame->player().alive) {
            gi.restart = true;
        }
        mGame->update(dt, gi);

        int fbW = 0;
        int fbH = 0;
        glfwGetFramebufferSize(mWindow, &fbW, &fbH);
        if (fbW > 0 && fbH > 0) {
            renderFrame(fbW, fbH);
            mUi.beginFrame();
            mUi.endFrame();
            glfwSwapBuffers(mWindow);
            ++frames;
        }

        const long rss = residentSetKb();
        peakKb = std::max(peakKb, rss);
        if (elapsed - lastReport >= 30.0f) {
            lastReport = static_cast<double>(elapsed);
            logInfo("稳定性 %.0fs：RSS %.1f MB（增量 %+.1f MB）帧数 %d", elapsed,
                    rss / 1024.0, (rss - startKb) / 1024.0, frames);
        }
        if (elapsed >= seconds) break;
    }

    const long endKb = residentSetKb();
    logInfo("稳定性测试结束：运行 %.0fs，RSS 起始 %.1f MB，结束 %.1f MB，峰值 %.1f MB，增量 %+.1f MB，帧数 %d",
            elapsed, startKb / 1024.0, endKb / 1024.0, peakKb / 1024.0, (endKb - startKb) / 1024.0, frames);
    return 0;
}

} // namespace kese
