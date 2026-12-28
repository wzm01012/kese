#pragma once
#include <algorithm>
#include "ui/UiLayout.h"

namespace kese {

// ============================================================================
//  V1.10.40：主界面 / 关卡选择 / 图鉴的纯布局计算
//  与 UiLayout.h 同思路：不依赖 ImGui / GL，--verify 可以直接断言「矩形在屏内、
//  两两不重叠」，避免这类整屏界面在改字号 / 改分辨率后互相压字。
// ============================================================================

// —— 主界面：居中大标题 + 左侧竖排三按钮（开始 / 图鉴 / 退出）——
struct MainMenuLayout {
    LayRect title;       // 主标题（KESE）
    LayRect subtitle;    // 副标题（枪火回廊 / Gunfire Corridor）
    LayRect buttons[3];
    int buttonCount = 3;
    LayRect hint;        // 按钮下方操作提示
    LayRect version;     // 右下角版本号
};

inline MainMenuLayout computeMainMenuLayout(float sw, float sh) {
    MainMenuLayout l;
    const float pad = std::clamp(sw * 0.035f, 24.0f, 64.0f);
    const float btnW = std::clamp(sw * 0.125f, 168.0f, 236.0f);
    const float btnH = std::clamp(sh * 0.062f, 42.0f, 58.0f);
    const float gap = std::clamp(sh * 0.014f, 8.0f, 15.0f);
    float y = sh * 0.45f;
    for (int i = 0; i < 3; ++i) {
        l.buttons[i] = {pad, y, btnW, btnH};
        y += btnH + gap;
    }
    l.title = {sw * 0.5f - sw * 0.32f, sh * 0.105f, sw * 0.64f, sh * 0.15f};
    l.subtitle = {l.title.x, l.title.bottom() + 6.0f, l.title.w, 30.0f};
    l.hint = {pad, l.buttons[2].bottom() + 24.0f, std::max(btnW + 40.0f, 300.0f), 22.0f};
    l.version = {sw - pad - 260.0f, sh - 38.0f, 260.0f, 22.0f};
    return l;
}

// —— 关卡选择：顶部返回 + 居中标题、左大预览卡、右信息面板 + 确认、底部四张缩略卡 ——
struct LevelSelectLayout {
    LayRect back;
    LayRect title;
    LayRect preview;
    LayRect info;
    LayRect confirm;     // 信息面板底部的「进入关卡」按钮
    LayRect cards[4];
    // V1.10.41：卡片内部拆成「缩略图 / 名称行 / 信息行」三个独立矩形。
    // 缩略图高度由卡片高度减去文字块反推，名称与难度各占一行，任何分辨率都不会压到一起。
    LayRect cardThumb[4];
    LayRect cardName[4];
    LayRect cardMeta[4];
    int cardCount = 0;
    LayRect hint;
    LayRect credits;
};

inline LevelSelectLayout computeLevelSelectLayout(float sw, float sh, int count) {
    LevelSelectLayout l;
    l.cardCount = std::clamp(count, 0, 4);
    const float pad = std::clamp(sw * 0.022f, 20.0f, 44.0f);
    l.back = {pad, pad * 0.72f, 132.0f, 40.0f};
    l.title = {sw * 0.5f - 260.0f, pad * 0.64f, 520.0f, 46.0f};

    const float gap = std::clamp(sw * 0.012f, 10.0f, 20.0f);
    // 卡片内部尺寸：6px 内边距 + 缩略图 + 6px 间隔 + 名称行 20 + 5px 间隔 + 信息行 24
    const float cardPad = 6.0f;
    const float thumbGap = 6.0f;
    const float nameH = 20.0f;
    const float metaH = 24.0f;
    const float lineGap = 5.0f;
    const float textH = nameH + lineGap + metaH;
    const float minThumbH = 40.0f;
    // 卡片高度下限由内容反推（V1.10.41 起不再用 0.135h + 92 的死常量，
    // 矮窗口下 92px 根本放不下「缩略图 + 两行文字」，这就是压字的根因）
    const float minCardH = cardPad * 2.0f + thumbGap + minThumbH + textH;
    const float cardH = std::clamp(sh * 0.145f, minCardH, 176.0f);
    const float hintReserve = 60.0f;   // 卡片下方：10 + 提示 22 + 2 + 致谢 20 + 留白
    const float cardsY = sh - pad - hintReserve - cardH;
    const float gridW = std::min(sw - pad * 2.0f, 4.0f * 330.0f + 3.0f * gap);
    const float cardW =
        (gridW - gap * static_cast<float>(std::max(l.cardCount - 1, 0))) / static_cast<float>(std::max(l.cardCount, 1));
    const float x0 = sw * 0.5f - gridW * 0.5f;
    for (int i = 0; i < l.cardCount; ++i) {
        l.cards[i] = {x0 + static_cast<float>(i) * (cardW + gap), cardsY, cardW, cardH};
        const float thumbH = std::max(cardH - cardPad * 2.0f - thumbGap - textH, minThumbH);
        l.cardThumb[i] = {l.cards[i].x + cardPad, l.cards[i].y + cardPad, cardW - cardPad * 2.0f, thumbH};
        l.cardName[i] = {l.cards[i].x + 10.0f, l.cardThumb[i].bottom() + thumbGap, cardW - 20.0f, nameH};
        l.cardMeta[i] = {l.cards[i].x + 10.0f, l.cardName[i].bottom() + lineGap, cardW - 20.0f, metaH};
    }

    const float top = l.title.bottom() + std::clamp(sh * 0.03f, 16.0f, 36.0f);
    const float contentH = std::max(cardsY - 26.0f - top, 180.0f);
    const float previewW = (gridW - 22.0f) * 0.57f;
    l.preview = {x0, top, previewW, contentH};
    l.info = {l.preview.right() + 22.0f, top, gridW - previewW - 22.0f, contentH};
    l.confirm = {l.info.x + 26.0f, l.info.bottom() - 78.0f, l.info.w - 52.0f, 54.0f};
    l.hint = {x0, cardsY + cardH + 10.0f, gridW, 22.0f};
    l.credits = {x0, l.hint.bottom() + 2.0f, gridW, 20.0f};
    return l;
}

// —— 图鉴：顶部返回 + 标题 + 三个分类标签、大面板（左图标网格 / 右详情）——
struct CodexLayout {
    LayRect back;
    LayRect title;
    LayRect tabs[3];
    int tabCount = 3;
    LayRect panel;
    LayRect grid;
    LayRect detail;
    LayRect hint;
};

inline CodexLayout computeCodexLayout(float sw, float sh) {
    CodexLayout l;
    const float pad = std::clamp(sw * 0.022f, 18.0f, 44.0f);
    l.back = {pad, pad * 0.72f, 132.0f, 40.0f};
    l.title = {sw * 0.5f - 260.0f, pad * 0.64f, 520.0f, 46.0f};

    const float tabW = std::clamp(sw * 0.115f, 116.0f, 160.0f);
    const float tabH = 42.0f;
    const float tabGap = 10.0f;
    const float tabsW = tabW * 3.0f + tabGap * 2.0f;
    const float tx = sw * 0.5f - tabsW * 0.5f;
    const float ty = l.back.bottom() + 14.0f;
    for (int i = 0; i < 3; ++i) {
        l.tabs[i] = {tx + static_cast<float>(i) * (tabW + tabGap), ty, tabW, tabH};
    }

    const float panelTop = ty + tabH + 12.0f;
    const float panelBottom = sh - pad - 26.0f;
    l.panel = {pad, panelTop, sw - pad * 2.0f, std::max(panelBottom - panelTop, 200.0f)};
    const float inner = std::clamp(sw * 0.008f, 10.0f, 18.0f);
    const float gridW = (l.panel.w - inner * 3.0f) * 0.60f;
    l.grid = {l.panel.x + inner, l.panel.y + inner, gridW, l.panel.h - inner * 2.0f};
    l.detail = {l.grid.right() + inner, l.grid.y, l.panel.w - gridW - inner * 3.0f, l.grid.h};
    l.hint = {l.panel.x, l.panel.bottom() + 4.0f, l.panel.w, 20.0f};
    return l;
}

} // namespace kese
