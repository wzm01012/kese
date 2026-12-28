#include "ui/Ui.h"
#include "ui/UiGlyphs.h"
#include "ui/UiLayout.h"
#include "core/Log.h"
#include "core/Profiler.h"
#include "game/StatIcons.h"
#include "gfx/GLCommon.h"

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>
#include <glm/glm.hpp>

namespace kese {

// 世界坐标 → 屏幕像素（定义见文件下方）：范围圈 / 血条 / 伤害数字共用
bool projectWorld(const Camera& cam, const glm::vec3& point, float screenW, float screenH, ImVec2& out);

namespace {

// GL 纹理 id → ImGui 纹理句柄（0 表示没有图标）
ImTextureID iconTex(unsigned int id) {
    return reinterpret_cast<ImTextureID>(static_cast<intptr_t>(id));
}

bool hasIcon(const std::vector<unsigned int>& icons, int index) {
    return index >= 0 && index < static_cast<int>(icons.size()) && icons[static_cast<size_t>(index)] != 0;
}

// 品质四档（白/紫/金/红）：色值与文字标识统一从 game/Quality.h 取
ImU32 qualityCol(int rarity, int alpha = 255) {
    const QualityStyle& q = qualityStyle(rarity);
    return IM_COL32(q.r, q.g, q.b, alpha);
}

// 品质图标：档位个小方块（颜色 + 图标双重标识，不只靠颜色）
void qualityPips(ImDrawList* dl, const ImVec2& pos, int rarity, float pipW = 5.0f, int alpha = 255) {
    const ImU32 col = qualityCol(rarity, alpha);
    const int n = clampQuality(rarity);
    for (int i = 0; i < n; ++i) {
        const ImVec2 a(pos.x + static_cast<float>(i) * (pipW + 2.0f), pos.y);
        dl->AddRectFilled(a, ImVec2(a.x + pipW, a.y + pipW * 0.62f), col, 1.0f);
    }
}

// V1.10.6：锁图标（纯矢量绘制，不依赖字体字形）。
// 已锁 = 锁梁闭合、锁体实心；未锁 = 锁梁向右上摆开、锁体空心——两态形状 + 颜色都不同。
void drawLockGlyph(ImDrawList* dl, const ImVec2& a, const ImVec2& b, bool locked, ImU32 col, ImU32 cut) {
    const float s = std::min(b.x - a.x, b.y - a.y);
    const ImVec2 c((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
    const float bodyW = s * 0.58f;
    const float bodyH = s * 0.40f;
    const ImVec2 bodyMin(c.x - bodyW * 0.5f, c.y + s * 0.5f - bodyH);
    const ImVec2 bodyMax(c.x + bodyW * 0.5f, c.y + s * 0.5f);
    const float thick = std::max(1.6f, s * 0.085f);
    const float r = s * 0.165f;
    const float legH = s * 0.26f;
    const float pivotX = bodyMin.x + bodyW * 0.28f;
    const float ang = locked ? 0.0f : -0.52f;   // 未锁：锁梁整体外摆
    const float ca = std::cos(ang);
    const float sa = std::sin(ang);
    auto pt = [&](float lx, float ly) {
        return ImVec2(pivotX + lx * ca - ly * sa, bodyMin.y + lx * sa + ly * ca);
    };

    // 锁梁：左腿 → 上半圆 → 右腿（未锁时右腿短一截，悬在锁体之外）
    dl->PathLineTo(pt(0.0f, 0.0f));
    dl->PathLineTo(pt(0.0f, -legH));
    const int kArc = 10;
    for (int i = 1; i <= kArc; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kArc);
        const float rad = 3.14159265f * t;
        dl->PathLineTo(pt(r - r * std::cos(rad), -legH - r * std::sin(rad)));
    }
    dl->PathLineTo(pt(2.0f * r, locked ? 0.0f : -legH + s * 0.10f));
    dl->PathStroke(col, 0, thick);

    if (locked) {
        dl->AddRectFilled(bodyMin, bodyMax, col, s * 0.10f);
        dl->AddCircleFilled(ImVec2(c.x, bodyMin.y + bodyH * 0.42f), s * 0.055f, cut, 10);
        dl->AddRectFilled(ImVec2(c.x - s * 0.022f, bodyMin.y + bodyH * 0.42f),
                          ImVec2(c.x + s * 0.022f, bodyMin.y + bodyH * 0.72f), cut, 1.0f);
    } else {
        dl->AddRect(bodyMin, bodyMax, col, s * 0.10f, 0, thick * 0.85f);
        dl->AddCircleFilled(ImVec2(c.x, bodyMin.y + bodyH * 0.42f), s * 0.05f, col, 10);
    }
}

// 道具 id → passiveItems() 下标（商店卡片用）
int itemIconIndex(const CardDef* def) {
    if (!def) return -1;
    const auto& items = passiveItems();
    for (size_t i = 0; i < items.size(); ++i) {
        if (&items[i] == def) return static_cast<int>(i);
    }
    return -1;
}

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
    // 大字号不做 2× 过采样：ImGui 会按 size×oversample 光栅化，64px×2 = 128px 会把图集撑到上百 MB
    ImFontConfig cfgBig;
    cfgBig.OversampleH = 1;
    cfgBig.OversampleV = 1;
    cfgBig.GlyphRanges = cfg.GlyphRanges;
    if (!fontPath.empty()) {
        ImFont* font = io.Fonts->AddFontFromFileTTF(fontPath.c_str(), 18.0f, &cfg, cfg.GlyphRanges);
        if (!font) {
            logWarn("中文字体加载失败：%s，回退到默认字体", fontPath.c_str());
            io.Fonts->AddFontDefault();
        } else {
            mFontSub = io.Fonts->AddFontFromFileTTF(fontPath.c_str(), 26.0f, &cfgBig, cfgBig.GlyphRanges);
            mFontTitle = io.Fonts->AddFontFromFileTTF(fontPath.c_str(), 64.0f, &cfgBig, cfgBig.GlyphRanges);
            io.Fonts->Build();
            logInfo("UI 字体已加载：%s（%d 档字号：18 / 26 / 64，图集 %dx%d）", fontPath.c_str(),
                    static_cast<int>(io.Fonts->Fonts.Size), io.Fonts->TexWidth, io.Fonts->TexHeight);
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
        } else {
            // 上传完成后释放 CPU 侧像素（三档字号的图集不小，释放后省几十 MB 常驻内存）
            io.Fonts->ClearTexData();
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

    // 操作提示：覆盖层与战斗 HUD 都要画在各自遮罩之上，抽成一个 lambda 共用
    auto drawNotice = [&]() {
        if (game.noticeTimer() > 0.0f && game.noticeText()[0] != '\0') {
            const int alpha = static_cast<int>(240.0f * std::min(1.0f, game.noticeTimer() * 2.0f));
            const ImVec2 nsz = ImGui::CalcTextSize(game.noticeText());
            // V1.10.6：下移到 0.185h——原来 0.14h 会压住第二行的 WASD 操作提示（720p 下重叠 3px + 提示框）
            const float ny = screen.y * 0.185f;
            dl->AddRectFilled(ImVec2(center.x - nsz.x * 0.5f - 16.0f, ny - 9.0f),
                              ImVec2(center.x + nsz.x * 0.5f + 16.0f, ny + nsz.y + 9.0f),
                              IM_COL32(26, 16, 10, static_cast<int>(alpha * 0.78f)), 4.0f);
            dl->AddRect(ImVec2(center.x - nsz.x * 0.5f - 16.0f, ny - 9.0f),
                        ImVec2(center.x + nsz.x * 0.5f + 16.0f, ny + nsz.y + 9.0f),
                        IM_COL32(255, 176, 120, static_cast<int>(alpha * 0.55f)), 4.0f);
            textCentered(dl, ImVec2(center.x, ny + nsz.y * 0.5f), IM_COL32(255, 186, 130, alpha),
                         game.noticeText());
        }
    };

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

    // V1.10.0：通关 / 阵亡 → 只画重新排版的结算面板（不再叠战斗 HUD，修掉文字/卡片重叠）
    const bool runOver = !player.alive || game.victory();
    if (runOver) {
        drawRunOverPanel(game, ctx);
        return;
    }
    // 其余全屏覆盖层（波末结算 / 升级卡 / 商店 / 替换 / 选关）：只画覆盖层本身，
    // 停画底层战斗 HUD（避免武器栏/血条透出来叠字），但覆盖层和操作提示必须照常绘制。
    const bool overlayOpen = game.waveSettling() || game.cardOpen() || game.shopOpen() || game.replaceOpen() ||
                             game.levelSelectOpen() || game.paused();
    if (overlayOpen) {
        drawSettlePanel(game, ctx);
        drawShopPanel(game, params, ctx);
        drawReplacePanel(game, ctx);
        drawCardPanel(game, ctx);
        drawLevelSelectPanel(game, ctx);
        drawPausePanel(game, ctx);   // V1.10.24：ESC 暂停菜单（画在关卡选择之上）
        drawNotice();
        return;
    }
    // 中毒视角：轻微绿色覆盖 + 从底部上升的绿色气泡，画在 HUD 下方保持文字清晰
    if (player.poisonRemaining > 0.0f) {
        const float fade = std::clamp(player.poisonRemaining, 0.0f, 1.0f);
        const int tintAlpha = static_cast<int>((17.0f + 3.0f * std::sin(game.elapsed() * 2.0f)) * fade);
        dl->AddRectFilled(ImVec2(0.0f, 0.0f), screen, IM_COL32(42, 155, 62, tintAlpha));
        auto hash = [](int i, int salt) {
            const float v = std::sin(static_cast<float>(i) * 12.9898f + static_cast<float>(salt) * 78.233f) * 43758.5453f;
            return v - std::floor(v);
        };
        for (int i = 0; i < 20; ++i) {
            const float speed = 0.09f + 0.10f * hash(i, 3);
            const float phase = std::fmod(game.elapsed() * speed + hash(i, 7), 1.0f);
            const float bubbleFade = std::sin(phase * 3.14159265f) * fade;
            const float radius = 7.0f + 23.0f * hash(i, 11);
            const float x = hash(i, 13) * screen.x + std::sin(game.elapsed() * 1.4f + i) * 18.0f;
            const float y = screen.y + radius * 2.0f - phase * (screen.y + radius * 4.0f);
            const ImVec2 c(x, y);
            const int ringAlpha = static_cast<int>((52.0f + 45.0f * hash(i, 17)) * bubbleFade);
            dl->AddCircleFilled(c, radius, IM_COL32(70, 220, 100, static_cast<int>(ringAlpha * 0.12)), 24);
            dl->AddCircle(c, radius, IM_COL32(112, 244, 135, ringAlpha), 24, 1.4f);
            dl->AddCircleFilled(ImVec2(x - radius * 0.30f, y - radius * 0.32f), radius * 0.16f,
                                IM_COL32(210, 255, 215, static_cast<int>(ringAlpha * 0.65)), 12);
        }
    }

    const HudLayout lay = computeHudLayout(screen.x, screen.y);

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
        // V1.7：准心随散布 / 后坐实时张开——移动、连射、开火后坐都有可见反馈
        gap += std::min(12.0f, game.crosshairSpreadDeg() * 3.2f);
        gap += std::min(10.0f, std::fabs(game.weapons().recoilPitch) * 9.0f);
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

    // —— 生命 / 护盾 ——（位置由 computeHudLayout 统一排，武器栏在正下方）
    {
        const ImVec2 pos(lay.healthBar.x, lay.healthBar.y);
        const ImVec2 barSize(lay.healthBar.w, lay.healthBar.h);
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
        if (player.poisonRemaining > 0.0f) {
            std::snprintf(buf, sizeof(buf), "感染 %d 秒 · 每秒 -1%% 最大生命",
                          static_cast<int>(std::ceil(player.poisonRemaining)));
            textWithShadow(dl, ImVec2(pos.x, pos.y - 48.0f), IM_COL32(126, 245, 128, 250), buf);
        } else if (player.toxicExposure > 0.0f) {
            std::snprintf(buf, sizeof(buf), "绿泡积聚 · %.1f 秒后感染", 1.0f - player.toxicExposure);
            textWithShadow(dl, ImVec2(pos.x, pos.y - 48.0f), IM_COL32(184, 228, 105, 240), buf);
        }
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
        // V1.10.6：货币挪到右上角大胶囊（见下方状态组），这里只留武器槽占用
        std::snprintf(buf, sizeof(buf), "武器槽 %d / %d", game.weapons().equipped, kMaxSlots);
        textWithShadow(dl, ImVec2(pos.x + barW - ImGui::CalcTextSize(buf).x, pos.y - 24.0f),
                       IM_COL32(185, 198, 212, 215), buf);
    }

    // —— 波次标题 + 本波信息（V1.10.6：倒计时独立成大胶囊，见右上角状态组）——
    {
        char buf[224];
        if (game.waveEliteCount() > 0) {
            std::snprintf(buf, sizeof(buf), "第 %d / %d 波 · %s · 精英 ×%d", game.roomIndex() + 1, game.roomTotal(),
                          game.roomName(), game.waveEliteCount());
        } else {
            std::snprintf(buf, sizeof(buf), "第 %d / %d 波 · %s", game.roomIndex() + 1, game.roomTotal(),
                          game.roomName());
        }
        textCentered(dl, ImVec2(center.x, 24.0f), IM_COL32(235, 240, 245, 245), buf);

        const float limit = std::max(game.waveTimeLimit(), 1.0f);
        const bool noTime = game.waveNoTimeLimit();
        const int alive = game.enemiesAlive();
        const int limitSec = static_cast<int>(limit);
        if (game.wavePhase() != 0) {
            std::snprintf(buf, sizeof(buf), "波次结束 · 击杀 %d · 经验 +%d · 货币 +%d", game.waveKills(),
                          game.waveXpEarned(), game.waveGoldEarned());
        } else if (game.waveOvertime()) {
            std::snprintf(buf, sizeof(buf), "加时 · 击败精英/首领后结算 · 同屏 %d", alive);
        } else if (noTime && game.pendingLevelUps() > 0) {
            std::snprintf(buf, sizeof(buf), "击杀 %d · 同屏 %d/%d · BOSS 战无时间限制 · 待升级 ×%d", game.waveKills(),
                          alive, game.spawnCap(), game.pendingLevelUps());
        } else if (noTime) {
            std::snprintf(buf, sizeof(buf), "击杀 %d · 同屏 %d/%d · BOSS 战无时间限制 · 击杀 BOSS 通关",
                          game.waveKills(), alive, game.spawnCap());
        } else if (game.pendingLevelUps() > 0) {
            std::snprintf(buf, sizeof(buf), "击杀 %d · 同屏 %d/%d · 限时 %02d:%02d · 待升级 ×%d", game.waveKills(), alive,
                          game.spawnCap(), limitSec / 60, limitSec % 60, game.pendingLevelUps());
        } else {
            std::snprintf(buf, sizeof(buf), "击杀 %d · 同屏 %d/%d · 限时 %02d:%02d", game.waveKills(), alive,
                          game.spawnCap(), limitSec / 60, limitSec % 60);
        }
        textCentered(dl, ImVec2(center.x, 44.0f), IM_COL32(196, 210, 226, 230), buf);
    }

    // —— V1.10.6：右上角醒目状态组（货币数量 / 本波剩余时间）——
    // 大字号 + 深色胶囊 + 金币 / 进度条，贴右上角，不压准心也不和左下道具格打架。
    {
        // 货币
        const ImVec2 ca(lay.currencyPill.x, lay.currencyPill.y);
        const ImVec2 cb(lay.currencyPill.right(), lay.currencyPill.bottom());
        dl->AddRectFilled(ca, cb, IM_COL32(30, 24, 12, 236), 7.0f);
        dl->AddRect(ca, cb, IM_COL32(255, 200, 92, 230), 7.0f, 0, 2.0f);
        const ImVec2 coin(ca.x + 24.0f, (ca.y + cb.y) * 0.5f);
        dl->AddCircleFilled(coin, 12.0f, IM_COL32(255, 202, 92, 250), 22);
        dl->AddCircle(coin, 12.0f, IM_COL32(132, 88, 22, 240), 22, 2.0f);
        dl->AddCircle(coin, 7.0f, IM_COL32(132, 88, 22, 190), 18, 1.6f);
        dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 0.70f, ImVec2(ca.x + 44.0f, ca.y + 3.0f),
                    IM_COL32(214, 178, 112, 235), "货币");
        char gold[32];
        std::snprintf(gold, sizeof(gold), "%d", game.currency());
        dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 1.70f, ImVec2(ca.x + 43.0f, ca.y + 13.0f),
                    IM_COL32(255, 228, 142, 255), gold);

        // 本波剩余时间（V1.10.11：第十波 BOSS 战无时间限制，整块不显示）
        if (game.waveTimeLimit() > 0.0f) {
        const ImVec2 ta(lay.timerPill.x, lay.timerPill.y);
        const ImVec2 tb(lay.timerPill.right(), lay.timerPill.bottom());
        const float left = std::max(game.waveTimeLeft(), 0.0f);
        const bool overtime = game.waveOvertime();
        const bool urgent = left <= 8.0f && !overtime && game.wavePhase() == 0;
        // 最后 8 秒红色呼吸（纯视觉，不影响判定）
        const float pulse = 0.55f + 0.45f * static_cast<float>(std::sin(ImGui::GetTime() * 7.0));
        const int redA = urgent ? static_cast<int>(170.0f + 85.0f * pulse) : 0;
        const ImU32 timerEdge = overtime ? IM_COL32(255, 170, 90, 235)
                                         : (urgent ? IM_COL32(255, 92, 80, redA) : IM_COL32(120, 178, 232, 215));
        const ImU32 timerFill = overtime ? IM_COL32(52, 32, 16, 236)
                                         : (urgent ? IM_COL32(54, 18, 16, 238) : IM_COL32(14, 20, 28, 236));
        dl->AddRectFilled(ta, tb, timerFill, 7.0f);
        dl->AddRect(ta, tb, timerEdge, 7.0f, 0, urgent ? 3.0f : 2.0f);

        const char* label = overtime ? "加时 · 击败首领" : "本波剩余";
        const ImU32 labelCol = overtime ? IM_COL32(255, 196, 130, 240)
                                        : (urgent ? IM_COL32(255, 172, 160, 245) : IM_COL32(160, 196, 228, 235));
        dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 0.68f, ImVec2(ta.x + 10.0f, ta.y + 4.0f), labelCol,
                    label);

        char clock[32];
        const int leftSec = static_cast<int>(std::ceil(left));
        std::snprintf(clock, sizeof(clock), "%02d:%02d", leftSec / 60, leftSec % 60);
        const ImU32 clockCol = overtime ? IM_COL32(255, 178, 96, 255)
                                        : (urgent ? IM_COL32(255, 96, 84, 255) : IM_COL32(238, 246, 252, 255));
        dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 1.95f, ImVec2(ta.x + 11.0f, ta.y + 15.0f), clockCol,
                    clock);

        // 本波进度条（剩余 / 限时）
        const float ratio = std::clamp(left / std::max(game.waveTimeLimit(), 1.0f), 0.0f, 1.0f);
        const ImVec2 pA(ta.x + 10.0f, tb.y - 9.0f);
        const ImVec2 pB(tb.x - 10.0f, tb.y - 5.0f);
        dl->AddRectFilled(pA, pB, IM_COL32(28, 32, 40, 230), 2.0f);
        if (ratio > 0.001f) {
            dl->AddRectFilled(pA, ImVec2(pA.x + (pB.x - pA.x) * ratio, pB.y),
                              overtime ? IM_COL32(255, 170, 90, 240)
                                       : (urgent ? IM_COL32(255, 92, 80, 240) : IM_COL32(120, 205, 245, 235)),
                              2.0f);
        }
        }
    }

