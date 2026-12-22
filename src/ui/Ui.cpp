#include "ui/Ui.h"
#include "ui/UiGlyphs.h"
#include "core/Log.h"
#include "core/Profiler.h"
#include "gfx/GLCommon.h"

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>
#include <glm/glm.hpp>

namespace kese {
namespace {

void drawBar(ImDrawList* dl, ImVec2 pos, ImVec2 size, float ratio, ImU32 fill, ImU32 back, ImU32 border) {
    ratio = std::clamp(ratio, 0.0f, 1.0f);
    dl->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), back, 2.0f);
    if (ratio > 0.0f) {
        dl->AddRectFilled(pos, ImVec2(pos.x + size.x * ratio, pos.y + size.y), fill, 2.0f);
    }
    dl->AddRect(pos, ImVec2(pos.x + size.x, pos.y + size.y), border, 2.0f);
}

void textWithShadow(ImDrawList* dl, ImVec2 pos, ImU32 color, const char* text) {
    dl->AddText(ImVec2(pos.x + 1.0f, pos.y + 1.0f), IM_COL32(0, 0, 0, 190), text);
    dl->AddText(pos, color, text);
}

void textCentered(ImDrawList* dl, ImVec2 center, ImU32 color, const char* text) {
    const ImVec2 sz = ImGui::CalcTextSize(text);
    textWithShadow(dl, ImVec2(center.x - sz.x * 0.5f, center.y - sz.y * 0.5f), color, text);
}

// 从生成的字符表构造精确 GlyphRanges，只烘焙实际用到的字形
const ImWchar* uiGlyphRanges() {
    static ImVector<ImWchar> ranges;
    if (!ranges.empty()) return ranges.Data;

    std::vector<unsigned int> codepoints;
    const char* s = kUiGlyphUtf8;
    while (*s) {
        const unsigned char c = static_cast<unsigned char>(*s);
        unsigned int cp = 0;
        int extra = 0;
        if (c < 0x80) {
            cp = c;
        } else if ((c & 0xE0) == 0xC0) {
            cp = c & 0x1Fu;
            extra = 1;
        } else if ((c & 0xF0) == 0xE0) {
            cp = c & 0x0Fu;
            extra = 2;
        } else {
            cp = c & 0x07u;
            extra = 3;
        }
        ++s;
        for (int i = 0; i < extra && *s; ++i, ++s) {
            cp = (cp << 6) | (static_cast<unsigned char>(*s) & 0x3Fu);
        }
        if (cp >= 0x20) codepoints.push_back(cp);
    }
    std::sort(codepoints.begin(), codepoints.end());
    codepoints.erase(std::unique(codepoints.begin(), codepoints.end()), codepoints.end());

    ranges.reserve(static_cast<int>(codepoints.size()) * 2 + 1);
    for (unsigned int cp : codepoints) {
        ranges.push_back(static_cast<ImWchar>(cp));
        ranges.push_back(static_cast<ImWchar>(cp));
    }
    ranges.push_back(0);
    return ranges.Data;
}

} // namespace

bool Ui::init(GLFWwindow* window, const std::string& fontPath) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 4.0f;
    style.FrameRounding = 3.0f;
    style.WindowBorderSize = 1.0f;
    style.ItemSpacing.y = 4.0f;

    ImFontConfig cfg;
    cfg.OversampleH = 2;
    cfg.OversampleV = 2;
    cfg.GlyphRanges = uiGlyphRanges();
    if (!fontPath.empty()) {
        ImFont* font = io.Fonts->AddFontFromFileTTF(fontPath.c_str(), 18.0f, &cfg, cfg.GlyphRanges);
        if (!font) {
            logWarn("中文字体加载失败：%s，回退到默认字体", fontPath.c_str());
            io.Fonts->AddFontDefault();
        } else {
            io.Fonts->Build();
            logInfo("UI 字体已加载：%s", fontPath.c_str());
        }
    } else {
        io.Fonts->AddFontDefault();
    }

    if (!ImGui_ImplGlfw_InitForOpenGL(window, true)) {
        logError("ImGui GLFW 后端初始化失败");
        return false;
    }
    if (!ImGui_ImplOpenGL3_Init("#version 450")) {
        logError("ImGui OpenGL3 后端初始化失败");
        return false;
    }
    // V1.4.3：启动时就把字体图集烘焙并上传成纹理（含 CJK 字形），
    // 否则第一帧 ImGui 渲染时才上传，表现为开局面板/血条出现瞬间卡一下
    {
        ScopedStage stage("texture-upload");
        if (!ImGui_ImplOpenGL3_CreateFontsTexture()) {
            logWarn("ImGui 字体图集预上传失败，将在首帧重试");
        }
    }
    return true;
}

void Ui::shutdown() {
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
}

void Ui::beginFrame() {
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
}

