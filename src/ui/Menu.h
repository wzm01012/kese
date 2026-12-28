#pragma once
#include <imgui.h>
#include <string>
#include <vector>
#include "core/Params.h"
#include "ui/Codex.h"
#include "ui/Ui.h"
#include "ui/UiLayout.h"

namespace kese {

// V1.10.40：整屏状态机——启动进主界面，开始 → 关卡选择 → 进游戏；图鉴独立一屏。
enum class UiScreen { MainMenu = 0, LevelSelect, Codex, InGame };

struct MenuResult {
    bool quit = false;       // 主界面「退出」：结束进程
    int startLevel = -1;     // >=0：确认进入该关（App 调 Game::chooseLevel）
};

// 主界面 / 关卡选择 / 图鉴三屏的自绘 UI（沿用 Ui 的 ImDrawList 直接绘制风格，
// 不依赖 ImGui 的窗口/控件布局，避免与战斗 HUD 的坐标体系混在一起）。
class Menu {
public:
    void setFonts(ImFont* title, ImFont* sub) {
        mTitleFont = title;
        mSubFont = sub;
    }
    void setIcons(const std::vector<unsigned int>& weaponIcons, const std::vector<unsigned int>& itemIcons) {
        mWeaponIcons = weaponIcons;
        mItemIcons = itemIcons;
    }
    // V1.10.42：四关真实截图（GL 纹理 id，0 = 缺失 → 回退到矢量场景缩略）
    void setLevelShots(const std::vector<unsigned int>& shots) { mLevelShots = shots; }

    UiScreen screen() const { return mScreen; }
    void setScreen(UiScreen screen) {
        if (mScreen != screen) mEnterTime = ImGui::GetTime();
        mScreen = screen;
    }
    void reset() {
        mScreen = UiScreen::MainMenu;
        mEnterTime = ImGui::GetTime();
        mLevelSel = 0;
        mCodexTab = 0;
        mCodexSel = 0;
    }

    // 画当前屏并处理点击 / 键盘；ctx 只用于尺寸，params 用于取武器数值
    MenuResult draw(const UiContext& ctx, const GameParams& params);

    // 截图 / 自检用（不产生交互）
    void skipIntro() { mEnterTime = -1.0e6; }   // V1.10.42：跳过入场动效，直接取终态
    int levelSelected() const { return mLevelSel; }
    void setLevelSelected(int index) { mLevelSel = index; }
    void setCodexTab(int tab) {
        mCodexTab = tab;
        mCodexSel = 0;
    }
    int codexTab() const { return mCodexTab; }
    void setCodexSelected(int index) { mCodexSel = index; }

private:
    void drawBackdrop(ImDrawList* dl, const ImVec2& screen) const;
    void drawMainMenu(ImDrawList* dl, const ImVec2& screen, MenuResult& out);
    void drawLevelSelect(ImDrawList* dl, const ImVec2& screen, MenuResult& out);
    void drawCodex(ImDrawList* dl, const ImVec2& screen, const GameParams& params);
    void drawBackButton(ImDrawList* dl, const LayRect& rect, bool& clicked) const;
    void drawEntryIcon(ImDrawList* dl, const CodexEntry& entry, const ImVec2& center, float size) const;
    // V1.10.42：关卡缩略（真实截图优先，缺失回退矢量场景）
    void drawLevelThumb(ImDrawList* dl, const LayRect& rect, LevelTheme theme, int levelIndex, bool detailed) const;

    ImFont* mTitleFont = nullptr;
    ImFont* mSubFont = nullptr;
    std::vector<unsigned int> mWeaponIcons;
    std::vector<unsigned int> mItemIcons;
    std::vector<unsigned int> mLevelShots;

    UiScreen mScreen = UiScreen::MainMenu;
    double mEnterTime = 0.0;   // V1.10.42：入场动效起点（切屏重置）
    int mLevelSel = 0;
    int mCodexTab = 0;
    int mCodexSel = 0;
};

} // namespace kese