    // —— 关卡 / 攻击距离（V1.8：关卡可自选，攻击范围有圈）——
    {
        char buf[192];
        std::snprintf(buf, sizeof(buf), "%s · 攻击距离 %.1f m（圈外不结算）", game.levelName(),
                      static_cast<double>(game.attackRange()));
        textWithShadow(dl, ImVec2(36.0f, 30.0f), IM_COL32(170, 215, 235, 230), buf);
        std::snprintf(buf, sizeof(buf), "M 关卡选择（不需要通关就能换关）");
        textWithShadow(dl, ImVec2(36.0f, 50.0f), IM_COL32(140, 160, 175, 200), buf);
    }

    // —— 当前手动槽：弹药 / 能量 / 冷却 ——
    {
        const WeaponDef def = game.activeWeaponDef();
        const WeaponSlot& slot = game.activeSlot();
        const ImVec2 pos(lay.weaponState.right(), lay.weaponState.bottom());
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
        textWithShadow(dl, ImVec2(pos.x - nameSize.x, pos.y - 50.0f),
                       slot.occupied() ? qualityCol(qualityOfTier(slot.tier), 235)
                                       : IM_COL32(190, 205, 220, 225),
                       title);
        const ImVec2 sz = ImGui::CalcTextSize(state);
        textWithShadow(dl, ImVec2(pos.x - sz.x, pos.y - 26.0f), IM_COL32(235, 240, 245, 240), state);
        drawBar(dl, ImVec2(pos.x - 220.0f, pos.y), ImVec2(220.0f, 12.0f), ratio, fill,
                IM_COL32(20, 22, 26, 200), IM_COL32(120, 128, 140, 200));
    }