void Ui::endFrame() {
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

bool Ui::wantsMouse() const { return ImGui::GetIO().WantCaptureMouse; }

void Ui::drawHud(Game& game, const GameParams& params, const UiContext& ctx, bool drawHudElements) {
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    const ImVec2 center(screen.x * 0.5f, screen.y * 0.5f);

    const PlayerState& player = game.player();
    const GameStats& stats = game.stats();

    // 对比场景：只显示一条操作提示，不叠加战斗 HUD，保证截图干净
    if (ctx.compareMode) {
        char buf[192];
        std::snprintf(buf, sizeof(buf), "对比场景 · %dm · %s · F2 切换渲染 · F3 换距离 · F5 截图 · Esc 退出",
                      ctx.compareDistance, params.toonShading ? "TOON" : "FLAT");
        dl->AddRectFilled(ImVec2(14.0f, 12.0f),
                          ImVec2(24.0f + ImGui::CalcTextSize(buf).x, 46.0f), IM_COL32(10, 12, 16, 200), 4.0f);
        textWithShadow(dl, ImVec2(24.0f, 20.0f), IM_COL32(225, 235, 245, 245), buf);
        return;
    }

    if (!drawHudElements) return;

    // —— 准星（按当前手动槽的武器改形状：榴弹大缺口、近战贴身、激光细长）——
    if (player.alive && !game.cardOpen()) {
        const WeaponDef wdef = game.activeWeaponDef();
        float gap = 7.0f;
        float len = 9.0f;
        float thick = 2.0f;
        if (wdef.kind == WeaponKind::Explosive) {
            gap = 13.0f;
            len = 12.0f;
            thick = 2.6f;
        } else if (wdef.kind == WeaponKind::Melee) {
            gap = 4.0f;
            len = 6.0f;
        } else if (wdef.kind == WeaponKind::Beam) {
            gap = 4.0f;
            len = 13.0f;
            thick = 1.6f;
        }
        const ImU32 crossColor = IM_COL32(235, 240, 245, 235);
        dl->AddLine(ImVec2(center.x, center.y - gap - len), ImVec2(center.x, center.y - gap), crossColor, thick);
        dl->AddLine(ImVec2(center.x, center.y + gap), ImVec2(center.x, center.y + gap + len), crossColor, thick);
        dl->AddLine(ImVec2(center.x - gap - len, center.y), ImVec2(center.x - gap, center.y), crossColor, thick);
        dl->AddLine(ImVec2(center.x + gap, center.y), ImVec2(center.x + gap + len, center.y), crossColor, thick);
        dl->AddRectFilled(ImVec2(center.x - 1.0f, center.y - 1.0f), ImVec2(center.x + 1.0f, center.y + 1.0f),
                          crossColor);
        if (wdef.kind == WeaponKind::Explosive) {
            dl->AddCircle(center, 30.0f, IM_COL32(235, 240, 245, 90), 32, 1.2f);
        }
    }

    // —— 命中反馈（同一帧内绘制，延迟 0 帧）——
    const float hitT = game.hitmarkerTime();
    if (hitT > 0.0f) {
        game.markHitmarkerDrawn(game.frameIndex());
        const float age = 1.0f - std::clamp(hitT / 0.16f, 0.0f, 1.0f);
        const float radius = 8.0f + 9.0f * age;
        const int alpha = static_cast<int>(235.0f * (1.0f - age * 0.55f));
        const ImU32 hitColor = game.hitmarkerKill() ? IM_COL32(255, 88, 72, alpha)
                                                    : IM_COL32(255, 255, 255, alpha);
        const float tick = 7.0f;
        const float d = radius * 0.7071f;
        dl->AddLine(ImVec2(center.x - d, center.y - d), ImVec2(center.x - d - tick, center.y - d - tick), hitColor, 2.4f);
        dl->AddLine(ImVec2(center.x + d, center.y - d), ImVec2(center.x + d + tick, center.y - d - tick), hitColor, 2.4f);
        dl->AddLine(ImVec2(center.x - d, center.y + d), ImVec2(center.x - d - tick, center.y + d + tick), hitColor, 2.4f);
        dl->AddLine(ImVec2(center.x + d, center.y + d), ImVec2(center.x + d + tick, center.y + d + tick), hitColor, 2.4f);
    }

    // —— 生命 / 护盾 ——
    {
        const ImVec2 pos(36.0f, screen.y - 74.0f);
        const ImVec2 barSize(300.0f, 20.0f);
        const float ratio = player.maxHp > 0.0f ? player.hp / player.maxHp : 0.0f;
        const ImU32 fill = ratio > 0.5f ? IM_COL32(84, 200, 120, 255)
                                        : (ratio > 0.25f ? IM_COL32(230, 190, 70, 255) : IM_COL32(220, 70, 60, 255));
        drawBar(dl, pos, barSize, ratio, fill, IM_COL32(20, 22, 26, 200), IM_COL32(120, 128, 140, 200));
        char buf[96];
        if (player.shield > 0.5f) {
            std::snprintf(buf, sizeof(buf), "生命 %d / %d    护盾 %d", static_cast<int>(std::ceil(player.hp)),
                          static_cast<int>(player.maxHp), static_cast<int>(std::ceil(player.shield)));
        } else {
            std::snprintf(buf, sizeof(buf), "生命 %d / %d", static_cast<int>(std::ceil(player.hp)),
                          static_cast<int>(player.maxHp));
        }
        textWithShadow(dl, ImVec2(pos.x, pos.y - 24.0f), IM_COL32(230, 235, 240, 240), buf);
        if (player.shield > 0.5f) {
            const float sr = std::clamp(player.shield / std::max(game.mods().shieldMax, 1.0f), 0.0f, 1.0f);
            drawBar(dl, ImVec2(pos.x, pos.y - 7.0f), ImVec2(barSize.x, 5.0f), sr, IM_COL32(120, 210, 245, 230),
                    IM_COL32(20, 22, 26, 180), IM_COL32(120, 128, 140, 160));
        }
    }

    // —— 等级 / 经验条 ——
    {
        const float barW = 460.0f;
        const ImVec2 pos(center.x - barW * 0.5f, 64.0f);
        const float ratio = game.xpNeed() > 0.0f ? game.xp() / game.xpNeed() : 0.0f;
        drawBar(dl, pos, ImVec2(barW, 10.0f), ratio, IM_COL32(120, 205, 245, 255),
                IM_COL32(20, 22, 26, 200), IM_COL32(120, 128, 140, 190));
        char buf[96];
        std::snprintf(buf, sizeof(buf), "LV %d", game.level());
        textWithShadow(dl, ImVec2(pos.x - 62.0f, pos.y - 5.0f), IM_COL32(150, 225, 250, 245), buf);
        std::snprintf(buf, sizeof(buf), "%.0f / %.0f", game.xp(), game.xpNeed());
        textWithShadow(dl, ImVec2(pos.x + barW + 12.0f, pos.y - 5.0f), IM_COL32(200, 215, 228, 220), buf);
        // 槽位解锁提示：下一条槽在 LV4/7/10/13
        std::snprintf(buf, sizeof(buf), "货币 %d", game.currency());
        textWithShadow(dl, ImVec2(pos.x + barW + 12.0f, pos.y + 14.0f), IM_COL32(255, 214, 120, 240), buf);
        std::snprintf(buf, sizeof(buf), "武器槽 %d / %d", game.weapons().equipped, kMaxSlots);
        textWithShadow(dl, ImVec2(pos.x + barW - ImGui::CalcTextSize(buf).x, pos.y - 24.0f),
                       IM_COL32(185, 198, 212, 215), buf);
    }

    // —— 节点 / 波次 / 剩余 ——
    {
        char buf[192];
        std::snprintf(buf, sizeof(buf), "节点 %d/%d · %s", game.roomIndex() + 1, game.roomTotal(),
                      game.roomName());
        textCentered(dl, ImVec2(center.x, 30.0f), IM_COL32(235, 240, 245, 245), buf);

        const int alive = game.enemiesAlive();
        const int total = std::max(game.enemiesTotal(), 1);
        if (game.roomIsBoss()) {
            std::snprintf(buf, sizeof(buf), "首领战 · 剩余 %d", alive);
        } else {
            const int spawned = std::max(0, total - game.spawnRemaining());
            const int killed = std::max(0, spawned - alive);
            std::snprintf(buf, sizeof(buf), "击杀 %d / %d · 同屏 %d/%d · 同时进攻 %d/%d · 待刷 %d", killed,
                          game.enemiesTotal(), alive, game.spawnCap(), game.attackersNow(), game.attackersCap(),
                          game.spawnRemaining());
        }
        textCentered(dl, ImVec2(center.x, 48.0f), IM_COL32(190, 205, 220, 220), buf);
    }

    // —— 当前手动槽：弹药 / 能量 / 冷却 ——
    {
        const WeaponDef def = game.activeWeaponDef();
        const WeaponSlot& slot = game.activeSlot();
        const ImVec2 pos(screen.x - 36.0f, screen.y - 74.0f);
        char state[96] = {0};
        float ratio = 0.0f;
        ImU32 fill = IM_COL32(120, 175, 235, 255);

        if (def.kind == WeaponKind::Melee) {
            const float interval = 1.0f / std::max(def.fireRate, 0.05f);
            const float cd = std::max(slot.fireTimer, 0.0f);
            ratio = 1.0f - std::min(cd / interval, 1.0f);
            fill = IM_COL32(235, 205, 120, 255);
            if (cd > 0.001f) {
                std::snprintf(state, sizeof(state), "挥砍冷却 %.1fs", cd);
            } else {
                std::snprintf(state, sizeof(state), "近战就绪 · 不耗弹药");
            }
        } else if (def.kind == WeaponKind::Beam) {
            const float maxEnergy = std::max(def.energyMax, 0.01f);
            ratio = slot.energy / maxEnergy;
            if (slot.overheated) {
                fill = IM_COL32(225, 90, 70, 255);
                std::snprintf(state, sizeof(state), "过热锁死 %.1fs", std::max(slot.overheatTimer, 0.0f));
            } else {
                fill = IM_COL32(90, 220, 245, 255);
                std::snprintf(state, sizeof(state), "能量 %d%%", static_cast<int>(std::ceil(ratio * 100.0f)));
            }
        } else if (slot.reloading) {
            ratio = 1.0f - slot.reloadTimer / std::max(def.reloadTime, 0.01f);
            fill = IM_COL32(230, 190, 70, 255);
            std::snprintf(state, sizeof(state), "换弹中 %.1fs", std::max(slot.reloadTimer, 0.0f));
        } else {
            const int mag = std::max(def.magSize, 1);
            ratio = static_cast<float>(slot.ammo) / static_cast<float>(mag);
            std::snprintf(state, sizeof(state), "弹药 %d / %d", slot.ammo, def.magSize);
        }

        char title[96];
        std::snprintf(title, sizeof(title), "%s T%d", def.name, std::clamp(slot.tier, 0, kMaxTier - 1) + 1);
        const ImVec2 nameSize = ImGui::CalcTextSize(title);
        textWithShadow(dl, ImVec2(pos.x - nameSize.x, pos.y - 50.0f), IM_COL32(190, 205, 220, 225), title);
        const ImVec2 sz = ImGui::CalcTextSize(state);
        textWithShadow(dl, ImVec2(pos.x - sz.x, pos.y - 26.0f), IM_COL32(235, 240, 245, 240), state);
        drawBar(dl, ImVec2(pos.x - 220.0f, pos.y), ImVec2(220.0f, 12.0f), ratio, fill,
                IM_COL32(20, 22, 26, 200), IM_COL32(120, 128, 140, 200));
    }

    // —— 6 个武器槽（3×2，1-6 / 滚轮切换；选中 = 手动，其余自动锁敌）——
    {
        const int cols = 3;
        const float chipW = 118.0f;
        const float chipH = 38.0f;
        const float gap = 8.0f;
        const float totalW = chipW * static_cast<float>(cols) + gap * static_cast<float>(cols - 1);
        const float x0 = center.x - totalW * 0.5f;
        const float y0 = screen.y - 154.0f;
        for (int i = 0; i < kMaxSlots; ++i) {
            const int row = i / cols;
            const int col = i % cols;
            const float x = x0 + static_cast<float>(col) * (chipW + gap);
            const float y = y0 + static_cast<float>(row) * (chipH + gap);
            mSlotRectA[i] = ImVec2(x, y);
            mSlotRectB[i] = ImVec2(x + chipW, y + chipH);
            mSlotRectValid[i] = true;
            const WeaponSlot& slot = game.weapons().slots[i];
            const bool active = (i == game.weapons().selected);
            const ImU32 bg = active ? IM_COL32(30, 48, 62, 232)
                                    : (slot.occupied() ? IM_COL32(14, 16, 20, 185) : IM_COL32(10, 11, 13, 130));
            dl->AddRectFilled(ImVec2(x, y), ImVec2(x + chipW, y + chipH), bg, 3.0f);
            if (active) {
                dl->AddRectFilled(ImVec2(x, y), ImVec2(x + chipW, y + 3.0f), IM_COL32(110, 205, 245, 245), 2.0f);
            }

            char label[64];
            char sub[64] = {0};
            if (!slot.occupied()) {
                std::snprintf(label, sizeof(label), "%d 空槽", i + 1);
                std::snprintf(sub, sizeof(sub), "商店/升级可填");
            } else {
                const WeaponDef wdef = weaponDef(static_cast<WeaponId>(slot.weaponId), params);
                std::snprintf(label, sizeof(label), "%d %s", i + 1, wdef.name);
                if (wdef.kind == WeaponKind::Melee) {
                    std::snprintf(sub, sizeof(sub), "T%d · 近战", slot.tier + 1);
                } else if (wdef.kind == WeaponKind::Beam) {
                    std::snprintf(sub, sizeof(sub), "T%d · 能量 %d%%", slot.tier + 1,
                                  static_cast<int>(std::ceil(slot.energy / std::max(wdef.energyMax, 1.0f) * 100.0f)));
                } else if (slot.reloading) {
                    std::snprintf(sub, sizeof(sub), "T%d · 换弹", slot.tier + 1);
                } else {
                    std::snprintf(sub, sizeof(sub), "T%d · %d/%d", slot.tier + 1, slot.ammo, wdef.magSize);
                }
            }
            // 满阶（T3）高亮金色（GDD v0.8 §1.3）
            const bool maxTier = slot.occupied() && slot.tier >= kMaxTier - 1;
            const ImU32 textColor = active ? IM_COL32(238, 246, 252, 255)
                                           : (slot.occupied() ? IM_COL32(160, 172, 186, 225)
                                                              : IM_COL32(108, 114, 124, 200));
            dl->AddText(ImVec2(x + 8.0f, y + 4.0f), maxTier ? IM_COL32(255, 214, 120, 250) : textColor, label);
            dl->AddText(ImVec2(x + 8.0f, y + 21.0f),
                        active ? IM_COL32(170, 220, 240, 230) : IM_COL32(120, 130, 142, 200), sub);
            // 空槽用虚线感的细边表示
            const ImU32 border = active ? IM_COL32(110, 205, 245, 240)
                                        : (slot.occupied() ? (maxTier ? IM_COL32(226, 186, 96, 220)
                                                                      : IM_COL32(80, 88, 100, 140))
                                                           : IM_COL32(96, 104, 118, 120));
            dl->AddRect(ImVec2(x, y), ImVec2(x + chipW, y + chipH), border, 3.0f, 0, active ? 2.0f : 1.0f);
        }
    }

    // —— 被动道具图标格（GDD v0.8 §4.4：6 列网格，右下角层数角标）——
    {
        const auto& items = passiveItems();
        const auto& stacks = game.itemStacks();
        const float cell = 30.0f;
        const float cgap = 4.0f;
        const int cols = 6;
        const float gridX = 36.0f;
        const float bottom = screen.y - 104.0f;
        int drawn = 0;
        for (size_t i = 0; i < items.size() && drawn < 24; ++i) {
            const int stack = i < stacks.size() ? stacks[i] : 0;
            if (stack <= 0) continue;
            const int col = drawn % cols;
            const int row = drawn / cols;
            const float x = gridX + static_cast<float>(col) * (cell + cgap);
            const float y = bottom - cell - static_cast<float>(row) * (cell + cgap);
            const glm::ivec3 c = itemCategoryColor(items[i].cat);
            const ImU32 fill = IM_COL32(c.x / 3, c.y / 3, c.z / 3, 220);
            const ImU32 edge = items[i].rarity >= 3 ? IM_COL32(196, 150, 246, 240)
                                                    : (items[i].rarity == 2 ? IM_COL32(110, 175, 235, 235)
                                                                            : IM_COL32(c.x, c.y, c.z, 200));
            dl->AddRectFilled(ImVec2(x, y), ImVec2(x + cell, y + cell), fill, 3.0f);
            dl->AddRect(ImVec2(x, y), ImVec2(x + cell, y + cell), edge, 3.0f, 0, 1.4f);
            const ImVec2 tsz = ImGui::CalcTextSize(items[i].abbr);
            dl->AddText(ImVec2(x + (cell - tsz.x) * 0.5f, y + (cell - tsz.y) * 0.5f),
                        IM_COL32(c.x, c.y, c.z, 245), items[i].abbr);
            if (stack > 1) {
                char badge[8];
                std::snprintf(badge, sizeof(badge), "%d", stack);
                const ImVec2 bsz = ImGui::CalcTextSize(badge);
                dl->AddRectFilled(ImVec2(x + cell - bsz.x - 5.0f, y + cell - bsz.y - 2.0f),
                                  ImVec2(x + cell - 1.0f, y + cell - 1.0f), IM_COL32(12, 14, 18, 230), 2.0f);
                dl->AddText(ImVec2(x + cell - bsz.x - 3.0f, y + cell - bsz.y - 2.0f),
                            IM_COL32(245, 248, 252, 245), badge);
            }
            ++drawn;
        }
        // 机制卡（唯一，紫色边）紧随其后
        const auto& mech = game.mechTaken();
        for (size_t i = 0; i < mech.size() && drawn < 24; ++i) {
            const int col = drawn % cols;
            const int row = drawn / cols;
            const float x = gridX + static_cast<float>(col) * (cell + cgap);
            const float y = bottom - cell - static_cast<float>(row) * (cell + cgap);
            dl->AddRectFilled(ImVec2(x, y), ImVec2(x + cell, y + cell), IM_COL32(40, 26, 58, 225), 3.0f);
            dl->AddRect(ImVec2(x, y), ImVec2(x + cell, y + cell), IM_COL32(186, 138, 240, 240), 3.0f, 0, 1.4f);
            dl->AddText(ImVec2(x + 6.0f, y + 7.0f), IM_COL32(206, 172, 246, 245), "机");
            ++drawn;
        }
    }

    // —— 闪避提示 ——
    {
        const bool ready = player.dashCooldown <= 0.0f;
        const bool invuln = player.invulnTimer > 0.0f;
        const char* label = invuln ? "无敌" : (ready ? "冲刺就绪" : "冲刺冷却");
        const ImU32 color = invuln ? IM_COL32(120, 235, 255, 255)
                                   : (ready ? IM_COL32(160, 235, 205, 255) : IM_COL32(200, 205, 215, 190));
        const ImVec2 barPos(center.x - 90.0f, screen.y - 48.0f);
        const float ratio = ready ? 1.0f : 1.0f - player.dashCooldown / std::max(params.dashCooldown, 0.01f);
        drawBar(dl, barPos, ImVec2(180.0f, 10.0f), ratio,
                invuln ? IM_COL32(120, 235, 255, 255) : IM_COL32(120, 200, 235, 255),
                IM_COL32(20, 22, 26, 200), IM_COL32(120, 128, 140, 200));
        const ImVec2 sz = ImGui::CalcTextSize(label);
        textWithShadow(dl, ImVec2(center.x - sz.x * 0.5f, barPos.y - 24.0f), color, label);
    }

    // —— 未锁定鼠标提示 ——（覆盖层打开时不画，避免压住商店按钮）
    if (player.alive && !game.runOver() && !game.cardOpen() && !game.shopOpen() && !game.replaceOpen()) {
        if (ctx.vncMouseMode) {
            textCentered(dl, ImVec2(center.x, center.y + 90.0f), IM_COL32(235, 240, 245, 230),
                         "VNC 鼠标模式 · 方向键 / IJKL 转视角 · F1 关闭（恢复指针锁定）");
        } else if (!ctx.mouseCaptured) {
            textCentered(dl, ImVec2(center.x, center.y + 90.0f), IM_COL32(235, 240, 245, 230),
                         "点击画面锁定鼠标 · 移动鼠标直接转视角 · Esc 释放");
        }
    }

    // —— 操作提示 / 增援警报 ——
    {
        char hint[192];
        std::snprintf(hint, sizeof(hint),
                      "WASD 移动 · 左键（手动槽）射击 · 1-6/滚轮 切槽 · Shift 冲刺 · R 换弹 · 拖拽暂存区装备/升阶 · Esc 释放鼠标 · F1 参数");
        textCentered(dl, ImVec2(center.x, screen.y - 22.0f), IM_COL32(170, 180, 190, 190), hint);

        if (game.bannerTimer() > 0.0f) {
            const int alpha = static_cast<int>(245.0f * std::min(1.0f, game.bannerTimer() * 2.0f));
            const ImVec2 bsz = ImGui::CalcTextSize(game.bannerText());
            dl->AddRectFilled(ImVec2(center.x - bsz.x * 0.5f - 16.0f, screen.y * 0.30f - 10.0f),
                              ImVec2(center.x + bsz.x * 0.5f + 16.0f, screen.y * 0.30f + bsz.y + 10.0f),
                              IM_COL32(18, 12, 12, static_cast<int>(alpha * 0.55f)), 4.0f);
            textCentered(dl, ImVec2(center.x, screen.y * 0.30f + bsz.y * 0.5f),
                         IM_COL32(255, 205, 120, alpha), game.bannerText());
        }
        // 注意：操作提示（暂存区已满 / 货币不足 / 只读）必须画在覆盖层之后，
        // 否则会被商店/三选一的全屏遮罩盖住（V1.4.5 NEW-1），见下方 drawStashBar 之后。
    }

    // —— 渲染模式 ——
    {
        char buf[96];
        std::snprintf(buf, sizeof(buf), "%s  |  %dx%d  |  %.0f FPS", params.toonShading ? "TOON" : "FLAT",
                      ctx.width, ctx.height, ctx.fps);
        const ImVec2 sz = ImGui::CalcTextSize(buf);
        textWithShadow(dl, ImVec2(screen.x - sz.x - 36.0f, 34.0f), IM_COL32(200, 210, 220, 220), buf);
        if (ctx.safeRender) {
            const char* safe = "兼容渲染（F9 关闭）";
            const ImVec2 ssz = ImGui::CalcTextSize(safe);
            textWithShadow(dl, ImVec2(screen.x - ssz.x - 36.0f, 58.0f), IM_COL32(240, 210, 120, 235), safe);
        }
    }

    // —— 闪避成功提示 ——
    if (player.dodgeFlash > 0.0f) {
        const int alpha = static_cast<int>(255.0f * std::clamp(player.dodgeFlash / 0.65f, 0.0f, 1.0f));
        textCentered(dl, ImVec2(center.x, center.y - 96.0f), IM_COL32(120, 235, 255, alpha), "闪避成功");
    }

    // —— 受击红色边缘（四边渐变，避免整屏红框）——
    if (player.hurtFlash > 0.0f) {
        const float a = std::clamp(player.hurtFlash / 0.45f, 0.0f, 1.0f);
        const int alpha = static_cast<int>(120.0f * a);
        const ImU32 edge = IM_COL32(190, 38, 32, alpha);
        const ImU32 clear = IM_COL32(190, 38, 32, 0);
        const float t = 70.0f;
        dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(screen.x, t), edge, edge, clear, clear);
        dl->AddRectFilledMultiColor(ImVec2(0, screen.y - t), ImVec2(screen.x, screen.y), clear, clear, edge, edge);
        dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(t, screen.y), edge, clear, clear, edge);
        dl->AddRectFilledMultiColor(ImVec2(screen.x - t, 0), ImVec2(screen.x, screen.y), clear, edge, edge, clear);
    }

    // —— 对比场景提示 ——
    if (ctx.compareMode) {
        char buf[160];
        std::snprintf(buf, sizeof(buf), "对比场景 · %dm · %s · F2 切换渲染 · F3 换距离 · F5 截图 · Esc 退出",
                      ctx.compareDistance, params.toonShading ? "TOON" : "FLAT");
        const ImVec2 barPos(24.0f, 21.0f);
        dl->AddRectFilled(ImVec2(barPos.x - 10.0f, barPos.y - 6.0f),
                          ImVec2(barPos.x + ImGui::CalcTextSize(buf).x + 10.0f, barPos.y + 26.0f),
                          IM_COL32(12, 14, 18, 190), 4.0f);
        textWithShadow(dl, barPos, IM_COL32(225, 235, 245, 245), buf);
    }

    // —— 敌人血条 / 伤害数字 / 首领大血条（GDD v0.9 §4，层级 1-2）——
    drawEnemyBars(game, params, ctx, screen);
    drawDamageNumbers(game, screen);
    drawBossBar(game, screen);

    // —— 覆盖层：商店 / 异名替换确认 / 三选一（都暂停战斗）——
    drawShopPanel(game, params, ctx);
    drawReplacePanel(game, ctx);
    drawCardPanel(game, ctx);
    // 暂存区画在最上层：商店 / 三选一里也能拖拽升阶
    drawStashBar(game, params, ctx);

    // —— 操作提示（最后画：必须在商店/三选一/替换的全屏遮罩之上，V1.4.5 NEW-1）——
    if (game.noticeTimer() > 0.0f && game.noticeText()[0] != '\0') {
        const int alpha = static_cast<int>(240.0f * std::min(1.0f, game.noticeTimer() * 2.0f));
        const ImVec2 nsz = ImGui::CalcTextSize(game.noticeText());
        const float ny = screen.y * 0.14f;
        dl->AddRectFilled(ImVec2(center.x - nsz.x * 0.5f - 16.0f, ny - 9.0f),
                          ImVec2(center.x + nsz.x * 0.5f + 16.0f, ny + nsz.y + 9.0f),
                          IM_COL32(26, 16, 10, static_cast<int>(alpha * 0.78f)), 4.0f);
        dl->AddRect(ImVec2(center.x - nsz.x * 0.5f - 16.0f, ny - 9.0f),
                    ImVec2(center.x + nsz.x * 0.5f + 16.0f, ny + nsz.y + 9.0f),
                    IM_COL32(255, 176, 120, static_cast<int>(alpha * 0.55f)), 4.0f);
        textCentered(dl, ImVec2(center.x, ny + nsz.y * 0.5f), IM_COL32(255, 186, 130, alpha),
                     game.noticeText());
    }

    // —— 阵亡 / 通关 ——
    if (!player.alive || game.victory()) {
        dl->AddRectFilled(ImVec2(0, 0), screen, IM_COL32(6, 8, 12, 175));
        if (!player.alive) {
            textCentered(dl, ImVec2(center.x, center.y - 90.0f), IM_COL32(235, 90, 80, 255), "你已阵亡");
        } else {
            textCentered(dl, ImVec2(center.x, center.y - 90.0f), IM_COL32(140, 240, 190, 255), "通关：熔炉之核已被摧毁");
        }

        char line[192];
        std::snprintf(line, sizeof(line), "到达节点 %d/%d · LV %d · 击杀 %d", game.roomIndex() + 1, game.roomTotal(),
                      game.level(), stats.kills);
        textCentered(dl, ImVec2(center.x, center.y - 50.0f), IM_COL32(225, 232, 240, 245), line);
        std::snprintf(line, sizeof(line), "用时 %d 分 %d 秒 · 强化 %d 次", static_cast<int>(game.runTime()) / 60,
                      static_cast<int>(game.runTime()) % 60, game.cardsTaken());
        textCentered(dl, ImVec2(center.x, center.y - 20.0f), IM_COL32(205, 215, 228, 240), line);
        std::snprintf(line, sizeof(line), "命中率 %.0f%%（%d/%d）· 闪避 %d · 承受伤害 %.0f", stats.accuracy() * 100.0f,
                      stats.hits, stats.shots, stats.dodges, stats.damageTaken);
        textCentered(dl, ImVec2(center.x, center.y + 10.0f), IM_COL32(195, 205, 218, 235), line);
        textCentered(dl, ImVec2(center.x, center.y + 62.0f), IM_COL32(180, 195, 210, 230), "按 Enter 重新开始");
    }
}

