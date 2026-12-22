#pragma once
#include <string>
#include <imgui.h>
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
    bool vncMouseMode = false;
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

    // 覆盖层面板里点击的返回值
    int cardChoice() const { return mCardChoice; }
    bool cardReroll() const { return mCardReroll; }
    int shopBuy() const { return mShopBuy; }
    bool shopReroll() const { return mShopReroll; }
    bool shopContinue() const { return mShopContinue; }
    int replaceSlot() const { return mReplaceSlot; }
    bool replaceCancel() const { return mReplaceCancel; }
    void clearOverlayRequests();

private:
    void drawCardPanel(Game& game, const UiContext& ctx);
    void drawShopPanel(Game& game, const GameParams& params, const UiContext& ctx);
    void drawAttrPanel(Game& game, const GameParams& params, const ImVec2& a, const ImVec2& b);
    void drawReplacePanel(Game& game, const UiContext& ctx);
    void drawEnemyBars(Game& game, const GameParams& params, const UiContext& ctx, const ImVec2& screen);
    void drawDamageNumbers(Game& game, const ImVec2& screen);
    void drawBossBar(Game& game, const ImVec2& screen);
    void drawStashBar(Game& game, const GameParams& params, const UiContext& ctx);
    void drawStashSlotRow(Game& game, const GameParams& params, float centerX, float y, bool compact);

    float mScale = 1.0f;
    int mCardChoice = -1;
    bool mCardReroll = false;
    int mShopBuy = -1;
    bool mShopReroll = false;
    bool mShopContinue = false;
    int mReplaceSlot = -1;
    bool mReplaceCancel = false;
    float mAttrScroll = 0.0f;   // 属性面板滚动位置

    // —— 暂存区拖拽（GDD v0.9 §2）——
    int mDragStash = -1;        // 正在拖的暂存格
    int mLastStashClickIndex = -1;   // V1.4.4：双击整理用的上次点击格
    double mLastStashClickTime = -1.0;
    float mDropFlash[6] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    std::string mStashToast;
    float mStashToastTimer = 0.0f;
    ImVec2 mSlotRectA[6];
    ImVec2 mSlotRectB[6];
    bool mSlotRectValid[6] = {false, false, false, false, false, false};
};

} // namespace kese