    // —— 6 个武器槽（V1.10.0：单排 + 每格武器图标；选中 = 手动，其余自动锁敌）——
    {
        for (int i = 0; i < kMaxSlots; ++i) {
            const LayRect r = lay.slots[i];
            const float x = r.x;
            const float y = r.y;
            const float chipW = r.w;
            const float chipH = r.h;
            const WeaponSlot& slot = game.weapons().slots[i];
            const bool active = (i == game.weapons().selected);
            const ImU32 bg = active ? IM_COL32(30, 48, 62, 232)
                                    : (slot.occupied() ? IM_COL32(14, 16, 20, 185) : IM_COL32(10, 11, 13, 130));
            dl->AddRectFilled(ImVec2(x, y), ImVec2(x + chipW, y + chipH), bg, 3.0f);
            if (active) {
                dl->AddRectFilled(ImVec2(x, y), ImVec2(x + chipW, y + 3.0f), IM_COL32(110, 205, 245, 245), 2.0f);
            }

            // V1.9.0：武器图标（左上角 30×30；没有图标时回退纯文字，和旧版一致）
            const bool hasWeaponIcon = slot.occupied() && hasIcon(mWeaponIcons, slot.weaponId);
            if (hasWeaponIcon) {
                const ImVec2 ia(x + 4.0f, y + 8.0f);
                dl->AddImage(iconTex(mWeaponIcons[static_cast<size_t>(slot.weaponId)]), ia,
                             ImVec2(ia.x + 30.0f, ia.y + 30.0f));
            }
            const float textX = hasWeaponIcon ? (x + 38.0f) : (x + 8.0f);

            char label[64] = {0};
            char sub[48] = {0};
            char compact[24] = {0};
            if (!slot.occupied()) {
                std::snprintf(label, sizeof(label), "空槽");
                std::snprintf(sub, sizeof(sub), "商店");
            } else {
                const WeaponDef wdef = weaponDef(static_cast<WeaponId>(slot.weaponId), params);
                std::snprintf(label, sizeof(label), "%s", wdef.name);
                if (wdef.kind == WeaponKind::Melee) {
                    std::snprintf(compact, sizeof(compact), "近战");
                } else if (wdef.kind == WeaponKind::Beam) {
                    std::snprintf(compact, sizeof(compact), "%d%%",
                                  static_cast<int>(std::ceil(slot.energy / std::max(wdef.energyMax, 1.0f) * 100.0f)));
                } else if (slot.reloading) {
                    std::snprintf(compact, sizeof(compact), "换弹");
                } else {
                    std::snprintf(compact, sizeof(compact), "%d/%d", slot.ammo, wdef.magSize);
                }
                std::snprintf(sub, sizeof(sub), "T%d · %s", slot.tier + 1, compact);
            }
            // V1.10.4：品质四档配色——满阶不再统一金色，T1 白 / T2 紫 / T3 金 / T4 红
            const bool maxTier = slot.occupied() && slot.tier >= kMaxTier - 1;
            const int quality = slot.occupied() ? qualityOfTier(slot.tier) : 1;
            const ImU32 qualityColor = qualityCol(quality, maxTier ? 255 : 240);
            const ImU32 textColor = active ? IM_COL32(238, 246, 252, 255)
                                           : (slot.occupied() ? IM_COL32(160, 172, 186, 225)
                                                              : IM_COL32(108, 114, 124, 200));
            if (hasWeaponIcon) {
                // 图标为主：36×36 武器图标 + 左上角槽位号 + 右侧阶数 / 弹药（参考图的图标槽）
                const ImVec2 ia(x + 7.0f, y + 5.0f);
                dl->AddImage(iconTex(mWeaponIcons[static_cast<size_t>(slot.weaponId)]), ia,
                             ImVec2(ia.x + 36.0f, ia.y + 36.0f));
                char num[8];
                std::snprintf(num, sizeof(num), "%d", i + 1);
                dl->AddRectFilled(ImVec2(x + 2.0f, y + 2.0f), ImVec2(x + 19.0f, y + 17.0f),
                                  IM_COL32(8, 10, 14, 205), 3.0f);
                dl->AddText(ImVec2(x + 6.0f, y + 1.0f), IM_COL32(220, 230, 240, 235), num);
                char tier[16];
                std::snprintf(tier, sizeof(tier), "T%d", slot.tier + 1);
                dl->AddText(ImVec2(x + 47.0f, y + 6.0f), slot.occupied() ? qualityColor : textColor, tier);
                dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 0.72f, ImVec2(x + 47.0f, y + 27.0f),
                            active ? IM_COL32(170, 220, 240, 235) : IM_COL32(132, 144, 158, 210), compact);
                if (slot.occupied()) qualityPips(dl, ImVec2(x + 47.0f, y + 22.0f), quality, 4.0f, 230);
            } else {
                // 没有图标：退回纯文字（与旧版一致，不崩）
                char numbered[64];
                std::snprintf(numbered, sizeof(numbered), "%d %s", i + 1, label);
                dl->AddText(ImVec2(x + 7.0f, y + 6.0f), slot.occupied() ? qualityColor : textColor, numbered);
                dl->AddText(ImVec2(x + 7.0f, y + 25.0f),
                            active ? IM_COL32(170, 220, 240, 230) : IM_COL32(120, 130, 142, 200), sub);
            }
            // 空槽用虚线感的细边表示；有武器时边框 = 品质色
            const ImU32 border = active ? IM_COL32(110, 205, 245, 240)
                                        : (slot.occupied() ? qualityCol(quality, 210) : IM_COL32(96, 104, 118, 120));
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
        const float gridX = lay.itemGrid.x;
        const float bottom = lay.itemGrid.bottom();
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
            // V1.10.4：边 = 品质色，底部 3px 条 = 档位数量的品质印记（颜色 + 图标）
            const int quality = clampQuality(items[i].rarity);
            const ImU32 edge = qualityCol(quality, 240);
            dl->AddRectFilled(ImVec2(x, y), ImVec2(x + cell, y + cell), fill, 3.0f);
            dl->AddRect(ImVec2(x, y), ImVec2(x + cell, y + cell), edge, 3.0f, 0, 1.4f);
            qualityPips(dl, ImVec2(x + 3.0f, y + cell - 7.0f), quality, 4.0f, 245);
            const ImVec2 tsz = ImGui::CalcTextSize(items[i].abbr);
            if (hasIcon(mItemIcons, static_cast<int>(i))) {
                // V1.9.0：道具图标（没有图标时回退文字缩写，保证信息不丢）
                const ImVec2 ia(x + 2.0f, y + 2.0f);
                dl->AddImage(iconTex(mItemIcons[i]), ia, ImVec2(x + cell - 2.0f, y + cell - 2.0f));
            } else {
                dl->AddText(ImVec2(x + (cell - tsz.x) * 0.5f, y + (cell - tsz.y) * 0.5f),
                            IM_COL32(c.x, c.y, c.z, 245), items[i].abbr);
            }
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
        const ImVec2 barPos(lay.dashBar.x, lay.dashBar.y);
        const float ratio = ready ? 1.0f : 1.0f - player.dashCooldown / std::max(params.dashCooldown, 0.01f);
        drawBar(dl, barPos, ImVec2(lay.dashBar.w, lay.dashBar.h), ratio,
                invuln ? IM_COL32(120, 235, 255, 255) : IM_COL32(120, 200, 235, 255),
                IM_COL32(20, 22, 26, 200), IM_COL32(120, 128, 140, 200));
        const ImVec2 sz = ImGui::CalcTextSize(label);
        textWithShadow(dl, ImVec2(center.x - sz.x * 0.5f, lay.dashLabel.y), color, label);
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
                      "WASD 移动 · 左键（手动槽）射击 · 1-6/滚轮 切槽 · Shift 冲刺 · R 换弹 · M 关卡 · Esc 暂停 · F1 参数");
        // V1.10.0：底部改为单排武器栏后，操作提示挪到顶部状态栏下方，避免和武器槽/道具格叠字
        textWithShadow(dl, ImVec2(lay.hint.x, lay.hint.y + lay.hint.h + 4.0f), IM_COL32(170, 180, 190, 190),
                       hint);

        if (game.bannerTimer() > 0.0f) {
            const int alpha = static_cast<int>(245.0f * std::min(1.0f, game.bannerTimer() * 2.0f));
            const ImVec2 bsz = ImGui::CalcTextSize(game.bannerText());
            dl->AddRectFilled(ImVec2(center.x - bsz.x * 0.5f - 16.0f, screen.y * 0.30f - 10.0f),
                              ImVec2(center.x + bsz.x * 0.5f + 16.0f, screen.y * 0.30f + bsz.y + 10.0f),
                              IM_COL32(18, 12, 12, static_cast<int>(alpha * 0.55f)), 4.0f);
            textCentered(dl, ImVec2(center.x, screen.y * 0.30f + bsz.y * 0.5f),
                         IM_COL32(255, 205, 120, alpha), game.bannerText());
        }
        // 注意：操作提示（货币不足 / 武器槽已满等）必须画在覆盖层之后，
        // 否则会被商店/三选一的全屏遮罩盖住（V1.4.5 NEW-1），见 drawCardPanel 之后。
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
    drawRangeRing(game, ctx, screen);
    drawEnemyBars(game, params, ctx, screen);
    drawDamageNumbers(game, screen);
    drawBossBar(game, screen);