void Ui::clearOverlayRequests() {
    mCardChoice = -1;
    mCardReroll = false;
    mShopBuy = -1;
    mShopReroll = false;
    mShopContinue = false;
    mReplaceSlot = -1;
    mReplaceCancel = false;
}

// 商店：左侧 4 件商品 + 刷新 / 继续；右侧本局属性面板（主要 / 次要）
void Ui::drawShopPanel(Game& game, const GameParams& params, const UiContext& ctx) {
    (void)ctx;
    if (!game.shopOpen() || game.replaceOpen()) return;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    dl->AddRectFilled(ImVec2(0, 0), screen, IM_COL32(6, 8, 12, 215));

    // 右侧属性面板先定位，剩余宽度给商品卡；1280×720 下卡片约 214 宽，仍能放下 4 张
    const float panelW = std::clamp(screen.x * 0.235f, 252.0f, 320.0f);
    const float panelMargin = 24.0f;
    const ImVec2 panelA(screen.x - panelW - panelMargin, 64.0f);
    const ImVec2 panelB(screen.x - panelMargin, screen.y - 36.0f);

    const float gap = 16.0f;
    const int n = 4;
    const float left = 28.0f;
    const float usableW = panelA.x - 24.0f - left;
    const float cardW = std::clamp((usableW - gap * static_cast<float>(n - 1)) / static_cast<float>(n), 164.0f, 262.0f);
    const float cardH = 196.0f;
    const float totalW = cardW * static_cast<float>(n) + gap * static_cast<float>(n - 1);
    const float x0 = left + std::max(0.0f, (usableW - totalW) * 0.5f);
    const float y0 = screen.y * 0.5f - cardH * 0.5f - 20.0f;

    char title[160];
    std::snprintf(title, sizeof(title),
                  "补给站 · 货币 %d · 暂存区 %d/%d    1-4 购买 · R 刷新（%d）· 空格 继续", game.currency(),
                  game.stashCount(), kStashSlots, game.shopRerollPrice());
    textCentered(dl, ImVec2(x0 + totalW * 0.5f, y0 - 40.0f), IM_COL32(240, 246, 252, 250), title);

    const ShopItem* items = game.shopItems();
    for (int i = 0; i < n; ++i) {
        const ShopItem& it = items[i];
        const ImVec2 a(x0 + static_cast<float>(i) * (cardW + gap), y0);
        const ImVec2 b(a.x + cardW, a.y + cardH);

        ImU32 accent = IM_COL32(110, 175, 235, 255);
        const char* kindName = "道具";
        if (it.kind == ShopItemKind::Weapon) {
            accent = IM_COL32(240, 168, 82, 255);
            kindName = "武器";
        } else if (it.kind == ShopItemKind::Mech) {
            accent = IM_COL32(186, 138, 240, 255);
            kindName = "机制";
        } else if (it.kind == ShopItemKind::Supply) {
            accent = IM_COL32(120, 220, 160, 255);
            kindName = "消耗";
        } else if (it.kind == ShopItemKind::Item) {
            const glm::ivec3 c = itemCategoryColor(it.def ? it.def->cat : ItemCategory::Attack);
            accent = IM_COL32(c.x, c.y, c.z, 255);
        }

        const bool affordable = game.currency() >= it.price;
        const bool blocked = (it.kind == ShopItemKind::Weapon) && game.stashFull();
        const bool canBuy = affordable && !blocked;
        const bool overCard = !it.sold && ImGui::IsMouseHoveringRect(a, b, false);
        const bool hovered = overCard && canBuy;
        // V1.4.5 NEW-2：点置灰卡也要给提示（键盘 1-4 已有提示，鼠标原来静默无反应）
        if (overCard && ImGui::IsMouseClicked(0)) {
            if (blocked) game.setNotice("暂存区已满：先拖到武器槽或双击整理，再购买");
            else if (!affordable) game.setNotice("货币不足：先清理场上的核心再买");
            else mShopBuy = i;
        }

        dl->AddRectFilled(a, b, it.sold ? IM_COL32(16, 18, 20, 220)
                                        : (hovered ? IM_COL32(32, 38, 48, 248) : IM_COL32(20, 23, 28, 240)),
                          6.0f);
        dl->AddRect(a, b, it.sold ? IM_COL32(70, 74, 80, 180) : (blocked ? IM_COL32(96, 88, 64, 200) : accent),
                    6.0f, 0, hovered ? 3.0f : 2.0f);
        if (!it.sold) dl->AddRectFilled(ImVec2(a.x, a.y), ImVec2(b.x, a.y + 5.0f), accent, 4.0f);

        char head[80];
        std::snprintf(head, sizeof(head), "%s · %s", kindName,
                      it.rarity >= 3 ? "史诗" : (it.rarity == 2 ? "稀有" : "普通"));
        dl->AddText(ImVec2(a.x + 14.0f, a.y + 16.0f), it.sold ? IM_COL32(110, 114, 120, 220) : accent, head);
        dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 1.04f, ImVec2(a.x + 14.0f, a.y + 44.0f),
                    it.sold ? IM_COL32(120, 124, 130, 220) : IM_COL32(240, 246, 252, 250), it.name.c_str(),
                    nullptr, cardW - 28.0f);
        dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 0.88f, ImVec2(a.x + 14.0f, a.y + 84.0f),
                    IM_COL32(196, 208, 222, 235), it.desc.c_str(), nullptr, cardW - 28.0f);

        char price[64];
        if (it.sold) {
            std::snprintf(price, sizeof(price), "已售罄");
        } else if (blocked) {
            std::snprintf(price, sizeof(price), "暂存区已满");
        } else {
            std::snprintf(price, sizeof(price), "%d 货币", it.price);
        }
        const ImU32 priceColor = it.sold ? IM_COL32(120, 124, 130, 220)
                                         : (blocked ? IM_COL32(235, 170, 90, 240)
                                                    : (affordable ? IM_COL32(255, 214, 120, 245)
                                                                  : IM_COL32(230, 110, 100, 235)));
        dl->AddText(ImVec2(a.x + 14.0f, b.y - 34.0f), priceColor, price);

        char key[16];
        std::snprintf(key, sizeof(key), "[%d]", i + 1);
        dl->AddText(ImVec2(b.x - 40.0f, b.y - 34.0f), IM_COL32(160, 172, 186, 220), key);
    }

    // 底部按钮：刷新 / 继续（居中在商品卡区域内）
    const float btnW = std::clamp(cardW * 0.78f, 150.0f, 190.0f);
    const float btnH = 40.0f;
    const float btnCx = x0 + totalW * 0.5f;
    const ImVec2 rerollA(btnCx - btnW - 12.0f, y0 + cardH + 26.0f);
    const ImVec2 rerollB(rerollA.x + btnW, rerollA.y + btnH);
    const bool canReroll = game.currency() >= game.shopRerollPrice();
    const bool rerollHover = canReroll && ImGui::IsMouseHoveringRect(rerollA, rerollB, false);
    if (rerollHover && ImGui::IsMouseClicked(0)) mShopReroll = true;
    dl->AddRectFilled(rerollA, rerollB,
                      canReroll ? (rerollHover ? IM_COL32(40, 48, 60, 245) : IM_COL32(24, 28, 34, 230))
                                : IM_COL32(18, 20, 24, 200),
                      4.0f);
    dl->AddRect(rerollA, rerollB, canReroll ? IM_COL32(120, 200, 245, 220) : IM_COL32(70, 74, 80, 160), 4.0f);
    char rlabel[64];
    std::snprintf(rlabel, sizeof(rlabel), "刷新商品  R（%d）", game.shopRerollPrice());
    const ImVec2 rsz = ImGui::CalcTextSize(rlabel);
    dl->AddText(ImVec2(rerollA.x + (btnW - rsz.x) * 0.5f, rerollA.y + 11.0f),
                canReroll ? IM_COL32(232, 242, 250, 245) : IM_COL32(120, 124, 130, 220), rlabel);

    const ImVec2 contA(btnCx + 12.0f, rerollA.y);
    const ImVec2 contB(contA.x + btnW, contA.y + btnH);
    const bool contHover = ImGui::IsMouseHoveringRect(contA, contB, false);
    if (contHover && ImGui::IsMouseClicked(0)) mShopContinue = true;
    dl->AddRectFilled(contA, contB, contHover ? IM_COL32(30, 60, 46, 245) : IM_COL32(22, 40, 32, 230), 4.0f);
    dl->AddRect(contA, contB, IM_COL32(120, 220, 160, 220), 4.0f);
    const char* clabel = "继续（空格）";
    const ImVec2 csz = ImGui::CalcTextSize(clabel);
    dl->AddText(ImVec2(contA.x + (btnW - csz.x) * 0.5f, contA.y + 11.0f), IM_COL32(222, 244, 232, 245), clabel);

    textCentered(dl, ImVec2(btnCx, contB.y + 26.0f), IM_COL32(170, 180, 192, 210),
                 "购买的强化立即生效；清房后的补给站每房只开一次");

    // 右侧：本局属性面板（只列本作真实存在的属性）
    drawAttrPanel(game, params, panelA, panelB);
}

