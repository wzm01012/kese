#include "core/Input.h"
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
    {GLFW_KEY_UNKNOWN, GLFW_KEY_UNKNOWN},     // LookDrag（鼠标右键）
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
    glfwSetInputMode(mWindow, GLFW_CURSOR, captured ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
    // 注意：不启用 GLFW_RAW_MOUSE_MOTION。Xvnc/noVNC 下 raw motion 会给出恒定的伪增量，
    // 导致视角持续低头（已实测复现）；改用虚拟光标增量在各环境都稳定。
}

void Input::setVncMouseMode(bool vnc) {
    if (vnc == mVncMode) return;
    mVncMode = vnc;
    // VNC 模式下不允许锁定指针：Xvnc 不支持 GLFW_CURSOR_DISABLED，
    // 锁定后光标仍是绝对坐标，每帧增量 = 光标相对窗口中心的偏移，会变成持续转圈
    if (vnc && mCaptured) setMouseCaptured(false);
}

void Input::newFrame(bool blockMouseButtons) {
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
    mKeys[static_cast<int>(Action::LookDrag)] = mMouseDown[1];   // GLFW: 1 = 右键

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
        // 拖拽接近边缘时尝试回中；warp 不生效则最多丢一帧，不会持续转
        if (mKeys[static_cast<int>(Action::LookDrag)] && winW > 0 && winH > 0) {
            constexpr double kEdgeMargin = 48.0;
            if (x < kEdgeMargin || y < kEdgeMargin || x > winW - kEdgeMargin || y > winH - kEdgeMargin) {
                const double cx = winW * 0.5;
                const double cy = winH * 0.5;
                glfwSetCursorPos(mWindow, cx, cy);
                mLastX = cx;
                mLastY = cy;
                mIgnoreNextDelta = true;
            }
        }
    }

    // 限幅而不是丢弃：既防切换锁定/回中产生的超大增量瞬间翻转，也保留快速甩动
    constexpr float kMaxDelta = 150.0f;
    mMouseDx = std::clamp(dx, -kMaxDelta, kMaxDelta);
    mMouseDy = std::clamp(dy, -kMaxDelta, kMaxDelta);
}

} // namespace kese
