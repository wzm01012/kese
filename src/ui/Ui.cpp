#include "ui/Ui.h"
#include "ui/UiGlyphs.h"
#include "core/Log.h"
#include "gfx/GLCommon.h"

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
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
    const WeaponState& weapon = game.weapon();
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

    // —— 准星（按武器改形状：炮大缺口、刀贴身、激光细长）——
    if (player.alive) {
        const WeaponDef wdef = game.currentWeaponDef();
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

    // —— 生命 ——
    {
        const ImVec2 pos(36.0f, screen.y - 74.0f);
        const ImVec2 barSize(300.0f, 20.0f);
        const float ratio = player.maxHp > 0.0f ? player.hp / player.maxHp : 0.0f;
        const ImU32 fill = ratio > 0.5f ? IM_COL32(84, 200, 120, 255)
                                        : (ratio > 0.25f ? IM_COL32(230, 190, 70, 255) : IM_COL32(220, 70, 60, 255));
        drawBar(dl, pos, barSize, ratio, fill, IM_COL32(20, 22, 26, 200), IM_COL32(120, 128, 140, 200));
        char buf[64];
        std::snprintf(buf, sizeof(buf), "生命 %d / %d", static_cast<int>(std::ceil(player.hp)),
                      static_cast<int>(player.maxHp));
        textWithShadow(dl, ImVec2(pos.x, pos.y - 24.0f), IM_COL32(230, 235, 240, 240), buf);
    }

    // —— 弹药 / 能量 / 冷却 ——
    {
        const WeaponDef def = game.currentWeaponDef();
        const ImVec2 pos(screen.x - 36.0f, screen.y - 74.0f);
        char state[96] = {0};
        float ratio = 0.0f;
        ImU32 fill = IM_COL32(120, 175, 235, 255);

        if (def.kind == WeaponKind::Melee) {
            const float interval = 1.0f / std::max(def.fireRate, 0.05f);
            const float cd = std::max(weapon.fireTimer, 0.0f);
            ratio = 1.0f - std::min(cd / interval, 1.0f);
            fill = IM_COL32(235, 205, 120, 255);
            if (cd > 0.001f) {
                std::snprintf(state, sizeof(state), "挥砍冷却 %.1fs", cd);
            } else {
                std::snprintf(state, sizeof(state), "近战就绪 · 不耗弹药");
            }
        } else if (def.kind == WeaponKind::Beam) {
            const float maxEnergy = std::max(def.energyMax, 0.01f);
            ratio = weapon.energy / maxEnergy;
            if (weapon.overheated) {
                fill = IM_COL32(225, 90, 70, 255);
                std::snprintf(state, sizeof(state), "过热锁死 %.1fs",
                              std::max(weapon.overheatTimer, 0.0f));
            } else {
                fill = IM_COL32(90, 220, 245, 255);
                std::snprintf(state, sizeof(state), "能量 %d%%",
                              static_cast<int>(std::ceil(ratio * 100.0f)));
            }
        } else if (weapon.reloading) {
            ratio = 1.0f - weapon.reloadTimer / std::max(def.reloadTime, 0.01f);
            fill = IM_COL32(230, 190, 70, 255);
            std::snprintf(state, sizeof(state), "换弹中 %.1fs", std::max(weapon.reloadTimer, 0.0f));
        } else {
            const int mag = std::max(def.magSize, 1);
            ratio = static_cast<float>(weapon.ammo) / static_cast<float>(mag);
            std::snprintf(state, sizeof(state), "弹药 %d / %d", weapon.ammo, def.magSize);
        }

        // 武器名 + 状态
        char title[64];
        std::snprintf(title, sizeof(title), "%s", def.name);
        const ImVec2 nameSize = ImGui::CalcTextSize(title);
        textWithShadow(dl, ImVec2(pos.x - nameSize.x, pos.y - 50.0f), IM_COL32(190, 205, 220, 225), title);
        const ImVec2 sz = ImGui::CalcTextSize(state);
        textWithShadow(dl, ImVec2(pos.x - sz.x, pos.y - 26.0f), IM_COL32(235, 240, 245, 240), state);
        drawBar(dl, ImVec2(pos.x - 220.0f, pos.y), ImVec2(220.0f, 12.0f), ratio, fill,
                IM_COL32(20, 22, 26, 200), IM_COL32(120, 128, 140, 200));
    }

    // —— 武器栏（1-4，当前高亮）——
    {
        const int current = static_cast<int>(game.weaponId());
        const float chipW = 112.0f;
        const float gap = 8.0f;
        const float totalW = chipW * static_cast<float>(kWeaponCount) + gap * (kWeaponCount - 1);
        float x = center.x - totalW * 0.5f;
        const float y = screen.y - 124.0f;
        for (int i = 0; i < kWeaponCount; ++i) {
            const WeaponDef def = weaponDef(static_cast<WeaponId>(i), params);
            const bool active = (i == current);
            const ImU32 bg = active ? IM_COL32(34, 46, 58, 228) : IM_COL32(14, 16, 20, 170);
            const ImU32 border = active ? IM_COL32(110, 200, 245, 240) : IM_COL32(90, 98, 110, 150);
            dl->AddRectFilled(ImVec2(x, y), ImVec2(x + chipW, y + 26.0f), bg, 3.0f);
            dl->AddRect(ImVec2(x, y), ImVec2(x + chipW, y + 26.0f), border, 3.0f, 0, active ? 2.0f : 1.0f);
            char label[48];
            std::snprintf(label, sizeof(label), "%d %s", i + 1, def.name);
            dl->AddText(ImVec2(x + 9.0f, y + 5.0f),
                        active ? IM_COL32(238, 246, 252, 255) : IM_COL32(148, 156, 168, 220), label);
            x += chipW + gap;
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

    // —— 未锁定鼠标提示 ——
    if (player.alive && !game.demoFinished()) {
        if (ctx.vncMouseMode) {
            textCentered(dl, ImVec2(center.x, center.y + 90.0f), IM_COL32(235, 240, 245, 230),
                         "按住右键拖拽转视角 · 方向键 / IJKL 也可转 · F1 关闭 VNC 鼠标模式");
        } else if (!ctx.mouseCaptured) {
            textCentered(dl, ImVec2(center.x, center.y + 90.0f), IM_COL32(235, 240, 245, 230), "点击画面锁定鼠标");
        }
    }

    // —— 计时 / 击杀 ——
    {
        char buf[96];
        std::snprintf(buf, sizeof(buf), "剩余 %.1fs    击杀 %d", game.demoTimer(), stats.kills);
        textCentered(dl, ImVec2(center.x, 34.0f), IM_COL32(235, 240, 245, 240), buf);

        char hint[160];
        std::snprintf(hint, sizeof(hint), "WASD 移动 · 左键射击 · 1-4/滚轮 换武器 · Shift 冲刺 · R 换弹 · 右键拖拽转视角 · F1 参数 · F2 渲染 · F3 对比");
        textCentered(dl, ImVec2(center.x, screen.y - 22.0f), IM_COL32(170, 180, 190, 190), hint);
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

    // —— 阵亡 / 结束 ——
    if (!player.alive || game.demoFinished()) {
        dl->AddRectFilled(ImVec2(0, 0), screen, IM_COL32(6, 8, 12, 165));
        if (!player.alive) {
            textCentered(dl, ImVec2(center.x, center.y - 60.0f), IM_COL32(235, 90, 80, 255), "你已阵亡");
        } else {
            textCentered(dl, ImVec2(center.x, center.y - 92.0f), IM_COL32(235, 240, 245, 255), "60 秒交战结束");
        }

        char line[160];
        std::snprintf(line, sizeof(line), "击杀 %d    命中率 %.0f%%    命中 %d/%d", stats.kills,
                      stats.accuracy() * 100.0f, stats.hits, stats.shots);
        textCentered(dl, ImVec2(center.x, center.y - 26.0f), IM_COL32(215, 225, 235, 245), line);
        std::snprintf(line, sizeof(line), "最佳 TTK %.2fs    闪避 %d    承受伤害 %.0f", stats.bestTtk,
                      stats.dodges, stats.damageTaken);
        textCentered(dl, ImVec2(center.x, center.y + 6.0f), IM_COL32(200, 212, 225, 240), line);
        textCentered(dl, ImVec2(center.x, center.y + 56.0f), IM_COL32(180, 195, 210, 230), "按 Enter 重新开始");
    }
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

    ImGui::SeparatorText("武器（1-4 / 滚轮 切换）");
    for (int i = 0; i < kWeaponCount; ++i) {
        const WeaponDef def = weaponDef(static_cast<WeaponId>(i), params);
        if (i > 0) ImGui::SameLine();
        const bool current = static_cast<int>(game.weaponId()) == i;
        if (current) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.42f, 0.58f, 1.0f));
        if (ImGui::Button(def.name)) actions.requestWeapon = i;
        if (current) ImGui::PopStyleColor();
    }
    {
        const WeaponDef cur = game.currentWeaponDef();
        ImGui::TextDisabled("%s · %s", cur.name, cur.role);
        ImGui::TextDisabled("爆发 %.0f DPS · 摊入换弹/过热 %.0f DPS", cur.burstDps(), cur.sustainedDps());
        if (cur.kind == WeaponKind::Melee) {
            ImGui::TextDisabled("近战 %.1fm / %.0f° 扇角 / 冷却 %.2fs / 不耗弹药", cur.range, cur.arcDeg,
                                1.0f / std::max(cur.fireRate, 0.05f));
        } else if (cur.kind == WeaponKind::Beam) {
            ImGui::TextDisabled("连续 %.0f DPS · 能量 %.0f（%.1fs 喷射）· 过热锁死 %.1fs", cur.damage,
                                cur.energyMax, cur.energyMax / std::max(cur.energyDrain, 0.01f),
                                cur.overheatLock);
        } else {
            ImGui::TextDisabled("单发 %.0f · %.2f 发/秒 · 弹匣 %d · 换弹 %.1fs · 后坐力 %.2f°/发", cur.damage,
                                cur.fireRate, cur.magSize, cur.reloadTime, cur.recoilKickDeg);
            if (cur.kind == WeaponKind::Explosive) {
                ImGui::TextDisabled("爆炸半径 %.1fm · 边缘伤害 %.0f", cur.explosionRadius, cur.splashDamage);
            }
        }
    }

    ImGui::SeparatorText("渲染");
    int mode = params.toonShading ? 0 : 1;
    if (ImGui::RadioButton("Toon（色阶 + 描边）", mode == 0)) {
        params.toonShading = true;
        actions.requestToggleToon = true;
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("Flat（调试）", mode == 1)) {
        params.toonShading = false;
        actions.requestToggleToon = true;
    }
    ImGui::SliderFloat("描边宽度（px）", &params.outlineWidthPx, 0.5f, 4.0f, "%.2f");
    ImGui::SliderFloat("深度 eps(1080p m)", &params.outlineDepthEps, 0.005f, 0.10f, "%.3f");
    ImGui::SliderFloat("法线 epsilon", &params.outlineNormalEps, 0.1f, 1.6f, "%.2f");
    ImGui::SliderFloat("粗判据(m,1080p)", &params.outlineDepthCoarse, 0.10f, 1.20f, "%.2f");
    ImGui::SeparatorText("输入");
    ImGui::SliderFloat("鼠标灵敏度（度/px）", &params.mouseSensitivity, 0.02f, 0.40f, "%.3f");
    ImGui::Checkbox("反转 Y 轴", &params.invertLookY);
    ImGui::SliderFloat("键盘转视角（度/秒）", &params.keyLookSpeed, 40.0f, 300.0f, "%.0f");
    ImGui::Checkbox("VNC 鼠标模式（不锁定指针）", &params.vncMouseMode);
    ImGui::TextDisabled(params.vncMouseMode
                            ? "右键拖拽 / 方向键 / IJKL 转视角；光标不会锁定，也不会持续转"
                            : "点击画面锁定指针（仅本地桌面）；Xvnc/noVNC 下会持续转，勿关");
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