// 右侧属性面板：主要 / 次要分组，数值右对齐，绿色 = 增益、红色 = 减益；超出高度可滚轮滚动
void Ui::drawAttrPanel(Game& game, const GameParams& params, const ImVec2& a, const ImVec2& b) {
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const RunMods& m = game.mods();
    const RunMods base;   // 未强化时的基准值
    const float magnetBase = economyTuning().magnetRadius;

    struct Row {
        const char* name = "";
        char value[48] = {0};
        char delta[32] = {0};
        int tone = 0;   // 1 增益 / -1 减益 / 0 中性
    };
    std::vector<Row> primary;
    std::vector<Row> secondary;

    auto toneOf = [](float v, float baseV) {
        if (v > baseV + 1.0e-4f) return 1;
        if (v < baseV - 1.0e-4f) return -1;
        return 0;
    };
    auto add = [](std::vector<Row>& out, const char* name, const char* value, const char* delta, int tone) {
        Row r;
        r.name = name;
        std::snprintf(r.value, sizeof(r.value), "%s", value);
        std::snprintf(r.delta, sizeof(r.delta), "%s", delta);
        r.tone = tone;
        out.push_back(r);
    };
    auto deltaText = [](char* buf, size_t n, float diff, const char* unit) {
        if (std::abs(diff) < 1.0e-4f) std::snprintf(buf, n, "");
        else std::snprintf(buf, n, "%+.0f%s", static_cast<double>(diff), unit);
    };
    auto deltaPct = [](char* buf, size_t n, float diff) {
        if (std::abs(diff) < 0.0005f) std::snprintf(buf, n, "");
        else std::snprintf(buf, n, "%+.0f%%", static_cast<double>(diff * 100.0f));
    };

    char v[48];
    char d[32];

    // —— 主要 ——
    std::snprintf(v, sizeof(v), "LV %d", game.level());
    add(primary, "等级", v, "", 0);
    std::snprintf(v, sizeof(v), "%.0f / %.0f", game.xp(), game.xpNeed());
    add(primary, "经验", v, "", 0);
    std::snprintf(v, sizeof(v), "%.0f", game.player().maxHp);
    deltaText(d, sizeof(d), game.player().maxHp - params.playerMaxHp, "");
    add(primary, "最大生命", v, d, toneOf(game.player().maxHp, params.playerMaxHp));
    std::snprintf(v, sizeof(v), "%+.0f%%", static_cast<double>(m.dmgAdd * 100.0f));
    add(primary, "伤害加成", v, "", toneOf(m.dmgAdd, 0.0f));
    std::snprintf(v, sizeof(v), "%+.0f%%", static_cast<double>(m.rateAdd * 100.0f));
    add(primary, "攻速加成", v, "", toneOf(m.rateAdd, 0.0f));
    std::snprintf(v, sizeof(v), "%.0f%%", static_cast<double>(m.critAdd * 100.0f));
    deltaPct(d, sizeof(d), m.critAdd - base.critAdd);
    add(primary, "暴击率", v, d, toneOf(m.critAdd, base.critAdd));
    std::snprintf(v, sizeof(v), "%.0f%%", static_cast<double>(m.critMul * 100.0f));
    add(primary, "暴击伤害", v, "", toneOf(m.critMul, base.critMul));
    std::snprintf(v, sizeof(v), "%.0f%%", static_cast<double>(m.dmgReduce * 100.0f));
    add(primary, "护甲（减伤）", v, "", toneOf(m.dmgReduce, 0.0f));

    // —— 次要 ——
    std::snprintf(v, sizeof(v), "+%.2fs", static_cast<double>(m.windowAdd));
    add(secondary, "闪避窗口", v, "", toneOf(m.windowAdd, 0.0f));
    std::snprintf(v, sizeof(v), "%.1f m", static_cast<double>(game.pickupMagnetRadius()));
    deltaText(d, sizeof(d), m.pickupRangeAdd, "m");
    add(secondary, "拾取范围", v, d, toneOf(game.pickupMagnetRadius(), magnetBase));
    std::snprintf(v, sizeof(v), "%.0f%%", static_cast<double>(m.xpMul() * 100.0f));
    deltaPct(d, sizeof(d), m.xpAdd);
    add(secondary, "经验获取", v, d, toneOf(m.xpAdd, 0.0f));
    std::snprintf(v, sizeof(v), "%.0f%%", static_cast<double>(m.currencyMul() * 100.0f));
    deltaPct(d, sizeof(d), m.currencyAdd);
    add(secondary, "货币获取", v, d, toneOf(m.currencyAdd, 0.0f));
    std::snprintf(v, sizeof(v), "%+.0f%%", static_cast<double>(m.areaAdd * 100.0f));
    add(secondary, "群战伤害", v, "", toneOf(m.areaAdd, 0.0f));
    std::snprintf(v, sizeof(v), "%+.0f%%", static_cast<double>(m.eliteAdd * 100.0f));
    add(secondary, "精英/首领伤害", v, "", toneOf(m.eliteAdd, 0.0f));
    std::snprintf(v, sizeof(v), "%+.0f%%", static_cast<double>(m.accuracyAdd * 100.0f));
    add(secondary, "命中精度", v, "", toneOf(m.accuracyAdd, 0.0f));
    std::snprintf(v, sizeof(v), "%.0f", m.shieldMax);
    add(secondary, "每房护盾", v, "", toneOf(m.shieldMax, 0.0f));
    std::snprintf(v, sizeof(v), "%.0f%%", static_cast<double>(m.shopDiscount * 100.0f));
    add(secondary, "商品折扣", v, "", toneOf(m.shopDiscount, 0.0f));
    std::snprintf(v, sizeof(v), "%.0f%%", static_cast<double>(m.rerollDiscount * 100.0f));
    add(secondary, "刷新折扣", v, "", toneOf(m.rerollDiscount, 0.0f));
    std::snprintf(v, sizeof(v), "%.1f m/s", static_cast<double>(params.moveSpeed));
    add(secondary, "移动速度", v, "", 0);
    std::snprintf(v, sizeof(v), "%d", game.currency());
    add(secondary, "当前货币", v, "", 0);
    std::snprintf(v, sizeof(v), "%d / %d", game.weapons().equipped, game.unlockedSlots());
    add(secondary, "已装备槽", v, "", 0);

    // —— 画框 ——
    dl->AddRectFilled(a, b, IM_COL32(16, 19, 24, 238), 6.0f);
    dl->AddRect(a, b, IM_COL32(96, 132, 168, 200), 6.0f);
    dl->AddRectFilled(ImVec2(a.x, a.y), ImVec2(b.x, a.y + 4.0f), IM_COL32(110, 175, 235, 255), 4.0f);

    const float pad = 12.0f;
    const float headerH = 56.0f;
    dl->AddText(ImVec2(a.x + pad, a.y + 14.0f), IM_COL32(240, 246, 252, 250), "属性");
    dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 0.80f, ImVec2(a.x + pad + 46.0f, a.y + 19.0f),
                IM_COL32(150, 164, 180, 220), "本局成长 · 绿增 / 红减");

    const float rowH = 24.0f;
    const float groupH = 28.0f;
    const float viewTop = a.y + headerH;
    const float viewBottom = b.y - 10.0f;
    const float viewH = std::max(0.0f, viewBottom - viewTop);
    const float contentH =
        groupH + rowH * static_cast<float>(primary.size()) + 6.0f + groupH + rowH * static_cast<float>(secondary.size());

    if (ImGui::IsMouseHoveringRect(a, b, false)) {
        const float wheel = ImGui::GetIO().MouseWheel;
        if (wheel != 0.0f) mAttrScroll -= wheel * 40.0f;
    }
    mAttrScroll = std::clamp(mAttrScroll, 0.0f, std::max(0.0f, contentH - viewH));

    dl->PushClipRect(ImVec2(a.x + 4.0f, viewTop), ImVec2(b.x - 4.0f, viewBottom), true);
    float y = viewTop - mAttrScroll;

    auto group = [&](const char* label) {
        dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 0.86f, ImVec2(a.x + pad, y + 6.0f),
                    IM_COL32(255, 214, 120, 235), label);
        dl->AddLine(ImVec2(a.x + pad, y + 24.0f), ImVec2(b.x - pad, y + 24.0f), IM_COL32(70, 84, 100, 170), 1.0f);
        y += groupH;
    };
    auto row = [&](const Row& r) {
        dl->AddText(ImVec2(a.x + pad, y + 3.0f), IM_COL32(196, 208, 222, 235), r.name);
        const ImU32 col = r.tone > 0 ? IM_COL32(140, 235, 175, 250)
                                     : (r.tone < 0 ? IM_COL32(240, 120, 110, 250) : IM_COL32(238, 244, 250, 245));
        const ImVec2 vsz = ImGui::CalcTextSize(r.value);
        dl->AddText(ImVec2(b.x - pad - vsz.x, y + 3.0f), col, r.value);
        if (r.delta[0]) {
            const ImVec2 dsz = ImGui::CalcTextSize(r.delta);
            dl->AddText(ImVec2(b.x - pad - vsz.x - dsz.x - 8.0f, y + 3.0f), col, r.delta);
        }
        y += rowH;
    };

    group("主要");
    for (const Row& r : primary) row(r);
    y += 6.0f;
    group("次要");
    for (const Row& r : secondary) row(r);
    dl->PopClipRect();

    // 内容超出可视高度时画一条滚动提示条
    if (contentH > viewH + 0.5f) {
        const float trackTop = viewTop + 4.0f;
        const float trackH = viewH - 8.0f;
        const float thumbH = std::max(24.0f, trackH * (viewH / contentH));
        const float thumbY = trackTop + (trackH - thumbH) * (mAttrScroll / (contentH - viewH));
        dl->AddRectFilled(ImVec2(b.x - 7.0f, trackTop), ImVec2(b.x - 4.0f, trackTop + trackH),
                          IM_COL32(60, 70, 84, 150), 2.0f);
        dl->AddRectFilled(ImVec2(b.x - 7.0f, thumbY), ImVec2(b.x - 4.0f, thumbY + thumbH),
                          IM_COL32(140, 190, 235, 220), 2.0f);
    }
}