    // —— 覆盖层：商店 / 替换确认 / 升级三选一 / 关卡选择（都暂停战斗）——
    drawSettlePanel(game, ctx);
    drawShopPanel(game, params, ctx);
    drawReplacePanel(game, ctx);
    drawCardPanel(game, ctx);
    drawLevelSelectPanel(game, ctx);

    // —— 操作提示（最后画：必须在商店/三选一/替换的全屏遮罩之上，V1.4.5 NEW-1）——
    drawNotice();

    // 阵亡 / 通关面板已在 drawHud 开头提前返回时绘制（drawRunOverPanel）
}

// V1.10.0：通关 / 阵亡结算重排版——单块面板 + 2×2 战果卡 + 单个继续按钮，
// 所有矩形由 computeEndPanelLayout 计算并保证互不重叠（无 GL 环境也能用布局自检覆盖）。
void Ui::drawRunOverPanel(Game& game, const UiContext& ctx) {
    (void)ctx;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    const GameStats& stats = game.stats();
    const bool dead = !game.player().alive;
    const EndPanelLayout l = computeEndPanelLayout(screen.x, screen.y);

    dl->AddRectFilled(ImVec2(0, 0), screen, IM_COL32(6, 8, 12, 208));
    dl->AddRectFilled(ImVec2(l.panel.x, l.panel.y), ImVec2(l.panel.right(), l.panel.bottom()),
                      IM_COL32(17, 20, 26, 245), 8.0f);
    const ImU32 accent = dead ? IM_COL32(235, 92, 80, 255) : IM_COL32(140, 240, 190, 255);
    dl->AddRect(ImVec2(l.panel.x, l.panel.y), ImVec2(l.panel.right(), l.panel.bottom()), accent, 8.0f, 0, 2.0f);
    dl->AddRectFilled(ImVec2(l.panel.x, l.panel.y), ImVec2(l.panel.right(), l.panel.y + 5.0f), accent, 5.0f);

    textCentered(dl, ImVec2(l.title.x + l.title.w * 0.5f, l.title.y + l.title.h * 0.5f), accent,
                 dead ? "你已阵亡" : "通关：熔炉之核已被摧毁");
    char sub[192];
    std::snprintf(sub, sizeof(sub), "到达第 %d / %d 波 · LV %d · 用时 %d 分 %d 秒",
                  game.roomIndex() + 1, game.roomTotal(), game.level(), static_cast<int>(game.runTime()) / 60,
                  static_cast<int>(game.runTime()) % 60);
    textCentered(dl, ImVec2(l.subtitle.x + l.subtitle.w * 0.5f, l.subtitle.y + l.subtitle.h * 0.5f),
                 IM_COL32(200, 212, 226, 235), sub);

    struct StatCard {
        const char* label;
        char value[64];
    };
    StatCard cards[4];
    std::snprintf(cards[0].value, sizeof(cards[0].value), "%d", stats.kills);
    cards[0].label = "击杀";
    std::snprintf(cards[1].value, sizeof(cards[1].value), "%.0f%%", stats.accuracy() * 100.0f);
    cards[1].label = "命中率";
    std::snprintf(cards[2].value, sizeof(cards[2].value), "%d", game.cardsTaken());
    cards[2].label = "强化次数";
    std::snprintf(cards[3].value, sizeof(cards[3].value), "%.0f", stats.damageTaken);
    cards[3].label = "承受伤害";

    for (int i = 0; i < l.statCount; ++i) {
        const LayRect& r = l.stats[i];
        dl->AddRectFilled(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()), IM_COL32(26, 31, 39, 240), 5.0f);
        dl->AddRect(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()), IM_COL32(70, 86, 104, 200), 5.0f);
        dl->AddText(ImVec2(r.x + 14.0f, r.y + 8.0f), IM_COL32(160, 176, 192, 230), cards[i].label);
        dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 1.30f, ImVec2(r.x + 14.0f, r.y + 24.0f),
                    IM_COL32(240, 246, 252, 250), cards[i].value);
    }

    textCentered(dl, ImVec2(l.hint.x + l.hint.w * 0.5f, l.hint.y + l.hint.h * 0.5f),
                 IM_COL32(168, 182, 196, 225), "战果已记录 · 可重新挑战或换关");

    const bool hover = ImGui::IsMouseHoveringRect(ImVec2(l.button.x, l.button.y),
                                                  ImVec2(l.button.right(), l.button.bottom()), false);
    if (hover && ImGui::IsMouseClicked(0)) mRunOverRestart = true;
    dl->AddRectFilled(ImVec2(l.button.x, l.button.y), ImVec2(l.button.right(), l.button.bottom()),
                      hover ? IM_COL32(40, 60, 52, 245) : IM_COL32(24, 36, 31, 235), 5.0f);
    dl->AddRect(ImVec2(l.button.x, l.button.y), ImVec2(l.button.right(), l.button.bottom()),
                IM_COL32(140, 225, 180, 230), 5.0f, 0, hover ? 3.0f : 2.0f);
    const char* label = "重新开始（Enter）";
    const ImVec2 lsz = ImGui::CalcTextSize(label);
    dl->AddText(ImVec2(l.button.x + (l.button.w - lsz.x) * 0.5f, l.button.y + 13.0f),
                IM_COL32(232, 244, 238, 245), label);

    // V1.10.40：返回主界面（放弃本局，回主菜单重新选关）
    const bool altHover = ImGui::IsMouseHoveringRect(ImVec2(l.buttonAlt.x, l.buttonAlt.y),
                                                     ImVec2(l.buttonAlt.right(), l.buttonAlt.bottom()), false);
    if (altHover && ImGui::IsMouseClicked(0)) mRunOverMenu = true;
    dl->AddRectFilled(ImVec2(l.buttonAlt.x, l.buttonAlt.y), ImVec2(l.buttonAlt.right(), l.buttonAlt.bottom()),
                      altHover ? IM_COL32(46, 40, 54, 250) : IM_COL32(26, 23, 33, 240), 5.0f);
    dl->AddRect(ImVec2(l.buttonAlt.x, l.buttonAlt.y), ImVec2(l.buttonAlt.right(), l.buttonAlt.bottom()),
                altHover ? IM_COL32(240, 226, 250, 240) : IM_COL32(96, 88, 112, 225), 5.0f, 0,
                altHover ? 2.5f : 1.5f);
    const char* altLabel = "返回主界面";
    const ImVec2 asz = ImGui::CalcTextSize(altLabel);
    dl->AddText(ImVec2(l.buttonAlt.x + (l.buttonAlt.w - asz.x) * 0.5f, l.buttonAlt.y + 13.0f),
                IM_COL32(226, 218, 238, 245), altLabel);

    textCentered(dl, ImVec2(l.footer.x + l.footer.w * 0.5f, l.footer.y + l.footer.h * 0.5f),
                 IM_COL32(160, 172, 186, 215), "Enter / 空格 重开 · M 选择关卡");
}

void Ui::clearOverlayRequests() {
    mCardChoice = -1;
    mCardReroll = false;
    mShopBuy = -1;
    mShopLock = -1;
    mShopReroll = false;
    mShopContinue = false;
    mSettleContinue = false;
    mRunOverRestart = false;
    mRunOverMenu = false;
    mLevelChoice = -1;
    mReplaceSlot = -1;
    mReplaceCancel = false;
    mPauseAction = -1;
}

// 波次结算（V1.6）：Brotato 波末第一段，展示本波战果，之后才是升级属性 → 商店
void Ui::drawSettlePanel(Game& game, const UiContext& ctx) {
    (void)ctx;
    if (!game.waveSettling()) return;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    dl->AddRectFilled(ImVec2(0, 0), screen, IM_COL32(6, 8, 12, 205));

    const ImVec2 center(screen.x * 0.5f, screen.y * 0.5f);
    // V1.10.0：结算内容收进单块面板，避免文字直接压在场景/血条上
    const EndPanelLayout panel = computeEndPanelLayout(screen.x, screen.y);
    dl->AddRectFilled(ImVec2(panel.panel.x, panel.panel.y), ImVec2(panel.panel.right(), panel.panel.bottom()),
                      IM_COL32(17, 20, 26, 240), 8.0f);
    dl->AddRect(ImVec2(panel.panel.x, panel.panel.y), ImVec2(panel.panel.right(), panel.panel.bottom()),
                IM_COL32(110, 175, 235, 220), 8.0f, 0, 2.0f);
    char title[96];
    std::snprintf(title, sizeof(title), "第 %d / %d 波 · 结算", game.roomIndex() + 1, game.roomTotal());
    textCentered(dl, ImVec2(center.x, center.y - 118.0f), IM_COL32(240, 246, 252, 250), title);
    textCentered(dl, ImVec2(center.x, center.y - 84.0f), IM_COL32(150, 225, 250, 245), game.settleTitle());
    textCentered(dl, ImVec2(center.x, center.y - 52.0f), IM_COL32(200, 214, 228, 235),
                 "波末顺序：结算 → 升级属性（仅人物）→ 商店 → 下一波");

    char line[160];
    std::snprintf(line, sizeof(line), "击杀 %d    经验 +%d    货币 +%d    等级 LV %d", game.waveKills(),
                  game.waveXpEarned(), game.waveGoldEarned(), game.level());
    textCentered(dl, ImVec2(center.x, center.y - 14.0f), IM_COL32(255, 224, 150, 245), line);

    if (game.pendingLevelUps() > 0) {
        std::snprintf(line, sizeof(line), "待升级 ×%d：结算后先选人物属性，再进商店", game.pendingLevelUps());
        textCentered(dl, ImVec2(center.x, center.y + 16.0f), IM_COL32(160, 235, 205, 240), line);
    } else {
        textCentered(dl, ImVec2(center.x, center.y + 16.0f), IM_COL32(170, 184, 198, 225), "本波没有升级，直接进商店");
    }

    // 继续按钮（鼠标可点，键盘 Enter / 空格）
    const float btnW = 260.0f;
    const float btnH = 46.0f;
    const ImVec2 a(center.x - btnW * 0.5f, center.y + 52.0f);
    const ImVec2 b(a.x + btnW, a.y + btnH);
    const bool hover = ImGui::IsMouseHoveringRect(a, b, false);
    if (hover && ImGui::IsMouseClicked(0)) mSettleContinue = true;
    dl->AddRectFilled(a, b, hover ? IM_COL32(40, 48, 62, 245) : IM_COL32(24, 28, 36, 235), 5.0f);
    dl->AddRect(a, b, IM_COL32(150, 205, 245, 225), 5.0f, 0, hover ? 3.0f : 2.0f);
    const char* label = "继续（Enter / 空格）";
    const ImVec2 lsz = ImGui::CalcTextSize(label);
    dl->AddText(ImVec2(a.x + (btnW - lsz.x) * 0.5f, a.y + 13.0f), IM_COL32(232, 242, 250, 245), label);

    char sub[96];
    std::snprintf(sub, sizeof(sub), "%.1f 秒后自动继续", std::max(game.settleTimer(), 0.0f));
    textCentered(dl, ImVec2(center.x, b.y + 24.0f), IM_COL32(168, 180, 194, 210), sub);
}

