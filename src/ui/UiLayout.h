#pragma once
#include <algorithm>

namespace kese {

// V1.10.0：HUD / 结算 / 升级卡的纯布局计算（不依赖 ImGui / GL）。
// 目的：把"哪个矩形在哪、彼此不重叠"变成可离线断言的纯数学，沙箱无 GL 也能测。
struct LayRect {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;
    float right() const { return x + w; }
    float bottom() const { return y + h; }
    bool empty() const { return w <= 0.0f || h <= 0.0f; }
};

inline bool layOverlap(const LayRect& a, const LayRect& b, float eps = 0.5f) {
    return a.x < b.right() - eps && b.x < a.right() - eps && a.y < b.bottom() - eps && b.y < a.bottom() - eps;
}

inline bool layInside(const LayRect& r, float sw, float sh, float eps = 0.5f) {
    return r.x >= -eps && r.y >= -eps && r.right() <= sw + eps && r.bottom() <= sh + eps;
}

// —— 战斗 HUD：底部单排武器栏 + 其上方一行生命 / 闪避 / 武器状态，再上方道具格 ——
struct HudLayout {
    LayRect weaponBar;
    LayRect slots[6];
    LayRect healthBar;
    LayRect healthLabel;
    LayRect dashBar;
    LayRect dashLabel;
    LayRect weaponState;
    LayRect itemGrid;
    LayRect hint;
    LayRect fps;
    // V1.10.6：右上角「醒目状态组」= 货币 + 本波剩余时间（大字号，靠右上角不挡准心）
    LayRect statusCluster;
    LayRect currencyPill;
    LayRect timerPill;
};

inline HudLayout computeHudLayout(float sw, float sh) {
    HudLayout l;
    const float margin = 20.0f;
    const float gap = 8.0f;
    const float barW = std::min(sw - margin * 2.0f, 100.0f * 6.0f + gap * 5.0f);
    const float chipW = (barW - gap * 5.0f) / 6.0f;
    const float barH = 46.0f;
    l.weaponBar = { (sw - barW) * 0.5f, sh - margin - barH, barW, barH };
    for (int i = 0; i < 6; ++i) {
        l.slots[i] = { l.weaponBar.x + static_cast<float>(i) * (chipW + gap), l.weaponBar.y, chipW, barH };
    }

    const float healthW = std::min(300.0f, sw * 0.30f);
    l.healthBar = { 36.0f, l.weaponBar.y - 46.0f, healthW, 20.0f };
    l.healthLabel = { 36.0f, l.healthBar.y - 24.0f, healthW, 18.0f };

    l.dashBar = { sw * 0.5f - 90.0f, l.weaponBar.y - 36.0f, 180.0f, 10.0f };
    l.dashLabel = { sw * 0.5f - 60.0f, l.dashBar.y - 24.0f, 120.0f, 18.0f };

    l.weaponState = { sw - 36.0f - 220.0f, l.weaponBar.y - 52.0f, 220.0f, 40.0f };

    const float gridCell = 30.0f;
    const float gridGap = 4.0f;
    l.itemGrid = { 36.0f, l.healthLabel.y - 12.0f - (gridCell * 4.0f + gridGap * 3.0f),
                   gridCell * 6.0f + gridGap * 5.0f, gridCell * 4.0f + gridGap * 3.0f };

    l.hint = { 36.0f, 12.0f, std::min(560.0f, sw - 72.0f), 58.0f };
    l.fps = { sw - 36.0f - 300.0f, 12.0f, 300.0f, 56.0f };

    // 状态组贴在右上角：渲染模式 / FPS 两行之下，与底部武器栏、左下道具格都不相交
    const float pillW = 172.0f;
    const float pillX = sw - margin - pillW;
    const float pillTop = l.hint.y + l.hint.h + 8.0f;   // 操作提示行之下
    l.currencyPill = { pillX, pillTop, pillW, 46.0f };
    l.timerPill = { pillX, l.currencyPill.bottom() + gap, pillW, 66.0f };
    l.statusCluster = { pillX, pillTop, pillW, l.timerPill.bottom() - pillTop };
    return l;
}

// —— 通关 / 阵亡结算：标题 + 2×2 战果卡 + 提示 + 单个继续按钮 ——
struct EndPanelLayout {
    LayRect panel;
    LayRect title;
    LayRect subtitle;
    LayRect stats[4];
    int statCount = 4;
    LayRect hint;
    LayRect button;
    // V1.10.40：主按钮右侧的「返回主界面」
    LayRect buttonAlt;
    LayRect footer;
};

inline EndPanelLayout computeEndPanelLayout(float sw, float sh) {
    EndPanelLayout l;
    const float panelW = std::clamp(sw - 80.0f, 460.0f, 760.0f);
    const float panelH = std::clamp(sh - 100.0f, 320.0f, 430.0f);
    l.panel = { (sw - panelW) * 0.5f, (sh - panelH) * 0.5f, panelW, panelH };

    const float pad = 22.0f;
    l.title = { l.panel.x + pad, l.panel.y + 18.0f, panelW - pad * 2.0f, 34.0f };
    l.subtitle = { l.panel.x + pad, l.panel.y + 58.0f, panelW - pad * 2.0f, 22.0f };

    const float gap = 12.0f;
    const float gridTop = l.panel.y + 92.0f;
    const float cardW = (panelW - pad * 2.0f - gap) * 0.5f;
    const float cardH = std::clamp((panelH - 270.0f) * 0.5f, 44.0f, 64.0f);
    for (int i = 0; i < 4; ++i) {
        const int col = i % 2;
        const int row = i / 2;
        l.stats[i] = { l.panel.x + pad + static_cast<float>(col) * (cardW + gap),
                       gridTop + static_cast<float>(row) * (cardH + gap), cardW, cardH };
    }
    l.hint = { l.panel.x + pad, gridTop + cardH * 2.0f + gap + 10.0f, panelW - pad * 2.0f, 20.0f };

    const float btnH = 46.0f;
    const float btnY = std::max(l.hint.y + 26.0f, l.panel.bottom() - 86.0f);
    const float mainW = 220.0f;
    const float altW = 176.0f;
    const float btnGap = 12.0f;
    const float totalW = mainW + btnGap + altW;
    const float bx = (sw - totalW) * 0.5f;
    l.button = {bx, btnY, mainW, btnH};
    l.buttonAlt = {bx + mainW + btnGap, btnY, altW, btnH};
    l.footer = {l.panel.x + pad, btnY + btnH + 8.0f, panelW - pad * 2.0f, 18.0f};
    return l;
}

// —— 升级三选一：横向卡片 + 刷新按钮 + 底注 ——
struct CardPanelLayout {
    LayRect title;
    LayRect cards[3];
    int count = 0;
    LayRect reroll;
    LayRect footer;
};

inline CardPanelLayout computeCardPanelLayout(float sw, float sh, int count) {
    CardPanelLayout l;
    l.count = std::clamp(count, 0, 3);
    if (l.count <= 0) return l;
    const float gap = 26.0f;
    const float cardW = std::clamp((sw - 64.0f - gap * 2.0f) / 3.0f, 210.0f, 300.0f);
    const float cardH = std::clamp(sh * 0.36f, 190.0f, 214.0f);
    const float totalW = cardW * static_cast<float>(l.count) + gap * static_cast<float>(l.count - 1);
    const float x0 = (sw - totalW) * 0.5f;
    const float y0 = sh * 0.5f - cardH * 0.5f + 10.0f;
    l.title = { x0, y0 - 46.0f, totalW, 24.0f };
    for (int i = 0; i < l.count; ++i) {
        l.cards[i] = { x0 + static_cast<float>(i) * (cardW + gap), y0, cardW, cardH };
    }
    l.reroll = { sw * 0.5f - 116.0f, y0 + cardH + 22.0f, 232.0f, 40.0f };
    l.footer = { x0, l.reroll.bottom() + 12.0f, totalW, 20.0f };
    return l;
}

} // namespace kese