// 世界坐标 → 屏幕像素（层级：敌人血条 / 伤害数字都走这里）
bool projectWorld(const Camera& cam, const glm::vec3& point, float screenW, float screenH, ImVec2& out) {
    const glm::mat4 vp = cam.viewProj();
    const glm::vec4 clip = vp * glm::vec4(point, 1.0f);
    if (clip.w <= 0.001f) return false;
    const glm::vec3 ndc = glm::vec3(clip) / clip.w;
    if (ndc.z < -1.0f || ndc.z > 1.0f) return false;
    out = ImVec2((ndc.x * 0.5f + 0.5f) * screenW, (1.0f - (ndc.y * 0.5f + 0.5f)) * screenH);
    return true;
}

// 敌人血条（GDD v0.9 §4.2）：普通受击 3s、盾卫分段常显、精英金边常显、>25m 隐藏
void Ui::drawEnemyBars(Game& game, const GameParams& params, const UiContext& ctx, const ImVec2& screen) {
    (void)params;
    (void)ctx;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    Camera cam = game.camera();
    cam.aspect = screen.x / std::max(screen.y, 1.0f);
    const bool soft = game.performanceSoft();
    // V1.4.3：血条按帧预算上限（软渲更低），避免同屏几十条时 ImGui 顶点数暴涨拖慢一帧
    const int barBudget = soft ? 12 : 32;
    int barsDrawn = 0;

    for (const Enemy& e : game.enemies()) {
        if (!e.alive) continue;
        if (e.type == EnemyType::Boss) continue;   // 首领走顶部大血条
        if (barsDrawn >= barBudget) break;
        const float dist = glm::length(e.pos - cam.position);
        if (dist > 25.0f) continue;

        bool show = (e.type == EnemyType::Elite) || (e.type == EnemyType::Shield) || e.hpBarTimer > 0.0f;
        if (soft) show = (e.type == EnemyType::Elite) || e.hpBarTimer > 0.0f;   // 软渲：只给受击者/精英
        if (!show) continue;
        ++barsDrawn;

        ImVec2 head;
        if (!projectWorld(cam, e.pos + glm::vec3(0.0f, 2.02f * e.scale, 0.0f), screen.x, screen.y, head)) continue;

        const float w = std::clamp(1200.0f / std::max(dist, 1.0f), 22.0f, 140.0f) * e.scale;
        const float h = (e.type == EnemyType::Elite) ? 5.0f : (e.type == EnemyType::Shield ? 3.0f : 2.0f);
        float alpha = 1.0f;
        if (e.type != EnemyType::Elite && e.type != EnemyType::Shield && e.hpBarTimer < 0.4f) {
            alpha = std::clamp(e.hpBarTimer / 0.4f, 0.0f, 1.0f);
        }
        const float ratio = std::clamp(e.maxHp > 0.0f ? e.hp / e.maxHp : 0.0f, 0.0f, 1.0f);
        const int a = static_cast<int>(235.0f * alpha);
        const ImVec2 a0(head.x - w * 0.5f, head.y);
        const ImVec2 a1(head.x + w * 0.5f, head.y + h);

        const bool low = ratio < 0.25f;
        const float pulse = 0.75f + 0.25f * std::sin(game.elapsed() * 12.0f);
        const int cr = static_cast<int>(e.color.r * 255.0f);
        const int cg = static_cast<int>(e.color.g * 255.0f);
        const int cb = static_cast<int>(e.color.b * 255.0f);
        const ImU32 fill = low ? IM_COL32(240, static_cast<int>(110 * pulse), 70, a)
                               : IM_COL32(cr, cg, cb, a);
        dl->AddRectFilled(ImVec2(a0.x - 1.0f, a0.y - 1.0f), ImVec2(a1.x + 1.0f, a1.y + 1.0f),
                          IM_COL32(8, 10, 14, static_cast<int>(190 * alpha)), 1.0f);
        if (ratio > 0.0f) {
            dl->AddRectFilled(a0, ImVec2(a0.x + w * ratio, a1.y), fill, 1.0f);
        }
        // 盾卫：每 25% 分段
        if (e.type == EnemyType::Shield) {
            for (int s = 1; s < 4; ++s) {
                const float x = a0.x + w * (0.25f * static_cast<float>(s));
                dl->AddLine(ImVec2(x, a0.y), ImVec2(x, a1.y), IM_COL32(10, 14, 20, static_cast<int>(220 * alpha)),
                            1.0f);
            }
        }
        // 精英：金色描边 + 名字
        if (e.type == EnemyType::Elite) {
            dl->AddRect(ImVec2(a0.x - 2.0f, a0.y - 2.0f), ImVec2(a1.x + 2.0f, a1.y + 2.0f),
                        IM_COL32(240, 200, 110, static_cast<int>(235 * alpha)), 2.0f, 0, 1.4f);
            const char* name = "守卫者";
            const ImVec2 nsz = ImGui::CalcTextSize(name);
            textWithShadow(dl, ImVec2(head.x - nsz.x * 0.5f, a0.y - 22.0f),
                           IM_COL32(250, 224, 150, static_cast<int>(240 * alpha)), name);
        }
        if (e.markTimer > 0.0f) {
            dl->AddText(ImVec2(a1.x + 4.0f, a0.y - 6.0f), IM_COL32(140, 255, 190, 240), "标");
        }
    }
}

// 伤害数字（GDD v0.9 §4.3）：普通白 / 暴击金、上浮、0.62s 淡出
void Ui::drawDamageNumbers(Game& game, const ImVec2& screen) {
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    Camera cam = game.camera();
    cam.aspect = screen.x / std::max(screen.y, 1.0f);
    const float baseFont = ImGui::GetFontSize();

    for (const DamageNumber& d : game.damageNumbers()) {
        if (!d.alive) continue;
        ImVec2 p;
        if (!projectWorld(cam, d.pos, screen.x, screen.y, p)) continue;
        const float t = std::clamp(d.age / std::max(d.life, 0.01f), 0.0f, 1.0f);
        const float rise = (d.crit ? 32.0f : 26.0f) * t;
        const int alpha = static_cast<int>(255.0f * (1.0f - t * t));
        char text[32];
        if (d.crit) {
            std::snprintf(text, sizeof(text), "! %.0f", static_cast<double>(d.value));
        } else {
            std::snprintf(text, sizeof(text), "%.0f", static_cast<double>(d.value));
        }
        const float size = baseFont * (d.crit ? 0.95f : 0.78f);
        const ImVec2 sz = ImGui::CalcTextSize(text);
        const ImVec2 at(p.x - sz.x * 0.5f * (size / baseFont), p.y - rise);
        const ImU32 col = d.crit ? IM_COL32(255, 207, 90, alpha) : IM_COL32(255, 255, 255, alpha);
        dl->AddText(ImGui::GetFont(), size, ImVec2(at.x + 1.0f, at.y + 1.0f), IM_COL32(0, 0, 0, alpha / 2), text);
        dl->AddText(ImGui::GetFont(), size, at, col, text);
    }
}

// 首领顶部大血条（12px，屏宽 60%，三段刻度对应三阶段）
void Ui::drawBossBar(Game& game, const ImVec2& screen) {
    const Enemy* boss = nullptr;
    for (const Enemy& e : game.enemies()) {
        if (e.alive && e.type == EnemyType::Boss) {
            boss = &e;
            break;
        }
    }
    if (!boss) return;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const float w = screen.x * 0.60f;
    const float x0 = (screen.x - w) * 0.5f;
    const float y0 = 92.0f;
    const float h = 12.0f;
    const float ratio = std::clamp(boss->maxHp > 0.0f ? boss->hp / boss->maxHp : 0.0f, 0.0f, 1.0f);

    dl->AddRectFilled(ImVec2(x0 - 3.0f, y0 - 3.0f), ImVec2(x0 + w + 3.0f, y0 + h + 3.0f),
                      IM_COL32(10, 8, 10, 220), 3.0f);
    dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x0 + w * ratio, y0 + h), IM_COL32(206, 52, 44, 250), 2.0f);
    for (int s = 1; s < 3; ++s) {
        const float x = x0 + w * (static_cast<float>(s) / 3.0f);
        dl->AddLine(ImVec2(x, y0 - 2.0f), ImVec2(x, y0 + h + 2.0f), IM_COL32(250, 214, 150, 220), 2.0f);
    }
    dl->AddRect(ImVec2(x0, y0), ImVec2(x0 + w, y0 + h), IM_COL32(250, 200, 120, 235), 2.0f, 0, 1.6f);
    char label[96];
    const int bossStage = std::clamp(static_cast<int>(std::ceil(ratio * 3.0f)), 1, 3);
    std::snprintf(label, sizeof(label), "熔炉之核 · 阶段 %d/3 · %.0f%%", bossStage,
                  static_cast<double>(ratio * 100.0f));
    const ImVec2 sz = ImGui::CalcTextSize(label);
    textWithShadow(dl, ImVec2(screen.x * 0.5f - sz.x * 0.5f, y0 - 24.0f), IM_COL32(250, 220, 180, 240), label);
}