// V1.8 关卡选择（随时可开，不需要先通关）：列出全部关卡与难度，选中立即以该关起点重开
void Ui::drawLevelSelectPanel(Game& game, const UiContext& ctx) {
    (void)ctx;
    if (!game.levelSelectOpen()) return;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    dl->AddRectFilled(ImVec2(0, 0), screen, IM_COL32(6, 8, 12, 212));

    const auto& levels = levelDefs();
    const int n = static_cast<int>(levels.size());
    const float gap = 22.0f;
    // V1.10.8：关卡增至四关，卡片宽度按屏幕自适应（窄屏也不会挤出画面）
    const float cardW = std::clamp((screen.x - 96.0f - gap * static_cast<float>(std::max(n - 1, 0))) /
                                       static_cast<float>(std::max(n, 1)),
                                   240.0f, 380.0f);
    const float cardH = 198.0f;
    const float totalW = cardW * static_cast<float>(n) + gap * static_cast<float>(std::max(n - 1, 0));
    const float x0 = screen.x * 0.5f - totalW * 0.5f;
    const float y0 = screen.y * 0.5f - cardH * 0.5f + 16.0f;

    textCentered(dl, ImVec2(screen.x * 0.5f, y0 - 58.0f), IM_COL32(240, 246, 252, 250),
                 game.startupSelect() ? "kese · 选择关卡开始" : "关卡选择");
    textCentered(dl, ImVec2(screen.x * 0.5f, y0 - 32.0f), IM_COL32(178, 194, 210, 235),
                 game.startupSelect() ? "四关任选（第一关简单 → 第四关极限）· 不需要先通关 · 进游戏后按 M 可随时切换"
                                      : "随时可切换 · 不需要先通关 · 选中立即以该关起点重开本局");

    for (int i = 0; i < n; ++i) {
        const LevelDef& lv = levels[static_cast<size_t>(i)];
        const ImVec2 a(x0 + static_cast<float>(i) * (cardW + gap), y0);
        const ImVec2 b(a.x + cardW, a.y + cardH);
        const bool current = (i == game.levelIndex());
        const bool hover = ImGui::IsMouseHoveringRect(a, b, false);
        if (hover && ImGui::IsMouseClicked(0)) mLevelChoice = i;

        const ImU32 accent = current ? IM_COL32(150, 235, 205, 255) : IM_COL32(110, 175, 235, 255);
        dl->AddRectFilled(a, b, hover ? IM_COL32(30, 38, 48, 248) : IM_COL32(18, 21, 26, 242), 6.0f);
        dl->AddRect(a, b, hover ? IM_COL32(255, 255, 255, 235) : accent, 6.0f, 0, hover ? 3.0f : 2.0f);
        dl->AddRectFilled(ImVec2(a.x, a.y), ImVec2(b.x, a.y + 5.0f), accent, 4.0f);

        char head[64];
        std::snprintf(head, sizeof(head), "按 %d%s", i + 1, current ? " · 当前关卡" : "");
        dl->AddText(ImVec2(a.x + 16.0f, a.y + 16.0f), accent, head);
        // V1.10.8：难度角标（章名之外，难度一眼可见）
        const std::string diff = (lv.difficulty != nullptr && lv.difficulty[0] != '\0') ? lv.difficulty : "标准";
        const ImU32 diffCol = (diff == "简单")   ? IM_COL32(112, 205, 144, 255)
                              : (diff == "高压") ? IM_COL32(240, 176, 110, 255)
                              : (diff == "极限") ? IM_COL32(240, 120, 110, 255)
                                                 : IM_COL32(126, 178, 236, 255);
        char chip[32];
        std::snprintf(chip, sizeof(chip), "%s难度", diff.c_str());
        const ImVec2 chipSize = ImGui::CalcTextSize(chip);
        const ImVec2 chipA(b.x - 16.0f - chipSize.x - 14.0f, a.y + 12.0f);
        const ImVec2 chipB(b.x - 16.0f, a.y + 34.0f);
        dl->AddRectFilled(chipA, chipB, diffCol, 4.0f);
        dl->AddText(ImVec2(chipA.x + 7.0f, chipA.y + 2.0f), IM_COL32(16, 20, 24, 245), chip);

        dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 1.10f, ImVec2(a.x + 16.0f, a.y + 42.0f),
                    IM_COL32(240, 246, 252, 250), lv.name, nullptr, cardW - 32.0f);
        dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 0.88f, ImVec2(a.x + 16.0f, a.y + 82.0f),
                    IM_COL32(196, 208, 222, 235), lv.tagline, nullptr, cardW - 32.0f);

        // 关卡缩略配色条：一眼区分「街区砖楼 / 暗色实验室 / 暖阳庭院 / 绿褐沼泽」
        const bool city = (lv.theme == LevelTheme::City);
        const bool sunny = (lv.theme == LevelTheme::Courtyard);
        const bool marsh = (lv.theme == LevelTheme::Marsh);
        const ImU32 barA = city    ? IM_COL32(212, 156, 118, 255)
                           : sunny ? IM_COL32(226, 196, 128, 255)
                           : marsh ? IM_COL32(120, 142, 88, 255)
                                   : IM_COL32(96, 74, 132, 255);
        const ImU32 barB = city    ? IM_COL32(116, 172, 214, 255)
                           : sunny ? IM_COL32(122, 168, 92, 255)
                           : marsh ? IM_COL32(74, 104, 82, 255)
                                   : IM_COL32(196, 96, 150, 255);
        dl->AddRectFilled(ImVec2(a.x + 16.0f, a.y + 168.0f), ImVec2(a.x + cardW * 0.5f - 2.0f, a.y + 180.0f),
                          barA, 2.0f);
        dl->AddRectFilled(ImVec2(a.x + cardW * 0.5f + 2.0f, a.y + 168.0f), ImVec2(b.x - 16.0f, a.y + 180.0f),
                          barB, 2.0f);

        char line[160];
        std::snprintf(line, sizeof(line), "敌人生命 ×%.2f · 伤害 ×%.2f · 刷怪 ×%.2f", static_cast<double>(lv.hpMul),
                      static_cast<double>(lv.dmgMul), static_cast<double>(lv.budgetMul));
        dl->AddText(ImVec2(a.x + 16.0f, a.y + 126.0f),
                    (lv.hpMul > 1.001f || lv.dmgMul > 1.001f) ? IM_COL32(240, 176, 130, 240)
                                                             : IM_COL32(150, 205, 170, 235),
                    line);
        std::snprintf(line, sizeof(line), "起始 LV %d · 额外货币 +%d · 10 波", lv.startLevel, lv.startGoldBonus);
        dl->AddText(ImVec2(a.x + 16.0f, a.y + 147.0f), IM_COL32(170, 190, 208, 225), line);
    }

    char hint[96];
    std::snprintf(hint, sizeof(hint), game.startupSelect() ? "按 1 – %d 或点击开始游戏" : "按 1 – %d 或点击选择 · Esc / M 取消", n);
    textCentered(dl, ImVec2(screen.x * 0.5f, y0 + cardH + 34.0f), IM_COL32(168, 180, 194, 215), hint);

    // V1.10.23：CC-BY 3.0 的署名义务——「Big arm / 巨臂」（第三/四关精英本体）作者 Quaternius。
    // 直接挂在关卡选择（= 关于 / 致谢）面板底部：开局即见，游戏中按 M 也能随时查看。
    textCentered(dl, ImVec2(screen.x * 0.5f, y0 + cardH + 60.0f), IM_COL32(222, 210, 176, 232),
                 "素材许可：Quaternius（CC0 1.0）· 「Big arm 巨臂」by Quaternius — CC-BY 3.0");
    textCentered(dl, ImVec2(screen.x * 0.5f, y0 + cardH + 80.0f), IM_COL32(150, 162, 176, 210),
                 "模型来源 poly.pizza · 完整素材清单与许可原文见 docs/ASSETS.md");
}

