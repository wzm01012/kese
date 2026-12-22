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
    LookDrag,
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

    // 右键拖拽转视角（VNC / 无指针锁定环境可用）
    bool lookDragging() const { return mKeys[static_cast<int>(Action::LookDrag)]; }

    // VNC 兼容鼠标模式：不锁定指针，只靠右键拖拽 / 键盘转视角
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
    bool mVncMode = true;
    bool mIgnoreNextDelta = false;
};

} // namespace kese