// 紧凑武器槽目标行（商店/三选一里也能拖拽，覆盖层之上）
void Ui::drawStashSlotRow(Game& game, const GameParams& params, float centerX, float y, bool compact) {
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const float chipW = compact ? 120.0f : 118.0f;
    const float chipH = 30.0f;
    const float gap = 8.0f;
    const float totalW = chipW * static_cast<float>(kMaxSlots) + gap * static_cast<float>(kMaxSlots - 1);
    const float x0 = centerX - totalW * 0.5f;
    for (int i = 0; i < kMaxSlots; ++i) {
        const WeaponSlot& slot = game.weapons().slots[i];
        const float x = x0 + static_cast<float>(i) * (chipW + gap);
        const ImVec2 a(x, y);
        const ImVec2 b(x + chipW, y + chipH);
        const WeaponDef d = slot.occupied() ? weaponDefAt(static_cast<WeaponId>(slot.weaponId), slot.tier, params)
                                           : WeaponDef{};
        const bool dangling = mDragStash >= 0;
        const bool hovered = dangling && ImGui::IsMouseHoveringRect(a, b, false);
        dl->AddRectFilled(a, b, hovered ? IM_COL32(30, 52, 40, 245) : IM_COL32(14, 17, 22, 235), 3.0f);
        dl->AddRect(a, b, hovered ? IM_COL32(140, 235, 170, 245) : IM_COL32(80, 92, 108, 190), 3.0f, 0,
                    hovered ? 2.4f : 1.0f);
        char label[64];
        if (!slot.occupied()) {
            std::snprintf(label, sizeof(label), "%d 空槽", i + 1);
        } else {
            std::snprintf(label, sizeof(label), "%d %s T%d", i + 1, d.name, slot.tier + 1);
        }
        dl->AddText(ImVec2(a.x + 8.0f, a.y + 6.0f),
                    slot.tier >= kMaxTier - 1 && slot.occupied() ? IM_COL32(255, 214, 120, 245)
                                                                 : IM_COL32(214, 226, 238, 235),
                    label);
        mSlotRectA[i] = a;
        mSlotRectB[i] = b;
        mSlotRectValid[i] = true;
    }
}

// 6 格暂存区（GDD v0.9 §2）：拖到槽位升阶/装备，双击整理，Esc 取消
void Ui::drawStashBar(Game& game, const GameParams& params, const UiContext& ctx) {
    (void)ctx;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    const bool overlayOpen = game.shopOpen() || game.cardOpen() || game.replaceOpen();
    const bool editable = game.stashEditable();

    const float cellW = 78.0f;
    const float cellH = 32.0f;
    const float gap = 6.0f;
    const float totalW = cellW * static_cast<float>(kStashSlots) + gap * static_cast<float>(kStashSlots - 1);
    const float x0 = screen.x * 0.5f - totalW * 0.5f;
    const float y0 = screen.y - (overlayOpen ? 104.0f : 206.0f);

    if (overlayOpen) {
        // 覆盖层之上补一行武器槽，作为拖放目标
        drawStashSlotRow(game, params, screen.x * 0.5f, y0 - 46.0f, true);
    }

    dl->AddRectFilled(ImVec2(x0 - 12.0f, y0 - 26.0f), ImVec2(x0 + totalW + 12.0f, y0 + cellH + 10.0f),
                      IM_COL32(12, 15, 20, 225), 5.0f);
    dl->AddRect(ImVec2(x0 - 12.0f, y0 - 26.0f), ImVec2(x0 + totalW + 12.0f, y0 + cellH + 10.0f),
                IM_COL32(70, 96, 120, 190), 5.0f);

    char head[128];
    std::snprintf(head, sizeof(head), "暂存区 %d/%d · %s", game.stashCount(), kStashSlots,
                  editable ? (mDragStash >= 0 ? "拖到武器槽：空槽装备 / 同名升阶" : "拖动装备或升阶 · 双击/点整理")
                           : "战斗中只读（商店/三选一里可拖）");
    dl->AddText(ImVec2(x0 - 4.0f, y0 - 23.0f), IM_COL32(196, 212, 228, 235), head);

    // V1.4.5 NEW-3：显式「整理」按钮（低帧率下双击不可靠，给一个确定性入口）
    {
        const ImVec2 ba(x0 + totalW - 46.0f, y0 - 25.0f);
        const ImVec2 bb(x0 + totalW + 4.0f, y0 - 6.0f);
        const bool hover = ImGui::IsMouseHoveringRect(ba, bb, false);
        dl->AddRectFilled(ba, bb, hover ? IM_COL32(44, 66, 54, 245) : IM_COL32(24, 32, 28, 235), 3.0f);
        dl->AddRect(ba, bb, hover ? IM_COL32(150, 230, 170, 245) : IM_COL32(86, 112, 96, 210), 3.0f, 0,
                    hover ? 2.0f : 1.0f);
        const ImVec2 tsz = ImGui::CalcTextSize("整理");
        dl->AddText(ImVec2((ba.x + bb.x - tsz.x) * 0.5f, (ba.y + bb.y - tsz.y) * 0.5f),
                    IM_COL32(206, 236, 212, 245), "整理");
        if (hover && ImGui::IsMouseClicked(0)) {
            if (!editable) {
                mStashToast = "战斗中只读：商店 / 三选一 / 结算时才能整理";
                mStashToastTimer = 1.8f;
            } else {
                const bool changed = game.autoArrangeStash();
                mStashToast = changed ? "已一键整理暂存区" : "暂存区没有可整理的武器";
                mStashToastTimer = 1.6f;
            }
            mLastStashClickIndex = -1;
            mDragStash = -1;
        }
    }

    for (int i = 0; i < kStashSlots; ++i) {
        const float x = x0 + static_cast<float>(i) * (cellW + gap);
        const ImVec2 a(x, y0);
        const ImVec2 b(x + cellW, y0 + cellH);
        const int wid = game.stashWeaponId(i);
        const int wtier = game.stashWeaponTier(i);
        const bool dragging = (mDragStash == i);
        const float flash = mDropFlash[i];
        ImU32 bg = IM_COL32(18, 21, 26, 225);
        if (wid >= 0) {
            const WeaponDef d = weaponDefAt(static_cast<WeaponId>(wid), wtier, params);
            const bool area = d.area;
            bg = area ? IM_COL32(26, 34, 24, 235) : IM_COL32(24, 28, 36, 235);
        }
        if (dragging) bg = IM_COL32(18, 21, 26, 90);
        if (flash > 0.0f) bg = IM_COL32(220, 235, 245, 220);
        dl->AddRectFilled(a, b, bg, 3.0f);
        dl->AddRect(a, b, wid >= 0 ? IM_COL32(120, 180, 220, 210) : IM_COL32(64, 72, 84, 150), 3.0f);

        if (wid < 0) {
            const char* empty = "空";
            const ImVec2 sz = ImGui::CalcTextSize(empty);
            dl->AddText(ImVec2(a.x + (cellW - sz.x) * 0.5f, a.y + 8.0f), IM_COL32(96, 104, 116, 200), empty);
        } else {
            const WeaponDef d = weaponDefAt(static_cast<WeaponId>(wid), wtier, params);
            dl->AddText(ImVec2(a.x + 7.0f, a.y + 3.0f), IM_COL32(235, 242, 248, 240), d.name);
            char tierLabelText[32];
            std::snprintf(tierLabelText, sizeof(tierLabelText), "T%d · 拖走", wtier + 1);
            const ImU32 tierColor = wtier >= kMaxTier - 1 ? IM_COL32(255, 214, 120, 235) : IM_COL32(150, 172, 190, 225);
            dl->AddText(ImVec2(a.x + 7.0f, a.y + 17.0f), tierColor, tierLabelText);
        }

        // 拖拽源 / 双击整理（V1.4.4：自己算双击，低帧率下 0.45s 窗口仍然生效）
        if (ImGui::IsMouseHoveringRect(a, b, false)) {
            if (wid >= 0 && ImGui::IsMouseClicked(0)) {
                const double now = ImGui::GetTime();
                const bool sameCell = (mLastStashClickIndex == i);
                // V1.4.5 NEW-3：0.45s → 0.60s（18-20 FPS 下物理 0.42s 的双击实测会到 0.459s）
                const bool doubleClick = editable && sameCell && (now - mLastStashClickTime) <= 0.60;
                if (doubleClick) {
                    mLastStashClickIndex = -1;
                    mLastStashClickTime = now;
                    const bool changed = game.autoArrangeStash();
                    mStashToast = changed ? "已一键整理暂存区" : "暂存区没有可整理的武器";
                    mStashToastTimer = 1.6f;
                    mDragStash = -1;
                } else if (editable) {
                    mLastStashClickIndex = i;
                    mLastStashClickTime = now;
                    mDragStash = i;
                } else {
                    // V1.4.4：战斗中点击也要有反馈（原来静默无提示）
                    mLastStashClickIndex = -1;
                    mStashToast = "战斗中只读：商店 / 三选一 / 结算时才能拖动";
                    mStashToastTimer = 1.8f;
                }
            }
        }
    }

    // 拖拽中的幽灵卡片 + 松手判定
    if (mDragStash >= 0) {
        const int wid = game.stashWeaponId(mDragStash);
        if (wid < 0) {
            mDragStash = -1;
        } else if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            mDragStash = -1;
        } else {
            const ImVec2 mouse = ImGui::GetIO().MousePos;
            const int dragTier = game.stashWeaponTier(mDragStash);
            const WeaponDef d = weaponDefAt(static_cast<WeaponId>(wid), dragTier, params);
            dl->AddRectFilled(ImVec2(mouse.x + 12.0f, mouse.y - 12.0f),
                              ImVec2(mouse.x + 132.0f, mouse.y + 16.0f), IM_COL32(30, 38, 48, 235), 3.0f);
            dl->AddRect(ImVec2(mouse.x + 12.0f, mouse.y - 12.0f),
                        ImVec2(mouse.x + 132.0f, mouse.y + 16.0f), IM_COL32(150, 220, 250, 235), 3.0f, 0, 1.6f);
            char ghost[64];
            std::snprintf(ghost, sizeof(ghost), "%s T%d", d.name, dragTier + 1);
            dl->AddText(ImVec2(mouse.x + 18.0f, mouse.y - 8.0f), IM_COL32(240, 246, 252, 245), ghost);

            if (ImGui::IsMouseReleased(0)) {
                int target = -1;
                for (int s = 0; s < kMaxSlots; ++s) {
                    if (!mSlotRectValid[s]) continue;
                    if (ImGui::IsMouseHoveringRect(mSlotRectA[s], mSlotRectB[s], false)) {
                        target = s;
                        break;
                    }
                }
                const int from = mDragStash;
                mDragStash = -1;
                if (target >= 0) {
                    const AttachResult r = game.attachWeapon(from, target);
                    switch (r) {
                        case AttachResult::Ok:
                            mStashToast = "已装备";
                            mDropFlash[from] = 0.12f;
                            break;
                        case AttachResult::Upgraded:
                            mStashToast = "已升阶";
                            mDropFlash[from] = 0.12f;
                            break;
                        case AttachResult::NeedsConfirm:
                            mStashToast = "异名槽：确认后替换并分解返还（按阶数 30/60/90%）";
                            break;
                        case AttachResult::MaxTier:
                            mStashToast = "该武器已满级（T3）";
                            break;
                        case AttachResult::Locked:
                            mStashToast = "战斗中不能改武器，请在商店/三选一里拖";
                            break;
                        default:
                            break;
                    }
                    mStashToastTimer = 1.6f;
                }
            }
        }
    }

    for (int i = 0; i < kStashSlots; ++i) {
        if (mDropFlash[i] > 0.0f) mDropFlash[i] = std::max(0.0f, mDropFlash[i] - ImGui::GetIO().DeltaTime);
    }
    if (mStashToastTimer > 0.0f) {
        mStashToastTimer -= ImGui::GetIO().DeltaTime;
        const int alpha = static_cast<int>(235.0f * std::clamp(mStashToastTimer / 0.5f, 0.0f, 1.0f));
        const ImVec2 sz = ImGui::CalcTextSize(mStashToast.c_str());
        // V1.4.5 NEW-4：提示挪到暂存区面板上方，避免压住底部队列槽位文字
        const float toastY = overlayOpen ? (y0 - 80.0f) : (y0 - 46.0f);
        const ImVec2 ta(screen.x * 0.5f - sz.x * 0.5f - 10.0f, toastY - 4.0f);
        const ImVec2 tb(screen.x * 0.5f + sz.x * 0.5f + 10.0f, toastY + sz.y + 4.0f);
        dl->AddRectFilled(ta, tb, IM_COL32(12, 15, 20, static_cast<int>(alpha * 0.72f)), 3.0f);
        textWithShadow(dl, ImVec2(screen.x * 0.5f - sz.x * 0.5f, toastY),
                       IM_COL32(255, 224, 150, alpha), mStashToast.c_str());
    }
}