// V1.10.24：ESC 暂停菜单 —— 继续 / 结束本批次 / 关卡选择
// 「结束本批次」清掉本波剩余怪（场上存活 + 未刷出的批次 + 待登场首领），本波立即结束进入波末结算。
void Ui::drawPausePanel(Game& game, const UiContext& ctx) {
    (void)ctx;
    if (!game.paused()) return;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    dl->AddRectFilled(ImVec2(0.0f, 0.0f), screen, IM_COL32(6, 8, 12, 196));

    const float w = 480.0f;
    const float h = 404.0f;
    const ImVec2 a(screen.x * 0.5f - w * 0.5f, screen.y * 0.5f - h * 0.5f);
    const ImVec2 b(a.x + w, a.y + h);
    dl->AddRectFilled(a, b, IM_COL32(18, 21, 26, 248), 8.0f);
    dl->AddRect(a, b, IM_COL32(110, 175, 235, 250), 8.0f, 0, 2.0f);
    dl->AddRectFilled(ImVec2(a.x, a.y), ImVec2(b.x, a.y + 6.0f), IM_COL32(150, 235, 205, 255), 4.0f);

    textCentered(dl, ImVec2(screen.x * 0.5f, a.y + 34.0f), IM_COL32(240, 246, 252, 250), "暂停");
    char sub[160];
    std::snprintf(sub, sizeof(sub), "第 %d/%d 波 · 剩余敌人 %d（待刷 %d）· 倒计时 %.0f s", game.roomIndex() + 1,
                  game.roomTotal(), game.enemiesAlive(), game.spawnRemaining(),
                  static_cast<double>(std::max(game.waveTimeLeft(), 0.0f)));
    textCentered(dl, ImVec2(screen.x * 0.5f, a.y + 66.0f), IM_COL32(178, 194, 210, 235), sub);

    struct Button {
        const char* label;
        int action;
        ImU32 fill;
        ImU32 text;
    };
    const Button buttons[4] = {
        {"继续游戏（Esc）", 0, IM_COL32(58, 74, 92, 245), IM_COL32(240, 246, 252, 250)},
        {"结束本批次（清空本波剩余怪）", 1, IM_COL32(96, 62, 40, 245), IM_COL32(255, 222, 178, 250)},
        {"关卡选择（M）", 2, IM_COL32(34, 44, 56, 245), IM_COL32(206, 220, 236, 245)},
        {"返回主界面（放弃本局）", 3, IM_COL32(40, 34, 44, 245), IM_COL32(226, 214, 236, 245)},
    };
    float y = a.y + 92.0f;
    for (const Button& btn : buttons) {
        const ImVec2 p0(a.x + 34.0f, y);
        const ImVec2 p1(b.x - 34.0f, y + 52.0f);
        const bool hover = ImGui::IsMouseHoveringRect(p0, p1, false);
        if (hover && ImGui::IsMouseClicked(0)) mPauseAction = btn.action;
        dl->AddRectFilled(p0, p1, btn.fill, 6.0f);
        dl->AddRect(p0, p1, hover ? IM_COL32(255, 255, 255, 235) : IM_COL32(96, 110, 126, 200), 6.0f, 0,
                    hover ? 3.0f : 1.5f);
        textCentered(dl, ImVec2(screen.x * 0.5f, y + 15.0f), btn.text, btn.label);
        y += 62.0f;
    }

    textCentered(dl, ImVec2(screen.x * 0.5f, b.y - 42.0f), IM_COL32(214, 196, 160, 225),
                 "结束本批次：不给击杀 / 经验 / 材料，直接进入波末结算（最终首领波＝直接通关结算）");
    textCentered(dl, ImVec2(screen.x * 0.5f, b.y - 22.0f), IM_COL32(150, 162, 176, 210),
                 "暂停期间倒计时与刷怪全部冻结 · 点击按钮或按 Esc 继续");
}

