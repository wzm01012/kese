#pragma once
#include <array>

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
    int mSkipFrames = 0;        // 锁定后前几帧丢弃（禁用光标可能带来一次大跳变）
    int mZeroDeltaFrames = 0;   // raw 模式连续零增量计数（自动回退兜底）
    void applyRawMouseMotion();
    void recenterCursor(int winW, int winH);
};

} // namespace kese