// 异名槽替换确认（GDD v0.9 §2.2）：装 X 会分解 Y，返还 30% 售价；确认才替换
void Ui::drawReplacePanel(Game& game, const UiContext& ctx) {
    (void)ctx;
    if (!game.replaceOpen()) return;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    dl->AddRectFilled(ImVec2(0, 0), screen, IM_COL32(6, 8, 12, 215));

    const GameParams defaults;
    const int wid = game.pendingWeaponId();
    const int incomingTier = game.pendingWeaponTier();
    const int slot = game.pendingTargetSlot();
    const WeaponDef incoming =
        wid >= 0 ? weaponDefAt(static_cast<WeaponId>(wid), std::clamp(incomingTier, 0, kMaxTier - 1), defaults)
                 : WeaponDef{};
    WeaponDef outgoing;
    int slotTier = 0;
    if (slot >= 0 && slot < kMaxSlots) {
        const WeaponSlot& s = game.weapons().slots[slot];
        slotTier = s.tier;
        if (s.occupied()) outgoing = weaponDefAt(static_cast<WeaponId>(s.weaponId), s.tier, defaults);
    }

    char title[192];
    std::snprintf(title, sizeof(title), "槽位 %d 已有 %s：确认替换？", slot + 1, outgoing.name);
    textCentered(dl, ImVec2(screen.x * 0.5f, screen.y * 0.5f - 110.0f), IM_COL32(240, 246, 252, 250), title);

    char line[224];
    std::snprintf(line, sizeof(line), "装备 %s T%d · 分解 %s T%d · 返还 %d 货币（按被分解武器阶数累进 30/60/90%%）",
                  incoming.name, incomingTier + 1, outgoing.name, slotTier + 1, game.pendingRefund());
    textCentered(dl, ImVec2(screen.x * 0.5f, screen.y * 0.5f - 72.0f), IM_COL32(255, 214, 120, 240), line);
    textCentered(dl, ImVec2(screen.x * 0.5f, screen.y * 0.5f - 44.0f), IM_COL32(180, 192, 206, 225),
                 "按 1 确认替换 · 0 或 Esc 取消（取消后武器弹回暂存区）");

    const float btnW = 190.0f;
    const float btnH = 44.0f;
    const ImVec2 okA(screen.x * 0.5f - btnW - 10.0f, screen.y * 0.5f + 4.0f);
    const ImVec2 okB(okA.x + btnW, okA.y + btnH);
    const bool okHover = ImGui::IsMouseHoveringRect(okA, okB, false);
    if (okHover && ImGui::IsMouseClicked(0)) mReplaceSlot = 1;
    dl->AddRectFilled(okA, okB, okHover ? IM_COL32(46, 66, 40, 248) : IM_COL32(24, 34, 22, 235), 5.0f);
    dl->AddRect(okA, okB, IM_COL32(150, 225, 160, 235), 5.0f, 0, okHover ? 3.0f : 2.0f);
    {
        const char* text = "确认替换  1";
        const ImVec2 sz = ImGui::CalcTextSize(text);
        dl->AddText(ImVec2(okA.x + (btnW - sz.x) * 0.5f, okA.y + 12.0f), IM_COL32(226, 246, 230, 245), text);
    }

    const ImVec2 noA(screen.x * 0.5f + 10.0f, okA.y);
    const ImVec2 noB(noA.x + btnW, noA.y + btnH);
    const bool noHover = ImGui::IsMouseHoveringRect(noA, noB, false);
    if (noHover && ImGui::IsMouseClicked(0)) mReplaceSlot = 0;
    dl->AddRectFilled(noA, noB, noHover ? IM_COL32(52, 34, 34, 248) : IM_COL32(26, 20, 20, 235), 5.0f);
    dl->AddRect(noA, noB, IM_COL32(226, 140, 120, 230), 5.0f, 0, noHover ? 3.0f : 2.0f);
    {
        const char* text = "取消  0";
        const ImVec2 sz = ImGui::CalcTextSize(text);
        dl->AddText(ImVec2(noA.x + (btnW - sz.x) * 0.5f, noA.y + 12.0f), IM_COL32(244, 228, 222, 240), text);
    }
}

// 三选一面板：战斗中暂停，鼠标点击或按 1/2/3
void Ui::drawCardPanel(Game& game, const UiContext& ctx) {
    (void)ctx;
    if (!game.cardOpen()) return;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    dl->AddRectFilled(ImVec2(0, 0), screen, IM_COL32(6, 8, 12, 210));

    const auto& cards = game.cards();
    const int n = static_cast<int>(cards.size());
    if (n <= 0) return;

    const float cardW = 300.0f;
    const float cardH = 214.0f;
    const float gap = 26.0f;
    const float totalW = cardW * static_cast<float>(n) + gap * static_cast<float>(n - 1);
    const float x0 = screen.x * 0.5f - totalW * 0.5f;
    const float y0 = screen.y * 0.5f - cardH * 0.5f + 18.0f;

    char title[160];
    std::snprintf(title, sizeof(title), "升级！LV %d · 货币 %d · 选择一张强化（1 / 2 / 3 或点击）", game.level(),
                  game.currency());
    textCentered(dl, ImVec2(screen.x * 0.5f, y0 - 44.0f), IM_COL32(240, 246, 252, 250), title);

    for (int i = 0; i < n; ++i) {
        const CardChoice& card = cards[static_cast<size_t>(i)];
        const ImVec2 a(x0 + static_cast<float>(i) * (cardW + gap), y0);
        const ImVec2 b(a.x + cardW, a.y + cardH);
        // 武器卡在暂存区满时置灰、不可选（GDD v0.9 §2.2：先腾空）
        const bool blocked = (card.kind == CardKind::Weapon) && game.stashFull();
        const bool hovered = !blocked && ImGui::IsMouseHoveringRect(a, b, false);
        // V1.4.5 NEW-2：点置灰武器卡给提示（与键盘 1/2/3 一致）
        if (ImGui::IsMouseHoveringRect(a, b, false) && ImGui::IsMouseClicked(0)) {
            if (blocked) game.setNotice("暂存区已满：先拖到武器槽或双击整理，再选武器卡");
            else mCardChoice = i;
        }

        ImU32 accent = IM_COL32(110, 175, 235, 255);
        const char* kindName = "道具";
        if (card.kind == CardKind::Weapon) {
            accent = IM_COL32(240, 168, 82, 255);
            kindName = "武器";
        } else if (card.kind == CardKind::Mech) {
            accent = IM_COL32(186, 138, 240, 255);
            kindName = "机制";
        } else if (card.def) {
            const glm::ivec3 c = itemCategoryColor(card.def->cat);
            accent = IM_COL32(c.x, c.y, c.z, 255);
        }

        dl->AddRectFilled(a, b, hovered ? IM_COL32(30, 36, 46, 248)
                                        : (blocked ? IM_COL32(20, 20, 20, 220) : IM_COL32(18, 21, 26, 240)),
                          6.0f);
        dl->AddRect(a, b, blocked ? IM_COL32(90, 84, 62, 200)
                                  : (hovered ? IM_COL32(255, 255, 255, 235) : accent),
                    6.0f, 0, hovered ? 3.0f : 2.0f);
        dl->AddRectFilled(ImVec2(a.x, a.y), ImVec2(b.x, a.y + 5.0f),
                          blocked ? IM_COL32(120, 108, 70, 220) : accent, 4.0f);

        char head[64];
        std::snprintf(head, sizeof(head), "%s · %s", kindName,
                      card.rarity >= 3 ? "史诗" : (card.rarity == 2 ? "稀有" : "普通"));
        dl->AddText(ImVec2(a.x + 16.0f, a.y + 16.0f), accent, head);
        dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 1.10f, ImVec2(a.x + 16.0f, a.y + 42.0f),
                    IM_COL32(240, 246, 252, 250), card.name.c_str());
        dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 0.92f, ImVec2(a.x + 16.0f, a.y + 86.0f),
                    IM_COL32(200, 212, 226, 235), card.desc.c_str(), nullptr, cardW - 32.0f);
        if (card.kind == CardKind::Item && card.stackMax > 0) {
            char st[64];
            std::snprintf(st, sizeof(st), "已持有 %d / %d 层", card.stackCount, card.stackMax);
            dl->AddText(ImVec2(a.x + 16.0f, a.y + cardH - 62.0f), IM_COL32(150, 196, 226, 230), st);
        }
        if (blocked) {
            dl->AddText(ImVec2(a.x + 16.0f, a.y + cardH - 40.0f), IM_COL32(235, 170, 90, 240),
                        "暂存区已满：先清空再选");
        }
        if (card.kind == CardKind::Weapon) {
            dl->AddText(ImVec2(a.x + 16.0f, a.y + cardH - 40.0f), IM_COL32(240, 180, 100, 235),
                        "选后进暂存区，拖到槽位生效");
        }

        char key[24];
        std::snprintf(key, sizeof(key), "按 %d", i + 1);
        const ImVec2 ksz = ImGui::CalcTextSize(key);
        dl->AddRectFilled(ImVec2(b.x - ksz.x - 26.0f, b.y - 34.0f), ImVec2(b.x - 10.0f, b.y - 10.0f),
                          IM_COL32(40, 46, 56, 220), 3.0f);
        dl->AddText(ImVec2(b.x - ksz.x - 18.0f, b.y - 31.0f), IM_COL32(225, 235, 245, 240), key);
    }

    // 刷新三张卡：比商店便宜、同样递增、每次升级重置；每次升级最多 2 次（GDD v0.7 §3）
    const float btnW = 232.0f;
    const float btnH = 40.0f;
    const ImVec2 btnA(screen.x * 0.5f - btnW * 0.5f, y0 + cardH + 24.0f);
    const ImVec2 btnB(btnA.x + btnW, btnA.y + btnH);
    const int maxRerolls = economyTuning().cardRerollMaxPerLevel;
    const bool limitReached = game.cardRerolls() >= maxRerolls;
    const bool canReroll = !limitReached && game.currency() >= game.cardRerollPrice();
    const bool btnHover = canReroll && ImGui::IsMouseHoveringRect(btnA, btnB, false);
    if (btnHover && ImGui::IsMouseClicked(0)) mCardReroll = true;
    dl->AddRectFilled(btnA, btnB,
                      canReroll ? (btnHover ? IM_COL32(40, 48, 62, 245) : IM_COL32(24, 28, 36, 235))
                                : IM_COL32(18, 20, 24, 205),
                      4.0f);
    dl->AddRect(btnA, btnB, canReroll ? IM_COL32(150, 205, 245, 225) : IM_COL32(72, 76, 82, 165), 4.0f);
    char label[96];
    if (limitReached) {
        std::snprintf(label, sizeof(label), "本次升级已刷新 %d 次（上限 %d）", game.cardRerolls(), maxRerolls);
    } else if (canReroll) {
        std::snprintf(label, sizeof(label), "刷新（%d 货币）  R", game.cardRerollPrice());
    } else {
        std::snprintf(label, sizeof(label), "刷新需 %d 货币（不足）  R", game.cardRerollPrice());
    }
    const ImVec2 lsz = ImGui::CalcTextSize(label);
    dl->AddText(ImVec2(btnA.x + (btnW - lsz.x) * 0.5f, btnA.y + 11.0f),
                canReroll ? IM_COL32(232, 242, 250, 245) : IM_COL32(130, 134, 140, 225), label);

    char sub[128];
    std::snprintf(sub, sizeof(sub), "已刷新 %d / %d 次 · 货币 %d · 选完卡后重置为 %d", game.cardRerolls(), maxRerolls,
                  game.currency(), cardRerollPriceFor(0));
    textCentered(dl, ImVec2(screen.x * 0.5f, btnB.y + 24.0f), IM_COL32(168, 180, 194, 210), sub);
}