// V1.8 攻击范围圈（HUD）：把脚下的世界空间圆环投影成屏幕折线，随道具/属性实时变大
void Ui::drawRangeRing(Game& game, const UiContext& ctx, const ImVec2& screen) {
    (void)ctx;
    if (!game.player().alive || game.levelSelectOpen() || game.cardOpen() || game.shopOpen()) return;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    Camera cam = game.camera();
    cam.aspect = screen.x / std::max(screen.y, 1.0f);

    const float radius = game.attackRange();
    const glm::vec3 center = game.player().pos;
    const int seg = 72;
    const ImU32 color = IM_COL32(110, 225, 250, 120);
    ImVec2 prev(0.0f, 0.0f);
    bool prevOk = false;
    for (int i = 0; i <= seg; ++i) {
        const float a = 6.2831853f * static_cast<float>(i) / static_cast<float>(seg);
        const glm::vec3 p(center.x + std::cos(a) * radius, 0.03f, center.z + std::sin(a) * radius);
        ImVec2 s;
        if (!projectWorld(cam, p, screen.x, screen.y, s)) {
            prevOk = false;
            continue;
        }
        if (prevOk) dl->AddLine(prev, s, color, 2.0f);
        prev = s;
        prevOk = true;
    }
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

    // 标题拆两行：小窗口（1024 宽）下单行长标题会顶出屏幕
    char title[192];
    std::snprintf(title, sizeof(title), "补给站 · 货币 %d · 武器槽 %d/%d · 已锁 %d/4", game.currency(),
                  game.weapons().equipped, kMaxSlots, game.shopLockedCount());
    textCentered(dl, ImVec2(x0 + totalW * 0.5f, y0 - 56.0f), IM_COL32(240, 246, 252, 250), title);
    {
        char sub[192];
        std::snprintf(sub, sizeof(sub), "1-4 购买 · 点卡片右下角锁图标保留到后续回合 · R 刷新（%d）· 空格 继续",
                      game.shopRerollPrice());
        textCentered(dl, ImVec2(x0 + totalW * 0.5f, y0 - 34.0f), IM_COL32(186, 200, 216, 235), sub);
    }

    const ShopItem* items = game.shopItems();
    for (int i = 0; i < n; ++i) {
        const ShopItem& it = items[i];
        const ImVec2 a(x0 + static_cast<float>(i) * (cardW + gap), y0);
        const ImVec2 b(a.x + cardW, a.y + cardH);

        ImU32 accent = IM_COL32(110, 175, 235, 255);
        const char* kindName = "道具";
        if (it.kind == ShopItemKind::Weapon) {
            kindName = "武器";
        } else if (it.kind == ShopItemKind::Mech) {
            kindName = "机制";
        } else if (it.kind == ShopItemKind::Supply) {
            kindName = "消耗";
        }
        // V1.10.4：卡片外框 / 顶部条 / 品质文字统一用品质色（白/紫/金/红）
        const int quality = clampQuality(it.rarity);
        accent = qualityCol(quality, 255);

        const bool affordable = game.currency() >= it.price;
        const bool canBuy = affordable;

        // V1.10.6：右下角锁定按钮（锁图标）；点按钮 = 锁定 / 解锁，点卡片其余区域 = 购买
        const ImVec2 lockB(b.x - 10.0f, b.y - 10.0f);
        const ImVec2 lockA(lockB.x - 34.0f, lockB.y - 34.0f);
        const bool overCard = !it.sold && ImGui::IsMouseHoveringRect(a, b, false);
        const bool overLock = overCard && ImGui::IsMouseHoveringRect(lockA, lockB, false);
        const bool hovered = overCard && canBuy && !overLock;
        if (overLock && ImGui::IsMouseClicked(0)) {
            mShopLock = i;
        } else if (overCard && ImGui::IsMouseClicked(0)) {
            // 武器满槽时仍可买：购买后弹「替换确认」（1 出售旧枪 / 2 不出售 / 0 取消并退款）
            if (!affordable) game.setNotice("货币不足：先清理场上的核心再买");
            else mShopBuy = i;
        }

        dl->AddRectFilled(a, b, it.sold ? IM_COL32(16, 18, 20, 220)
                                        : (hovered ? IM_COL32(32, 38, 48, 248) : IM_COL32(20, 23, 28, 240)),
                          6.0f);
        dl->AddRect(a, b, it.sold ? IM_COL32(70, 74, 80, 180) : accent,
                    6.0f, 0, hovered ? 3.0f : 2.0f);
        if (!it.sold) dl->AddRectFilled(ImVec2(a.x, a.y), ImVec2(b.x, a.y + 5.0f), accent, 4.0f);
        // 锁定态：额外一圈琥珀内描边（品质色仍保留在外框 + 顶部条上，信息不丢）
        if (it.locked) {
            dl->AddRect(ImVec2(a.x + 4.0f, a.y + 4.0f), ImVec2(b.x - 4.0f, b.y - 4.0f),
                        IM_COL32(255, 196, 96, 200), 4.0f, 0, 1.6f);
        }

        // V1.9.0：卡片右上角资产图标（武器 / 道具；没有图标时只显示文字）
        bool hasAssetIcon = false;
        {
            unsigned int tex = 0;
            if (it.kind == ShopItemKind::Weapon && hasIcon(mWeaponIcons, it.weaponId)) {
                tex = mWeaponIcons[static_cast<size_t>(it.weaponId)];
            } else if (it.kind == ShopItemKind::Item) {
                const int ii = itemIconIndex(it.def);
                if (hasIcon(mItemIcons, ii)) tex = mItemIcons[static_cast<size_t>(ii)];
            }
            if (tex != 0) {
                const ImVec2 ia(b.x - 56.0f, a.y + 13.0f);
                dl->AddImage(iconTex(tex), ia, ImVec2(ia.x + 42.0f, ia.y + 42.0f));
                hasAssetIcon = true;
            }
        }
        const float textW = hasAssetIcon ? (cardW - 76.0f) : (cardW - 28.0f);

        char head[80];
        std::snprintf(head, sizeof(head), "%s · %s", kindName, qualityStyle(quality).name);
        dl->AddText(ImVec2(a.x + 14.0f, a.y + 16.0f), it.sold ? IM_COL32(110, 114, 120, 220) : accent, head);
        // 品质图标：档位个方块（颜色 + 图标，不只靠颜色）
        qualityPips(dl, ImVec2(a.x + 14.0f, a.y + 33.0f), quality, 7.0f, it.sold ? 120 : 235);
        // 道具分类仍以文字标出（外框已经让给品质色）
        if (it.kind == ShopItemKind::Item && it.def) {
            const glm::ivec3 cc = itemCategoryColor(it.def->cat);
            dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 0.78f, ImVec2(a.x + 14.0f + 9.0f * 4.0f + 8.0f, a.y + 31.0f),
                        IM_COL32(cc.x, cc.y, cc.z, 220), itemCategoryName(it.def->cat));
        }
        dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 1.04f, ImVec2(a.x + 14.0f, a.y + 44.0f),
                    it.sold ? IM_COL32(120, 124, 130, 220) : IM_COL32(240, 246, 252, 250), it.name.c_str(),
                    nullptr, textW);
        dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 0.88f, ImVec2(a.x + 14.0f, a.y + 84.0f),
                    IM_COL32(196, 208, 222, 235), it.desc.c_str(), nullptr, cardW - 28.0f);

        char price[64];
        if (it.sold) {
            std::snprintf(price, sizeof(price), "已售罄");
        } else {
            std::snprintf(price, sizeof(price), "%d 货币", it.price);
        }
        const ImU32 priceColor = it.sold ? IM_COL32(120, 124, 130, 220)
                                         : (affordable ? IM_COL32(255, 214, 120, 245)
                                                       : IM_COL32(230, 110, 100, 235));
        dl->AddText(ImVec2(a.x + 14.0f, b.y - 34.0f), priceColor, price);

        char key[16];
        std::snprintf(key, sizeof(key), "[%d]", i + 1);
        // 快捷键号挪到价格右边（右下角让给锁定按钮）
        const float keyX = a.x + 14.0f + ImGui::CalcTextSize(price).x + 10.0f;
        dl->AddText(ImVec2(keyX, b.y - 34.0f), IM_COL32(160, 172, 186, 220), key);

        // 锁定按钮（未锁 = 深底 + 灰色开锁图标；已锁 = 琥珀底 + 实心闭锁图标 + 「已锁定」标签）
        const bool lockInteractive = !it.sold;
        const bool lockHover = lockInteractive && overLock;
        if (lockInteractive) {
            dl->AddRectFilled(lockA, lockB,
                              it.locked ? (lockHover ? IM_COL32(92, 66, 20, 250) : IM_COL32(72, 52, 18, 240))
                                        : (lockHover ? IM_COL32(44, 50, 60, 250) : IM_COL32(26, 30, 36, 235)),
                              4.0f);
            dl->AddRect(lockA, lockB,
                        it.locked ? IM_COL32(255, 196, 96, 255)
                                  : (lockHover ? IM_COL32(150, 200, 240, 230) : IM_COL32(104, 114, 128, 190)),
                        4.0f, 0, it.locked ? 2.0f : 1.4f);
            drawLockGlyph(dl, ImVec2(lockA.x + 7.0f, lockA.y + 6.0f), ImVec2(lockB.x - 7.0f, lockB.y - 7.0f),
                          it.locked, it.locked ? IM_COL32(255, 214, 140, 255) : IM_COL32(176, 188, 202, 235),
                          IM_COL32(72, 52, 18, 255));
        } else {
            dl->AddRect(lockA, lockB, IM_COL32(64, 68, 74, 150), 4.0f, 0, 1.2f);
            drawLockGlyph(dl, ImVec2(lockA.x + 7.0f, lockA.y + 6.0f), ImVec2(lockB.x - 7.0f, lockB.y - 7.0f),
                          false, IM_COL32(90, 94, 100, 170), IM_COL32(16, 18, 20, 255));
        }

        // 锁状态文字：贴在按钮上方（悬停时换成操作提示）
        {
            const char* tag = it.sold ? "已售罄"
                                      : (it.locked ? (lockHover ? "点此解锁" : "已锁定 · 保留")
                                                   : (lockHover ? "点此锁定" : ""));
            if (tag[0] != '\0') {
                const ImVec2 tsz = ImGui::CalcTextSize(tag);
                const ImU32 col = it.sold ? IM_COL32(130, 134, 140, 200)
                                          : (it.locked ? IM_COL32(255, 206, 120, 240) : IM_COL32(170, 200, 225, 235));
                dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 0.82f,
                            ImVec2(lockB.x - tsz.x * 0.82f, lockA.y - 16.0f), col, tag);
            }
        }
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
                 "锁定的商品跨回合留在货架上（价格冻结、最多 4 件），买走或再点锁图标即释放；清房后的补给站每房只开一次");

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
        StatIconId icon = StatIconId::Slot;
    };
    std::vector<Row> primary;
    std::vector<Row> secondary;

    auto toneOf = [](float v, float baseV) {
        if (v > baseV + 1.0e-4f) return 1;
        if (v < baseV - 1.0e-4f) return -1;
        return 0;
    };
    auto add = [](std::vector<Row>& out, const char* name, const char* value, const char* delta, int tone,
                  StatIconId icon) {
        Row r;
        r.name = name;
        std::snprintf(r.value, sizeof(r.value), "%s", value);
        std::snprintf(r.delta, sizeof(r.delta), "%s", delta);
        r.tone = tone;
        r.icon = icon;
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
    add(primary, "等级", v, "", 0, StatIconId::Slot);
    std::snprintf(v, sizeof(v), "%.0f / %.0f", game.xp(), game.xpNeed());
    add(primary, "经验", v, "", 0, StatIconId::Xp);
    std::snprintf(v, sizeof(v), "%.0f", game.player().maxHp);
    deltaText(d, sizeof(d), game.player().maxHp - params.playerMaxHp, "");
    add(primary, "最大生命", v, d, toneOf(game.player().maxHp, params.playerMaxHp), StatIconId::Vitality);
    std::snprintf(v, sizeof(v), "%+.0f%%", static_cast<double>(m.dmgAdd * 100.0f));
    add(primary, "伤害加成", v, "", toneOf(m.dmgAdd, 0.0f), StatIconId::Damage);
    std::snprintf(v, sizeof(v), "%+.0f%%", static_cast<double>(m.rateAdd * 100.0f));
    add(primary, "攻速加成", v, "", toneOf(m.rateAdd, 0.0f), StatIconId::Rate);
    std::snprintf(v, sizeof(v), "%.0f%%", static_cast<double>(m.critAdd * 100.0f));
    deltaPct(d, sizeof(d), m.critAdd - base.critAdd);
    add(primary, "暴击率", v, d, toneOf(m.critAdd, base.critAdd), StatIconId::Crit);
    std::snprintf(v, sizeof(v), "%.0f%%", static_cast<double>(m.critMul * 100.0f));
    add(primary, "暴击伤害", v, "", toneOf(m.critMul, base.critMul), StatIconId::CritMul);
    std::snprintf(v, sizeof(v), "%.0f%%", static_cast<double>(m.dmgReduce * 100.0f));
    add(primary, "护甲（减伤）", v, "", toneOf(m.dmgReduce, 0.0f), StatIconId::Armor);

    // —— 次要 ——
    std::snprintf(v, sizeof(v), "%.1f m", static_cast<double>(game.attackRange()));
    deltaText(d, sizeof(d), m.attackRangeAdd, "m");
    add(secondary, "攻击距离", v, d, toneOf(m.attackRangeAdd, 0.0f), StatIconId::Range);
    std::snprintf(v, sizeof(v), "+%.2fs", static_cast<double>(m.windowAdd));
    add(secondary, "闪避窗口", v, "", toneOf(m.windowAdd, 0.0f), StatIconId::Dodge);
    std::snprintf(v, sizeof(v), "%.1f m", static_cast<double>(game.pickupMagnetRadius()));
    deltaText(d, sizeof(d), m.pickupRangeAdd, "m");
    add(secondary, "拾取范围", v, d, toneOf(game.pickupMagnetRadius(), magnetBase), StatIconId::Magnet);
    std::snprintf(v, sizeof(v), "%.0f%%", static_cast<double>(m.xpMul() * 100.0f));
    deltaPct(d, sizeof(d), m.xpAdd);
    add(secondary, "经验获取", v, d, toneOf(m.xpAdd, 0.0f), StatIconId::Xp);
    std::snprintf(v, sizeof(v), "%.0f%%", static_cast<double>(m.currencyMul() * 100.0f));
    deltaPct(d, sizeof(d), m.currencyAdd);
    add(secondary, "货币获取", v, d, toneOf(m.currencyAdd, 0.0f), StatIconId::Gold);
    std::snprintf(v, sizeof(v), "%+.0f%%", static_cast<double>(m.areaAdd * 100.0f));
    add(secondary, "群战伤害", v, "", toneOf(m.areaAdd, 0.0f), StatIconId::Area);
    std::snprintf(v, sizeof(v), "%+.0f%%", static_cast<double>(m.eliteAdd * 100.0f));
    add(secondary, "精英/首领伤害", v, "", toneOf(m.eliteAdd, 0.0f), StatIconId::Elite);
    std::snprintf(v, sizeof(v), "%+.0f%%", static_cast<double>(m.accuracyAdd * 100.0f));
    add(secondary, "命中精度", v, "", toneOf(m.accuracyAdd, 0.0f), StatIconId::Accuracy);
    std::snprintf(v, sizeof(v), "%.0f", m.shieldMax);
    add(secondary, "每房护盾", v, "", toneOf(m.shieldMax, 0.0f), StatIconId::Barrier);
    std::snprintf(v, sizeof(v), "%.0f%%", static_cast<double>(m.shopDiscount * 100.0f));
    add(secondary, "商品折扣", v, "", toneOf(m.shopDiscount, 0.0f), StatIconId::Discount);
    std::snprintf(v, sizeof(v), "%.0f%%", static_cast<double>(m.rerollDiscount * 100.0f));
    add(secondary, "刷新折扣", v, "", toneOf(m.rerollDiscount, 0.0f), StatIconId::Discount);
    std::snprintf(v, sizeof(v), "%.1f m/s", static_cast<double>(params.moveSpeed));
    add(secondary, "移动速度", v, "", 0, StatIconId::Speed);
    std::snprintf(v, sizeof(v), "%d", game.currency());
    add(secondary, "当前货币", v, "", 0, StatIconId::Gold);
    std::snprintf(v, sizeof(v), "%d / %d", game.weapons().equipped, game.unlockedSlots());
    add(secondary, "已装备槽", v, "", 0, StatIconId::Slot);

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
        // V1.10.0：每行前面配身体部位 / 属性图标（缺图标时退回无图标布局，不崩）
        float nameX = a.x + pad;
        if (hasIcon(mStatIcons, static_cast<int>(r.icon))) {
            const ImVec2 ia(a.x + pad, y + 3.0f);
            dl->AddImage(iconTex(mStatIcons[static_cast<size_t>(r.icon)]), ia, ImVec2(ia.x + 18.0f, ia.y + 18.0f));
            nameX += 24.0f;
        }
        dl->AddText(ImVec2(nameX, y + 3.0f), IM_COL32(196, 208, 222, 235), r.name);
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
        if (!showsHealthBar(e.type)) continue;     // V1.5：普通小怪不显示血条
        if (barsDrawn >= barBudget) break;
        const float dist = glm::length(e.pos - cam.position);
        if (dist > 25.0f) continue;

        ++barsDrawn;

        ImVec2 head;
        if (!projectWorld(cam, e.pos + glm::vec3(0.0f, 2.02f * e.scale, 0.0f), screen.x, screen.y, head)) continue;

        const float w = std::clamp(1200.0f / std::max(dist, 1.0f), 22.0f, 140.0f) * e.scale;
        const float h = 5.0f;
        const float alpha = 1.0f;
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
        // 精英：金色描边 + 名字
        dl->AddRect(ImVec2(a0.x - 2.0f, a0.y - 2.0f), ImVec2(a1.x + 2.0f, a1.y + 2.0f),
                    IM_COL32(240, 200, 110, static_cast<int>(235 * alpha)), 2.0f, 0, 1.4f);
        const char* name = "守卫者";
        const ImVec2 nsz = ImGui::CalcTextSize(name);
        textWithShadow(dl, ImVec2(head.x - nsz.x * 0.5f, a0.y - 22.0f),
                       IM_COL32(250, 224, 150, static_cast<int>(240 * alpha)), name);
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
    std::snprintf(label, sizeof(label), "%s · 阶段 %d/3 · %.0f%%",
                  game.roomIsBoss() ? game.bossDisplayName() : "层末首领", bossStage,
                  static_cast<double>(ratio * 100.0f));
    const ImVec2 sz = ImGui::CalcTextSize(label);
    textWithShadow(dl, ImVec2(screen.x * 0.5f - sz.x * 0.5f, y0 - 24.0f), IM_COL32(250, 220, 180, 240), label);
}

