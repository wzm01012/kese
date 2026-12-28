#pragma once
#include <string>
#include <vector>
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

    // V1.10.40：整屏菜单用的两档字号（26 副标题 / 56 标题），与正文 18 同图集烘焙
    ImFont* fontTitle() const { return mFontTitle; }
    ImFont* fontSub() const { return mFontSub; }

    // V1.9.0：资产图标（GL 纹理 id，0 = 无图标 → 回退文字标记）
    void setWeaponIcons(const std::vector<unsigned int>& ids) { mWeaponIcons = ids; }
    void setItemIcons(const std::vector<unsigned int>& ids) { mItemIcons = ids; }
    // V1.10.0：身体部位 / 属性图标（按 StatIconId 索引）
    void setStatIcons(const std::vector<unsigned int>& ids) { mStatIcons = ids; }

    // 覆盖层面板里点击的返回值
    int cardChoice() const { return mCardChoice; }
    bool cardReroll() const { return mCardReroll; }
    int shopBuy() const { return mShopBuy; }
    int shopLock() const { return mShopLock; }
    bool shopReroll() const { return mShopReroll; }
    bool shopContinue() const { return mShopContinue; }
    bool settleContinue() const { return mSettleContinue; }
    bool runOverRestart() const { return mRunOverRestart; }
    // V1.10.40：阵亡 / 通关面板的「返回主界面」
    bool runOverMenu() const { return mRunOverMenu; }
    int levelChoice() const { return mLevelChoice; }
    // V1.10.24：ESC 暂停菜单按钮 —— -1 无 / 0 继续 / 1 结束本批次 / 2 打开关卡选择
    int pauseAction() const { return mPauseAction; }
    int replaceSlot() const { return mReplaceSlot; }
    bool replaceCancel() const { return mReplaceCancel; }
    void clearOverlayRequests();

private:
    void drawCardPanel(Game& game, const UiContext& ctx);
    void drawShopPanel(Game& game, const GameParams& params, const UiContext& ctx);
    void drawSettlePanel(Game& game, const UiContext& ctx);
    void drawRunOverPanel(Game& game, const UiContext& ctx);
    void drawLevelSelectPanel(Game& game, const UiContext& ctx);
    void drawPausePanel(Game& game, const UiContext& ctx);
    void drawRangeRing(Game& game, const UiContext& ctx, const ImVec2& screen);
    void drawAttrPanel(Game& game, const GameParams& params, const ImVec2& a, const ImVec2& b);
    void drawReplacePanel(Game& game, const UiContext& ctx);
    void drawEnemyBars(Game& game, const GameParams& params, const UiContext& ctx, const ImVec2& screen);
    void drawDamageNumbers(Game& game, const ImVec2& screen);
    void drawBossBar(Game& game, const ImVec2& screen);

    float mScale = 1.0f;
    ImFont* mFontTitle = nullptr;
    ImFont* mFontSub = nullptr;
    std::vector<unsigned int> mWeaponIcons;   // 按 WeaponId 索引
    std::vector<unsigned int> mItemIcons;     // 按 passiveItems() 索引
    std::vector<unsigned int> mStatIcons;     // 按 StatIconId 索引（V1.10.0）
    int mCardChoice = -1;
    bool mCardReroll = false;
    int mShopBuy = -1;
    int mShopLock = -1;   // V1.10.6：点货架锁图标
    bool mShopReroll = false;
    bool mShopContinue = false;
    bool mSettleContinue = false;
    bool mRunOverRestart = false;
    bool mRunOverMenu = false;
    int mLevelChoice = -1;
    int mPauseAction = -1;
    int mReplaceSlot = -1;
    bool mReplaceCancel = false;
    float mAttrScroll = 0.0f;   // 属性面板滚动位置
};

} // namespace kese
