#include "core/Input.h"
#include "core/Log.h"
#include "gfx/GLCommon.h"
#include <algorithm>
#include <cmath>

namespace kese {
namespace {

// 每个动作最多两个键位；第二键位用于 VNC 等没有鼠标的环境
struct KeyPair { int primary; int secondary; };

constexpr KeyPair kKeys[] = {
    {GLFW_KEY_W, GLFW_KEY_UNKNOWN},           // Forward
    {GLFW_KEY_S, GLFW_KEY_UNKNOWN},           // Back
    {GLFW_KEY_A, GLFW_KEY_UNKNOWN},           // Left
    {GLFW_KEY_D, GLFW_KEY_UNKNOWN},           // Right
    {GLFW_KEY_LEFT_SHIFT, GLFW_KEY_UNKNOWN},  // Dash
    {GLFW_KEY_R, GLFW_KEY_UNKNOWN},           // Reload
    {GLFW_KEY_UNKNOWN, GLFW_KEY_UNKNOWN},     // Fire（鼠标左键）
    {GLFW_KEY_LEFT, GLFW_KEY_J},              // LookLeft
    {GLFW_KEY_RIGHT, GLFW_KEY_L},             // LookRight
    {GLFW_KEY_UP, GLFW_KEY_I},                // LookUp
    {GLFW_KEY_DOWN, GLFW_KEY_K},              // LookDown
    {GLFW_KEY_F1, GLFW_KEY_UNKNOWN},          // PanelToggle
    {GLFW_KEY_F2, GLFW_KEY_UNKNOWN},          // ToonToggle
    {GLFW_KEY_F3, GLFW_KEY_UNKNOWN},          // CompareCycle
    {GLFW_KEY_F5, GLFW_KEY_UNKNOWN},          // Screenshot
    {GLFW_KEY_ENTER, GLFW_KEY_UNKNOWN},       // Restart
    {GLFW_KEY_F10, GLFW_KEY_UNKNOWN},         // Quit
    {GLFW_KEY_ESCAPE, GLFW_KEY_UNKNOWN},      // Cancel
    {GLFW_KEY_1, GLFW_KEY_UNKNOWN},           // Weapon1
    {GLFW_KEY_2, GLFW_KEY_UNKNOWN},           // Weapon2
    {GLFW_KEY_3, GLFW_KEY_UNKNOWN},           // Weapon3
    {GLFW_KEY_4, GLFW_KEY_UNKNOWN},           // Weapon4
    {GLFW_KEY_5, GLFW_KEY_UNKNOWN},           // Weapon5
    {GLFW_KEY_6, GLFW_KEY_UNKNOWN},           // Weapon6
    {GLFW_KEY_F9, GLFW_KEY_UNKNOWN},          // SafeToggle（兼容渲染）
    {GLFW_KEY_SPACE, GLFW_KEY_ENTER},         // Continue（商店/确认）
    {GLFW_KEY_0, GLFW_KEY_UNKNOWN},           // Zero（槽满替换时取消）
    {GLFW_KEY_M, GLFW_KEY_UNKNOWN},           // LevelSelect（V1.8：关卡自选）
};

} // namespace

void Input::latchPress(int key) {
    for (int i = 0; i < static_cast<int>(Action::Count); ++i) {
        if (kKeys[i].primary == key || kKeys[i].secondary == key) {
            mPendingPress[i] = true;
            return;
        }
    }
}

void Input::latchMousePress(int button) {
    if (button >= 0 && button < 8) mPendingMousePress[button] = true;
}

void Input::latchScroll(double dy) {
    mScrollAccum += dy;
}

namespace {
void keyCallbackThunk(GLFWwindow* window, int key, int scancode, int action, int mods) {
    (void)scancode;
    (void)mods;
    if (action != GLFW_PRESS) return;
    auto* self = static_cast<Input*>(glfwGetWindowUserPointer(window));
    if (self) self->latchPress(key);
}

void mouseButtonCallbackThunk(GLFWwindow* window, int button, int action, int mods) {
    (void)mods;
    if (action != GLFW_PRESS) return;
    auto* self = static_cast<Input*>(glfwGetWindowUserPointer(window));
    if (self) self->latchMousePress(button);
}

void scrollCallbackThunk(GLFWwindow* window, double xoffset, double yoffset) {
    (void)xoffset;
    auto* self = static_cast<Input*>(glfwGetWindowUserPointer(window));
    if (self) self->latchScroll(yoffset);
}
} // namespace

void Input::init(GLFWwindow* window) {
    mWindow = window;
    mKeys.fill(false);
    mPrevKeys.fill(false);
    mPressed.fill(false);
    mReleased.fill(false);
    mPendingPress.fill(false);
    mMouseJustPressed.fill(false);
    mPendingMousePress.fill(false);
    mScrollAccum = 0.0;
    mScrollSteps = 0;
    glfwSetWindowUserPointer(window, this);
    glfwSetKeyCallback(window, keyCallbackThunk);
    glfwSetMouseButtonCallback(window, mouseButtonCallbackThunk);
    glfwSetScrollCallback(window, scrollCallbackThunk);
}

void Input::setMouseCaptured(bool captured) {
    if (captured == mCaptured) return;
    mCaptured = captured;
    mHasLast = false;
    mSkipFrames = 2;   // 禁用/恢复光标的那一帧可能出现一次大跳变，先丢两帧
    mSawRawDelta = false;
    mRawIdleSeconds = 0.0;
    mLastPollTime = 0.0;
    if (!captured) mRawFallback = false;
    glfwSetInputMode(mWindow, GLFW_CURSOR, captured ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
    applyRawMouseMotion();
}

void Input::setRawMouseAllowed(bool allowed) {
    if (allowed == mRawAllowed) return;
    mRawAllowed = allowed;
    applyRawMouseMotion();
}

// V1.4.2：非 VNC 模式启用 raw mouse motion。
// V1.2 曾为兼容 Xvnc 把它全局关掉，结果是锁定指针后只能依赖虚拟光标增量；
// 而部分平台（Xvfb / 远程桌面 / 某些窗口管理器）在 GLFW_CURSOR_DISABLED 下不会自动回中，
// 增量恒为 0 —— 表现就是「点击锁定后画面不动」。VNC 模式（不锁定指针）保持关闭。
void Input::applyRawMouseMotion() {
    const bool wantRaw = mCaptured && !mVncMode && mRawAllowed && glfwRawMouseMotionSupported() != 0;
    // 即使状态没变也重申一次：窗口重新聚焦后 GLFW 的 raw 开关可能被重置
    if (wantRaw) glfwSetInputMode(mWindow, GLFW_RAW_MOUSE_MOTION, GLFW_TRUE);
    else if (mRawMotion) glfwSetInputMode(mWindow, GLFW_RAW_MOUSE_MOTION, GLFW_FALSE);
    if (wantRaw != mRawMotion) {
        logInfo("鼠标：raw motion %s（锁定=%s / VNC=%s）", wantRaw ? "开" : "关", mCaptured ? "是" : "否",
                mVncMode ? "是" : "否");
    }
    mRawMotion = wantRaw;
    if (wantRaw) {
        mRawFallback = false;
        mSawRawDelta = false;
        mRawIdleSeconds = 0.0;
    }
}

void Input::recenterCursor(int winW, int winH) {
    if (winW <= 0 || winH <= 0) return;
    const double cx = static_cast<double>(winW) * 0.5;
    const double cy = static_cast<double>(winH) * 0.5;
    glfwSetCursorPos(mWindow, cx, cy);
    mLastX = cx;
    mLastY = cy;
    mHasLast = true;
}

void Input::setVncMouseMode(bool vnc) {
    if (vnc == mVncMode) return;
    mVncMode = vnc;
    // VNC 模式下不允许锁定指针：Xvnc 不支持 GLFW_CURSOR_DISABLED，
    // 锁定后光标仍是绝对坐标，每帧增量 = 光标相对窗口中心的偏移，会变成持续转圈
    if (vnc && mCaptured) setMouseCaptured(false);
    applyRawMouseMotion();
}

void Input::newFrame(bool blockMouseButtons) {
    const double now = glfwGetTime();
    float frameDt = (mLastPollTime > 0.0) ? static_cast<float>(now - mLastPollTime) : 0.0f;
    mLastPollTime = now;
    frameDt = std::clamp(frameDt, 0.0f, 0.25f);

    mPrevKeys = mKeys;
    mMousePrev = mMouseDown;

    for (int i = 0; i < static_cast<int>(Action::Count); ++i) {
        bool down = false;
        if (kKeys[i].primary != GLFW_KEY_UNKNOWN) {
            down = down || glfwGetKey(mWindow, kKeys[i].primary) == GLFW_PRESS;
        }
        if (kKeys[i].secondary != GLFW_KEY_UNKNOWN) {
            down = down || glfwGetKey(mWindow, kKeys[i].secondary) == GLFW_PRESS;
        }
        mKeys[i] = down;
    }

    for (int b = 0; b < 8; ++b) {
        mMouseDown[b] = glfwGetMouseButton(mWindow, b) == GLFW_PRESS || mPendingMousePress[b];
        mMouseJustPressed[b] = mMouseDown[b] && !mMousePrev[b];
        mPendingMousePress[b] = false;
    }
    mKeys[static_cast<int>(Action::Fire)] = mMouseDown[0] && !blockMouseButtons;

    for (int i = 0; i < static_cast<int>(Action::Count); ++i) {
        mPressed[i] = (mKeys[i] && !mPrevKeys[i]) || mPendingPress[i];
        mReleased[i] = !mKeys[i] && mPrevKeys[i];
        mPendingPress[i] = false;
    }

    // 滚轮按整格取用，余量留到下一帧（触控板会产生小数增量）
    mScrollSteps = 0;
    while (mScrollAccum >= 1.0) {
        ++mScrollSteps;
        mScrollAccum -= 1.0;
    }
    while (mScrollAccum <= -1.0) {
        --mScrollSteps;
        mScrollAccum += 1.0;
    }

    double x = 0.0;
    double y = 0.0;
    int winW = 0;
    int winH = 0;
    glfwGetWindowSize(mWindow, &winW, &winH);
    glfwGetCursorPos(mWindow, &x, &y);
    if (!mHasLast) {
        mLastX = x;
        mLastY = y;
        mHasLast = true;
    }
    float dx = static_cast<float>(x - mLastX);
    float dy = static_cast<float>(y - mLastY);
    mLastX = x;
    mLastY = y;

    // 上一帧刚做过回中：若 warp 没生效（Xvnc 常见），这里会看到一次大跳变，直接丢掉
    if (mIgnoreNextDelta) {
        mIgnoreNextDelta = false;
        if (std::abs(dx) > 20.0f || std::abs(dy) > 20.0f) {
            dx = 0.0f;
            dy = 0.0f;
        }
    }

    if (!mCaptured) {
        // 光标已跑出窗口：不累计，避免 Xvnc 下残留增量让视角一直转
        if (winW > 0 && winH > 0 && (x < 0.0 || y < 0.0 || x > winW || y > winH)) {
            dx = 0.0f;
            dy = 0.0f;
        }
    }

    // 限幅而不是丢弃：既防切换锁定/回中产生的超大增量瞬间翻转，也保留快速甩动
    constexpr float kMaxDelta = 150.0f;
    dx = std::clamp(dx, -kMaxDelta, kMaxDelta);
    dy = std::clamp(dy, -kMaxDelta, kMaxDelta);

    // 锁定后前两帧：清掉禁用光标 / 首次回中带来的跳变
    if (mSkipFrames > 0) {
        --mSkipFrames;
        dx = 0.0f;
        dy = 0.0f;
    }

    if (mCaptured) {
        // V1.4.8：回中交给 GLFW（CURSOR_DISABLED 下它每次 poll 都会把系统光标拉回中心）。
        // 应用层以前在 raw 模式贴近边缘、以及非 raw 模式每一帧都调 glfwSetCursorPos，
        // 高帧率下会和 GLFW 自己的回中相互覆盖、丢鼠标增量（表现就是视角突然卡死）。
        // 现在只在兼容模式真正贴边时补一次，并丢弃回中带来的跳变。
        if (!mRawMotion) {
            const bool nearEdge = winW > 0 && winH > 0 &&
                                  (std::abs(x - winW * 0.5) > winW * 0.35 || std::abs(y - winH * 0.5) > winH * 0.35);
            if (nearEdge) {
                mIgnoreNextDelta = true;
                recenterCursor(winW, winH);
            }
        }

        // 健康鼠标静置（瞄准停顿 / 看怪堆）不算异常：只有本次锁定后从未收到 raw 增量、
        // 且连续 2 秒零增量，才判定环境不支持 raw 并切到虚拟光标（VNC / Xvfb 等）。
        if (mRawMotion) {
            if (dx != 0.0f || dy != 0.0f) {
                mSawRawDelta = true;
                mRawIdleSeconds = 0.0;
            } else {
                mRawIdleSeconds += frameDt;
                if (mouseRawFallbackNeeded(mRawMotion, mSawRawDelta, mRawIdleSeconds)) {
                    mRawMotion = false;
                    mRawFallback = true;
                    mRawIdleSeconds = 0.0;
                    glfwSetInputMode(mWindow, GLFW_RAW_MOUSE_MOTION, GLFW_FALSE);
                    mHasLast = false;
                    mSkipFrames = 2;
                    logInfo("鼠标：raw motion 不可用（从未收到增量），切到虚拟光标兼容模式");
                }
            }
        }
    }

    mMouseDx = dx;
    mMouseDy = dy;
}

} // namespace kese