// 满槽替换确认（V1.5）：替换被选中的武器时，可以选择出售被替换掉的那把武器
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
    std::snprintf(title, sizeof(title), "武器槽已满：用 %s T%d 替换槽位 %d 的 %s？", incoming.name, incomingTier + 1,
                  slot + 1, outgoing.name);
    textCentered(dl, ImVec2(screen.x * 0.5f, screen.y * 0.5f - 132.0f), IM_COL32(240, 246, 252, 250), title);

    char line[224];
    std::snprintf(line, sizeof(line), "被替换：%s T%d · 出售可返还 %d 货币（按阶数 30/60/90%%）", outgoing.name,
                  slotTier + 1, game.pendingRefund());
    textCentered(dl, ImVec2(screen.x * 0.5f, screen.y * 0.5f - 100.0f), IM_COL32(255, 214, 120, 240), line);
    textCentered(dl, ImVec2(screen.x * 0.5f, screen.y * 0.5f - 72.0f), IM_COL32(180, 192, 206, 225),
                 "1 替换并出售被替换武器 · 2 直接替换（不出售）· 0 / Esc 取消");

    const float btnW = 190.0f;
    const float btnH = 46.0f;
    const float top = screen.y * 0.5f - 20.0f;
    struct Btn {
        const char* text;
        int choice;
        ImU32 fill;
        ImU32 hover;
        ImU32 border;
    };
    const Btn btns[3] = {
        {"替换并出售  1", 1, IM_COL32(26, 38, 24, 235), IM_COL32(46, 66, 40, 248), IM_COL32(150, 225, 160, 235)},
        {"直接替换  2", 2, IM_COL32(24, 30, 42, 235), IM_COL32(36, 46, 62, 248), IM_COL32(140, 190, 240, 235)},
        {"取消  0", 0, IM_COL32(34, 22, 22, 235), IM_COL32(52, 34, 34, 248), IM_COL32(226, 140, 120, 230)},
    };
    const float gap = 12.0f;
    const float totalW = btnW * 3.0f + gap * 2.0f;
    const float x0 = screen.x * 0.5f - totalW * 0.5f;
    for (int i = 0; i < 3; ++i) {
        const ImVec2 a(x0 + static_cast<float>(i) * (btnW + gap), top);
        const ImVec2 b(a.x + btnW, a.y + btnH);
        const bool hover = ImGui::IsMouseHoveringRect(a, b, false);
        if (hover && ImGui::IsMouseClicked(0)) mReplaceSlot = btns[i].choice;
        dl->AddRectFilled(a, b, hover ? btns[i].hover : btns[i].fill, 5.0f);
        dl->AddRect(a, b, btns[i].border, 5.0f, 0, hover ? 3.0f : 2.0f);
        const ImVec2 sz = ImGui::CalcTextSize(btns[i].text);
        dl->AddText(ImVec2(a.x + (btnW - sz.x) * 0.5f, a.y + 13.0f), IM_COL32(238, 244, 250, 245), btns[i].text);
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

    const CardPanelLayout lay = computeCardPanelLayout(screen.x, screen.y, n);
    const float cardW = lay.cards[0].w;
    const float cardH = lay.cards[0].h;

    char title[160];
    std::snprintf(title, sizeof(title), "升级！LV %d · 货币 %d · 选择一项人物属性强化（1 / 2 / 3 或点击）",
                  game.level(), game.currency());
    textCentered(dl, ImVec2(lay.title.x + lay.title.w * 0.5f, lay.title.y + lay.title.h * 0.5f),
                 IM_COL32(240, 246, 252, 250), title);

    for (int i = 0; i < n; ++i) {
        const CardChoice& card = cards[static_cast<size_t>(i)];
        const ImVec2 a(lay.cards[i].x, lay.cards[i].y);
        const ImVec2 b(a.x + cardW, a.y + cardH);
        const bool hovered = ImGui::IsMouseHoveringRect(a, b, false);
        if (hovered && ImGui::IsMouseClicked(0)) mCardChoice = i;

        // V1.10.4：人物属性卡也按品质四档着色（外框 + 顶部条 + 文字 + 图标）
        const int quality = clampQuality(card.rarity);
        const ImU32 accent = qualityCol(quality, 255);

        dl->AddRectFilled(a, b, hovered ? IM_COL32(30, 36, 46, 248) : IM_COL32(18, 21, 26, 240), 6.0f);
        dl->AddRect(a, b, hovered ? IM_COL32(255, 255, 255, 235) : accent, 6.0f, 0, hovered ? 3.0f : 2.0f);
        dl->AddRectFilled(ImVec2(a.x, a.y), ImVec2(b.x, a.y + 5.0f), accent, 4.0f);

        // V1.10.0：卡片左上角大图标（人物属性 = 身体部位图标；道具/武器卡 = 资产图标）
        unsigned int cardTex = 0;
        if (card.def) {
            if (card.def->kind == CardKind::Attr) {
                const int si = static_cast<int>(statIconForEffect(card.def->effect));
                if (hasIcon(mStatIcons, si)) cardTex = mStatIcons[static_cast<size_t>(si)];
            } else {
                const int si = itemIconIndex(card.def);
                if (hasIcon(mItemIcons, si)) cardTex = mItemIcons[static_cast<size_t>(si)];
            }
        } else if (card.weaponId >= 0 && hasIcon(mWeaponIcons, card.weaponId)) {
            cardTex = mWeaponIcons[static_cast<size_t>(card.weaponId)];
        }
        if (cardTex != 0) {
            const ImVec2 ia(a.x + 16.0f, a.y + 14.0f);
            dl->AddImage(iconTex(cardTex), ia, ImVec2(ia.x + 46.0f, ia.y + 46.0f));
        }
        const float headX = (cardTex != 0) ? (a.x + 70.0f) : (a.x + 16.0f);

        char head[64];
        std::snprintf(head, sizeof(head), "人物属性 · %s", qualityStyle(quality).name);
        dl->AddText(ImVec2(headX, a.y + 16.0f), accent, head);
        qualityPips(dl, ImVec2(headX, a.y + 33.0f), quality, 7.0f, 235);
        dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 1.10f, ImVec2(headX, a.y + 42.0f),
                    IM_COL32(240, 246, 252, 250), card.name.c_str(), nullptr, b.x - headX - 12.0f);
        dl->AddText(ImGui::GetFont(), ImGui::GetFontSize() * 0.92f, ImVec2(a.x + 16.0f, a.y + 86.0f),
                    IM_COL32(200, 212, 226, 235), card.desc.c_str(), nullptr, cardW - 32.0f);
        dl->AddText(ImVec2(a.x + 16.0f, a.y + cardH - 40.0f), IM_COL32(150, 196, 226, 230),
                    "选后立即生效（商店另售武器与道具）");

        char key[24];
        std::snprintf(key, sizeof(key), "按 %d", i + 1);
        const ImVec2 ksz = ImGui::CalcTextSize(key);
        dl->AddRectFilled(ImVec2(b.x - ksz.x - 26.0f, b.y - 34.0f), ImVec2(b.x - 10.0f, b.y - 10.0f),
                          IM_COL32(40, 46, 56, 220), 3.0f);
        dl->AddText(ImVec2(b.x - ksz.x - 18.0f, b.y - 31.0f), IM_COL32(225, 235, 245, 240), key);
    }

    // 刷新三张卡：比商店便宜、同样递增、每次升级重置；每次升级最多 2 次（GDD v0.7 §3）
    const float btnW = lay.reroll.w;
    const float btnH = lay.reroll.h;
    const ImVec2 btnA(lay.reroll.x, lay.reroll.y);
    const ImVec2 btnB(lay.reroll.right(), lay.reroll.bottom());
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
    textCentered(dl, ImVec2(lay.footer.x + lay.footer.w * 0.5f, lay.footer.y + lay.footer.h * 0.5f),
                 IM_COL32(168, 180, 194, 210), sub);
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
    ImGui::SliderFloat("房间宽（m）", &params.roomWidth, 14.0f, 72.0f, "%.1f");
    ImGui::SliderFloat("房间深（m）", &params.roomDepth, 14.0f, 72.0f, "%.1f");
    ImGui::Checkbox("炼金实验室地图（V0.2 融合）", &params.labScene);
    ImGui::SameLine();
    ImGui::TextDisabled(params.labScene ? "48×34×11.5 · 4 出怪点" : "灰盒 · 2 出怪点");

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

    ImGui::SeparatorText("成长循环（GDD v0.9 · V1.6 波次）");
    ImGui::Text("LV %d  经验 %.0f / %.0f  槽位 %d/6  强化 %d 次", game.level(), game.xp(), game.xpNeed(),
                game.unlockedSlots(), game.cardsTaken());
    ImGui::Text("第 %d/%d 波 · %s · 剩余 %.1fs / 限时 %.0fs", game.roomIndex() + 1, game.roomTotal(), game.roomName(),
                game.waveTimeLeft(), game.waveTimeLimit());
    ImGui::Text("击杀 %d / 预算 %d · 同屏 %d/%d · 进攻 %d/%d · 待刷 %d · 待升级 %d", game.stats().kills,
                game.enemiesTotal(), game.enemiesAlive(), game.spawnCap(), game.attackersNow(), game.attackersCap(),
                game.spawnRemaining(), game.pendingLevelUps());
    ImGui::Text("武器槽 %d/%d · 伤害数字 %d/%d%s", game.weapons().equipped, kMaxSlots,
                game.debugDamageNumbersAlive(), game.damageNumberCap(),
                game.performanceSoft() ? " · 软渲染降级" : "");
    ImGui::TextDisabled("伤害 +%.0f%% · 射速 +%.0f%% · 暴击 %.0f%% ×%.1f · 减伤 %.0f%% · 群战 +%.0f%% · 精英 +%.0f%%",
                        game.mods().dmgAdd * 100.0f, game.mods().rateAdd * 100.0f, game.mods().critAdd * 100.0f,
                        game.mods().critMul, game.mods().dmgReduce * 100.0f, game.mods().areaAdd * 100.0f,
                        game.mods().eliteAdd * 100.0f);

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
