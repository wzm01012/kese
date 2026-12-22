#pragma once
#include <string>
#include "core/Params.h"
#include "game/Game.h"

struct GLFWwindow;

namespace kese {

struct UiContext {
    float fps = 0.0f;
    float frameMs = 0.0f;
    float cpuMs = 0.0f;
    int drawCalls = 0;
    int width = 0;
    int height = 0;
    bool compareMode = false;
    int compareDistance = 5;
    bool automation = false;
    bool mouseCaptured = true;
    bool vncMouseMode = true;
    bool safeRender = false;
};

struct UiActions {
    bool requestRestart = false;
    bool requestQuit = false;
    bool requestScreenshot = false;
    bool requestExportSequence = false;
    bool requestToggleToon = false;
    int requestCompareDistance = 0;
    bool requestExitCompare = false;
    int requestCardChoice = -1;
    PowerTier requestTier = PowerTier::Base;
    bool requestTierApply = false;
    int requestWeapon = -1;   // 面板里点武器按钮
};

class Ui {
public:
    bool init(GLFWwindow* window, const std::string& fontPath);
    void shutdown();

    void beginFrame();
    void endFrame();
    void drawHud(Game& game, const GameParams& params, const UiContext& ctx, bool drawHudElements);
    UiActions drawPanel(bool* open, GameParams& params, Game& game, const UiContext& ctx);

    bool wantsMouse() const;

    // 三选一面板里点击卡片的返回值（-1 = 没点）
    int cardChoice() const { return mCardChoice; }
    void clearCardChoice() { mCardChoice = -1; }

private:
    void drawCardPanel(Game& game, const UiContext& ctx);

    float mScale = 1.0f;
    int mCardChoice = -1;
};

} // namespace kese
