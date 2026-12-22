#pragma once
#include <array>
#include <cmath>

struct GLFWwindow;

namespace kese {

enum class Action {
    Forward,
    Back,
    Left,
    Right,
    Dash,
    Reload,
    Fire,
    LookLeft,
    LookRight,
    LookUp,
    LookDown,
    PanelToggle,
    ToonToggle,
    CompareCycle,
    Screenshot,
    Restart,
    Quit,
    Cancel,
    Weapon1,
    Weapon2,
    Weapon3,
    Weapon4,
    Weapon5,
    Weapon6,
    SafeToggle,
    Continue,
    Zero,
    Count
};

// V1.4.9：视角增量的真实来源（重要）
// GLFW 3.4 在 Windows 上 glfwGetCursorPos 走的是 _glfwGetCursorPosWin32 → GetCursorPos，
// 拿的是「系统光标」而不是 raw 增量；锁定指针时系统光标被 ClipCursor 夹在窗口内容区内，
// 只按一个方向转视角，光标必然贴到窗口边缘停住，之后增量恒为 0 —— 表现就是
// 「视角锁死、血条/击杀/帧率照常变化」。V1.4.8 的回退只在「本次锁定后从未收到增量」时生效，
// 贴边这条路径（已经收到过增量）覆盖不到，所以又锁死一次。
// 现在的判定：只要光标离开窗口中心的「安全区」，读完这一帧增量就把它拉回中心，
// 让下一次移动永远有可用增量；回中带来的跳变丢弃，不影响本帧已经算出的位移。
inline bool cursorNeedsRecenter(double x, double y, int winW, int winH, double zoneFrac = 0.22) {
    if (winW <= 0 || winH <= 0) return false;
    const double cx = static_cast<double>(winW) * 0.5;
    const double cy = static_cast<double>(winH) * 0.5;
    return std::abs(x - cx) > static_cast<double>(winW) * zoneFrac ||
           std::abs(y - cy) > static_cast<double>(winH) * zoneFrac;
}

// 已经贴到边界（±1.5 px）：哪怕还在安全区比例内也必须回中，否则增量会一直为 0。
inline bool cursorPinnedAtEdge(double x, double y, int winW, int winH, double bandPx = 1.5) {
    if (winW <= 0 || winH <= 0) return false;
    return x <= bandPx || y <= bandPx || x >= static_cast<double>(winW) - 1.0 - bandPx ||
           y >= static_cast<double>(winH) - 1.0 - bandPx;
}

// V1.4.9 输入停滞分级恢复（纯函数，便于 --verify 断言）
// stallSeconds：锁定状态下连续零增量的秒数；warps：这段停滞里已经做过几次回中。
// raw 模式：2 秒零增量，且（本次锁定从未收到增量 或 回中 ≥2 次仍无增量）→ 退回普通光标模式。
// 只有「静置但光标停在安全区内」不会触发，所以健康鼠标瞄准停顿不会被误切。
inline bool mouseRawFallbackNeeded(bool rawMotionOn, bool sawDelta, double stallSeconds, int warps) {
    if (!rawMotionOn || stallSeconds < 2.0) return false;
    return !sawDelta || warps >= 2;
}

// 兼容模式仍然零增量、且回中已经做过 ≥2 次（说明回中没生效 / 光标通道彻底不工作）→
// 重建一次指针捕获（GLFW 重新进入 GLFW_CURSOR_DISABLED 时会强制回中并重设基线）。
inline bool captureRebuildNeeded(bool rawMotionOn, double stallSeconds, int warps) {
    return !rawMotionOn && stallSeconds >= 2.0 && warps >= 2;
}

// 键鼠输入：每帧轮询，帧首计算按下/抬起边沿
class Input {
public:
    void init(GLFWwindow* window);
    // blockMouseButtons = true 时把鼠标按键交给 UI，不产生开火输入
    void newFrame(bool blockMouseButtons);

    bool down(Action a) const { return mKeys[static_cast<int>(a)]; }
    bool pressed(Action a) const { return mPressed[static_cast<int>(a)]; }
    bool released(Action a) const { return mReleased[static_cast<int>(a)]; }

    // 右键拖拽转视角已移除：默认锁定指针、鼠标移动直接转视角
    // VNC 兼容鼠标模式：不锁定指针，靠方向键 / IJKL 转视角（远程桌面用）
    void setVncMouseMode(bool vnc);
    bool vncMouseMode() const { return mVncMode; }

    bool mouseJustPressed(int button) const {
        if (button < 0 || button >= 8) return false;
        return mMouseJustPressed[button];
    }

    float mouseDx() const { return mMouseDx; }
    float mouseDy() const { return mMouseDy; }

    // 滚轮：一帧内的步数（向上 +1 / 向下 -1），用于武器循环切换
    int scrollSteps() const { return mScrollSteps; }

    void setMouseCaptured(bool captured);
    bool mouseCaptured() const { return mCaptured; }
    // 非 VNC 模式允许使用 GLFW_RAW_MOUSE_MOTION（V1.2 曾为兼容 Xvnc 全局关闭，
    // 导致部分环境锁定指针后 glfwGetCursorPos 增量恒为 0 → 视角不动）
    void setRawMouseAllowed(bool allowed);
    bool rawMouseMotion() const { return mRawMotion; }
    // 是否已回退到虚拟光标兼容模式（环境不支持 raw 时为 true，用于 HUD/日志诊断）
    bool virtualCursorFallback() const { return mRawFallback; }

    // 供 GLFW 回调置位：即使帧率很低也不会漏掉一次按下
    void latchPress(int key);
    void latchMousePress(int button);
    void latchScroll(double dy);

private:
    GLFWwindow* mWindow = nullptr;
    std::array<bool, static_cast<int>(Action::Count)> mKeys{};
    std::array<bool, static_cast<int>(Action::Count)> mPrevKeys{};
    std::array<bool, static_cast<int>(Action::Count)> mPressed{};
    std::array<bool, static_cast<int>(Action::Count)> mReleased{};

    std::array<bool, 8> mMouseDown{};
    std::array<bool, 8> mMousePrev{};
    std::array<bool, 8> mMouseJustPressed{};
    std::array<bool, 8> mPendingMousePress{};
    std::array<bool, static_cast<int>(Action::Count)> mPendingPress{};

    double mLastX = 0.0;
    double mLastY = 0.0;
    bool mHasLast = false;
    float mMouseDx = 0.0f;
    float mMouseDy = 0.0f;
    double mScrollAccum = 0.0;
    int mScrollSteps = 0;
    bool mCaptured = false;
    bool mVncMode = false;
    bool mIgnoreNextDelta = false;
    bool mRawAllowed = true;
    bool mRawMotion = false;
    bool mRawFallback = false;     // 已回退普通光标（环境拿不到可用增量）
    bool mSawDelta = false;        // 本次锁定后是否真的收到过增量
    double mStallSeconds = 0.0;    // 锁定状态下连续零增量累计秒数
    int mWarpsDuringStall = 0;     // 这段停滞里已经做过几次回中
    int mRebuildCount = 0;         // 重建指针捕获次数（诊断）
    double mLastRebuildTime = 0.0; // 上次重建时间，避免刷屏
    double mLastPollTime = 0.0;    // 上一帧 glfwGetTime，用于按真实时间累计停滞
    int mSkipFrames = 0;        // 锁定后前几帧丢弃（禁用光标可能带来一次大跳变）
    void applyRawMouseMotion();
    void recenterCursor(int winW, int winH);
};

} // namespace kese