UiActions Ui::drawPanel(bool* open, GameParams& params, Game& game, const UiContext& ctx) {
    UiActions actions;
    if (!open || !*open) return actions;

    ImGui::SetNextWindowSize(ImVec2(440.0f, 688.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(16.0f, 14.0f), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("灰盒参数面板", open)) {
        ImGui::End();
        return actions;
    }

    ImGui::TextDisabled("六项可调参数 · 改动下一帧生效（无需重启）");

    ImGui::SeparatorText("战斗参数");
    ImGui::SliderFloat("伤害", &params.weaponDamage, 1.0f, 40.0f, "%.1f");
    ImGui::SliderFloat("射速（发/秒）", &params.fireRate, 1.0f, 15.0f, "%.2f");
    ImGui::SliderFloat("移速（m/s）", &params.moveSpeed, 2.0f, 12.0f, "%.2f");
    ImGui::SliderFloat("后坐力（度/发）", &params.recoilKickDeg, 0.0f, 1.2f, "%.2f");
    ImGui::SliderFloat("攻击前摇（秒）", &params.enemyWindup, 0.15f, 1.5f, "%.2f");
    ImGui::SliderFloat("房间宽（m）", &params.roomWidth, 14.0f, 50.0f, "%.1f");
    ImGui::SliderFloat("房间深（m）", &params.roomDepth, 14.0f, 50.0f, "%.1f");

    ImGui::SeparatorText("强化三档（结果可感知）");
    if (ImGui::Button("基础")) {
        actions.requestTier = PowerTier::Base;
        actions.requestTierApply = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("强化")) {
        actions.requestTier = PowerTier::Upgraded;
        actions.requestTierApply = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("极限")) {
        actions.requestTier = PowerTier::Extreme;
        actions.requestTierApply = true;
    }
    ImGui::SameLine();
    ImGui::TextDisabled("当前 TTK %.2fs", game.stats().lastTtk);

    ImGui::SeparatorText("武器槽（1-6 / 滚轮 切换，选中槽 = 手动瞄准）");
    for (int i = 0; i < kMaxSlots; ++i) {
        const WeaponSlot& slot = game.weapons().slots[i];
        if (i > 0) ImGui::SameLine();
        if (i >= game.unlockedSlots()) {
            ImGui::TextDisabled("%d 锁", i + 1);
            continue;
        }
        const bool current = game.weapons().selected == i;
        char label[64];
        if (!slot.occupied()) {
            std::snprintf(label, sizeof(label), "%d 空槽", i + 1);
        } else {
            const WeaponDef d = weaponDef(static_cast<WeaponId>(slot.weaponId), params);
            std::snprintf(label, sizeof(label), "%d %s T%d", i + 1, d.name, slot.tier + 1);
        }
        if (current) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.42f, 0.58f, 1.0f));
        if (ImGui::Button(label) && slot.occupied()) actions.requestWeapon = i;
        if (current) ImGui::PopStyleColor();
    }
    {
        const WeaponDef cur = game.activeWeaponDef();
        const WeaponSlot& slot = game.activeSlot();
        ImGui::TextDisabled("%s T%d · %s", cur.name, slot.tier + 1, cur.role);
        ImGui::TextDisabled("爆发 %.0f DPS · 摊入换弹/过热 %.0f DPS", cur.burstDps(), cur.sustainedDps());
        if (cur.kind == WeaponKind::Melee) {
            ImGui::TextDisabled("近战 %.1fm / %.0f° 扇角 / 冷却 %.2fs / 不耗弹药", cur.range, cur.arcDeg,
                                1.0f / std::max(cur.fireRate, 0.05f));
        } else if (cur.kind == WeaponKind::Beam) {
            ImGui::TextDisabled("连续 %.0f DPS · 能量 %.0f（%.1fs 喷射）· 过热锁死 %.1fs", cur.damage,
                                cur.energyMax, cur.energyMax / std::max(cur.energyDrain, 0.01f), cur.overheatLock);
        } else {
            ImGui::TextDisabled("单发 %.1f × %d 丸 · %.2f 发/秒 · 弹匣 %d · 换弹 %.1fs · 后坐力 %.2f°/发", cur.damage,
                                cur.pellets, cur.fireRate, cur.magSize, cur.reloadTime, cur.recoilKickDeg);
            if (cur.kind == WeaponKind::Explosive) {
                ImGui::TextDisabled("爆炸半径 %.1fm · 边缘伤害 %.0f", cur.explosionRadius, cur.splashDamage);
            }
            if (cur.chain > 0) ImGui::TextDisabled("连锁 %d 个目标（70%% 伤害）", cur.chain);
        }
    }

    ImGui::SeparatorText("成长循环（GDD v0.9）");
    ImGui::Text("LV %d  经验 %.0f / %.0f  槽位 %d/6  强化 %d 次", game.level(), game.xp(), game.xpNeed(),
                game.unlockedSlots(), game.cardsTaken());
    ImGui::Text("节点 %d/%d · %s", game.roomIndex() + 1, game.roomTotal(), game.roomName());
    ImGui::Text("击杀 %d / 预算 %d · 同屏 %d/%d · 进攻 %d/%d · 待刷 %d", game.stats().kills, game.enemiesTotal(),
                game.enemiesAlive(), game.spawnCap(), game.attackersNow(), game.attackersCap(),
                game.spawnRemaining());
    ImGui::Text("暂存区 %d/%d · 伤害数字 %d/%d%s", game.stashCount(), kStashSlots, game.debugDamageNumbersAlive(),
                game.damageNumberCap(), game.performanceSoft() ? " · 软渲染降级" : "");
    ImGui::TextDisabled("伤害 +%.0f%% · 射速 +%.0f%% · 暴击 %.0f%% ×%.1f · 减伤 %.0f%% · 群战 +%.0f%% · 精英 +%.0f%%",
                        game.mods().dmgAdd * 100.0f, game.mods().rateAdd * 100.0f, game.mods().critAdd * 100.0f,
                        game.mods().critMul, game.mods().dmgReduce * 100.0f, game.mods().areaAdd * 100.0f,
                        game.mods().eliteAdd * 100.0f);

    ImGui::SeparatorText("渲染");
    int mode = params.toonShading ? 0 : 1;
    if (ImGui::RadioButton("Toon（卡通材质）", mode == 0)) {
        params.toonShading = true;
        actions.requestToggleToon = true;
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("Flat（调试）", mode == 1)) {
        params.toonShading = false;
        actions.requestToggleToon = true;
    }
    // V1.4.9：色阶与描边默认关（开关打开后行为与旧版一致）
    ImGui::Checkbox("色阶（3 阶分段）", &params.toonBanding);
    ImGui::SameLine();
    ImGui::Checkbox("描边", &params.outlines);
    ImGui::SliderFloat("描边宽度（px）", &params.outlineWidthPx, 0.5f, 4.0f, "%.2f");
    ImGui::SliderFloat("深度 eps(1080p m)", &params.outlineDepthEps, 0.005f, 0.10f, "%.3f");
    ImGui::SliderFloat("法线 epsilon", &params.outlineNormalEps, 0.1f, 1.6f, "%.2f");
    ImGui::SliderFloat("粗判据(m,1080p)", &params.outlineDepthCoarse, 0.10f, 1.20f, "%.2f");
    ImGui::SeparatorText("输入");
    ImGui::SliderFloat("鼠标灵敏度（度/px）", &params.mouseSensitivity, 0.02f, 0.40f, "%.3f");
    ImGui::Checkbox("反转 Y 轴", &params.invertLookY);
    ImGui::SliderFloat("键盘转视角（度/秒）", &params.keyLookSpeed, 40.0f, 300.0f, "%.0f");
    ImGui::Checkbox("VNC 鼠标模式（不锁定指针，远程桌面用）", &params.vncMouseMode);
    ImGui::TextDisabled(params.vncMouseMode
                            ? "不锁定指针：方向键 / IJKL 转视角（Xvnc/noVNC 用），鼠标点击仅操作界面"
                            : "默认锁定指针：移动鼠标直接转视角；Esc 释放，点击画面重新锁定");
    ImGui::Checkbox("程序化音效", &params.audio);

    ImGui::SeparatorText("光照");
    ImGui::ColorEdit3("环境光·天空", &params.ambientSky.x, ImGuiColorEditFlags_Float);
    ImGui::ColorEdit3("环境光·地面", &params.ambientGround.x, ImGuiColorEditFlags_Float);
    ImGui::ColorEdit3("天花板基色", &params.ceilingColor.x, ImGuiColorEditFlags_Float);
    bool edgeDebug = params.outlineDebug != 0;
    if (ImGui::Checkbox("描边来源调试（红=平面 蓝=粗深度 绿=法线）", &edgeDebug)) {
        params.outlineDebug = edgeDebug ? 1 : 0;
    }
    ImGui::Checkbox("硬边阴影", &params.shadows);
    ImGui::SliderFloat("暗角", &params.vignette, 0.0f, 0.9f, "%.2f");
    if (ImGui::Checkbox("兼容渲染（跳过 MRT/后处理，黑屏时开）", &params.safeRender)) {
        logInfo("兼容渲染（--safe）通过面板切换：%s", params.safeRender ? "开" : "关");
    }

    ImGui::SeparatorText("对比场景 / 截图");
    if (ImGui::Button("固定机位 3m")) {
        actions.requestCompareDistance = 3;
    }
    ImGui::SameLine();
    if (ImGui::Button("5m")) {
        actions.requestCompareDistance = 5;
    }
    ImGui::SameLine();
    if (ImGui::Button("10m")) {
        actions.requestCompareDistance = 10;
    }
    ImGui::SameLine();
    if (ImGui::Button("退出对比")) {
        actions.requestExitCompare = true;
    }
    if (ImGui::Button("截图当前画面（F5）")) {
        actions.requestScreenshot = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("导出 6 张 1080p 对比图")) {
        actions.requestExportSequence = true;
    }

    ImGui::SeparatorText("诊断");
    ImGui::Text("FPS %.1f  帧耗时 %.2f ms  CPU 提交 %.2f ms", ctx.fps, ctx.frameMs, ctx.cpuMs);
    ImGui::Text("绘制调用 %d   分辨率 %dx%d", ctx.drawCalls, ctx.width, ctx.height);
    ImGui::Text("命中反馈延迟 %d 帧", game.stats().hitmarkerLatencyFrames);
    ImGui::Text("射击 %d  命中 %d  命中率 %.0f%%", game.stats().shots, game.stats().hits,
                game.stats().accuracy() * 100.0f);
    ImGui::Text("击杀 %d  闪避 %d  TTK(最近) %.2fs", game.stats().kills, game.stats().dodges,
                game.stats().lastTtk);

    ImGui::SeparatorText("固定规格（只读）");
    ImGui::TextDisabled("弹匣 %d · 换弹 %.1fs · 散布 %.2f°", params.magSize, params.reloadTime, params.spreadDeg);
    ImGui::TextDisabled("冲刺冷却 %.2fs · 无敌 %.2fs · 弹匣内 %d 发", params.dashCooldown, params.dashInvuln,
                        params.magSize);

    ImGui::Separator();
    if (ImGui::Button("重开一局")) {
        actions.requestRestart = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("退出游戏")) {
        actions.requestQuit = true;
    }

    ImGui::End();
    return actions;
}

} // namespace kese
