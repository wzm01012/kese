#include "ui/Menu.h"
#include "ui/MenuLayout.h"
#include "ui/UiGlyphs.h"
#include "core/Version.h"
#include "game/Quality.h"
#include "game/Run.h"
#include "game/Weapon.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <glm/glm.hpp>

namespace kese {
namespace {

// —— 统一配色（暗色氛围 + 暖琥珀强调 + 冷蓝辅助，与战斗 HUD 同一套灰阶）——
constexpr int kBgTop[3] = {45, 40, 54};
constexpr int kBgBottom[3] = {10, 9, 12};
const ImU32 kTextMain = IM_COL32(238, 234, 244, 255);
const ImU32 kTextDim = IM_COL32(168, 160, 182, 235);
const ImU32 kTextFaint = IM_COL32(132, 126, 146, 220);
const ImU32 kAmber = IM_COL32(255, 194, 120, 255);
const ImU32 kAmberDim = IM_COL32(214, 152, 88, 255);
const ImU32 kCool = IM_COL32(132, 196, 236, 255);
const ImU32 kPanel = IM_COL32(20, 18, 25, 240);
const ImU32 kPanelLine = IM_COL32(78, 70, 92, 230);
const ImU32 kSlot = IM_COL32(31, 27, 38, 240);

ImU32 rgba(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }

ImU32 fade(ImU32 color, int alpha) { return (color & 0x00FFFFFFu) | (static_cast<ImU32>(alpha) << 24); }

ImU32 fromVec(const glm::vec3& c, int alpha = 255) {
    return IM_COL32(static_cast<int>(std::clamp(c.r, 0.0f, 1.0f) * 255.0f),
                    static_cast<int>(std::clamp(c.g, 0.0f, 1.0f) * 255.0f),
                    static_cast<int>(std::clamp(c.b, 0.0f, 1.0f) * 255.0f), alpha);
}

float hash01(int i) {
    unsigned int x = static_cast<unsigned int>(i) * 2654435761u + 0x9E3779B9u;
    x ^= x >> 15;
    x *= 2246822519u;
    x ^= x >> 13;
    return static_cast<float>(x & 0xFFFFu) / 65535.0f;
}

// —— 文本 ——
ImFont* bodyFont() { return ImGui::GetFont(); }

ImVec2 measure(ImFont* font, float size, const std::string& text) {
    return font->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str());
}

// V1.10.41：按可用宽度截断（超出补「…」），避免窄窗口 / 长关卡名下文字越过卡片边缘
std::string clipText(ImFont* font, float size, const std::string& text, float maxWidth) {
    if (measure(font, size, text).x <= maxWidth) return text;
    const std::string ellipsis = "…";
    std::string out;
    size_t i = 0;
    while (i < text.size()) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        int extra = 0;
        if (c < 0x80) extra = 0;
        else if ((c & 0xE0) == 0xC0) extra = 1;
        else if ((c & 0xF0) == 0xE0) extra = 2;
        else extra = 3;
        const size_t len = std::min<size_t>(static_cast<size_t>(extra) + 1u, text.size() - i);
        const std::string next = out + text.substr(i, len);
        if (measure(font, size, next + ellipsis).x > maxWidth) break;
        out = next;
        i += len;
    }
    return out + ellipsis;
}

void textAt(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 color, const char* text) {
    dl->AddText(font, size, pos, color, text);
}

void textMid(ImDrawList* dl, ImFont* font, float size, const LayRect& rect, ImU32 color, const std::string& text) {
    const ImVec2 sz = measure(font, size, text);
    dl->AddText(font, size, ImVec2(rect.x + (rect.w - sz.x) * 0.5f, rect.y + (rect.h - sz.y) * 0.5f), color,
                text.c_str());
}

void textLeft(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 color, const std::string& text) {
    dl->AddText(font, size, pos, color, text.c_str());
}

void textRight(ImDrawList* dl, ImFont* font, float size, float right, float y, ImU32 color, const std::string& text) {
    const ImVec2 sz = measure(font, size, text);
    dl->AddText(font, size, ImVec2(right - sz.x, y), color, text.c_str());
}

// 带投影的标题（暗色背景上更清楚）
void textMidShadow(ImDrawList* dl, ImFont* font, float size, const LayRect& rect, ImU32 color,
                   const std::string& text) {
    const ImVec2 sz = measure(font, size, text);
    const ImVec2 pos(rect.x + (rect.w - sz.x) * 0.5f, rect.y + (rect.h - sz.y) * 0.5f);
    dl->AddText(font, size, ImVec2(pos.x + 2.0f, pos.y + 3.0f), IM_COL32(0, 0, 0, 140), text.c_str());
    dl->AddText(font, size, pos, color, text.c_str());
}

// UTF-8 逐字换行（中文没有空格，交给 ImGui 的 wrap 会整段溢出）
// V1.10.41：maxLines 由调用方按可用高度算出，超出部分用「…」收尾，绝不越过下方元素
std::vector<std::string> wrapLines(ImFont* font, float size, const std::string& text, float width, int maxLines = 8) {
    std::vector<std::string> lines;
    std::string line;
    size_t i = 0;
    bool truncated = false;
    maxLines = std::max(maxLines, 1);
    while (i < text.size()) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        int extra = 0;
        if (c < 0x80) extra = 0;
        else if ((c & 0xE0) == 0xC0) extra = 1;
        else if ((c & 0xF0) == 0xE0) extra = 2;
        else extra = 3;
        const size_t len = std::min<size_t>(static_cast<size_t>(extra) + 1u, text.size() - i);
        const std::string ch = text.substr(i, len);
        i += len;
        if (ch == "\n") {
            if (static_cast<int>(lines.size()) >= maxLines) {
                truncated = true;
                break;
            }
            lines.push_back(line);
            line.clear();
            continue;
        }
        const std::string candidate = line + ch;
        if (!line.empty() && measure(font, size, candidate).x > width) {
            if (static_cast<int>(lines.size()) >= maxLines) {
                truncated = true;
                break;
            }
            lines.push_back(line);
            line = ch;
        } else {
            line = candidate;
        }
    }
    if (!line.empty()) {
        if (static_cast<int>(lines.size()) >= maxLines) truncated = true;
        else lines.push_back(line);
    }
    if (truncated && !lines.empty()) {
        lines.back() = clipText(font, size, lines.back() + "…", width);
    }
    return lines;
}

void glow(ImDrawList* dl, const ImVec2& center, float radius, ImU32 color, int layers = 20) {
    const int baseA = static_cast<int>((color >> 24) & 0xFFu);
    const int per = std::max(1, baseA / std::max(layers, 1) + 1);
    for (int i = layers; i > 0; --i) {
        const float t = static_cast<float>(i) / static_cast<float>(layers);
        dl->AddCircleFilled(center, radius * t, fade(color, per), 40);
    }
}

void vignette(ImDrawList* dl, const ImVec2& s) {
    const ImU32 dark = IM_COL32(6, 5, 8, 220);
    const ImU32 clear = IM_COL32(6, 5, 8, 0);
    const float t = s.y * 0.16f;
    dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(s.x, t), dark, dark, clear, clear);
    dl->AddRectFilledMultiColor(ImVec2(0, s.y - t), ImVec2(s.x, s.y), clear, clear, dark, dark);
    dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(t, s.y), dark, clear, clear, dark);
    dl->AddRectFilledMultiColor(ImVec2(s.x - t, 0), ImVec2(s.x, s.y), clear, dark, dark, clear);
}

// 背景里的“暗处怪物剪影”（参考图一：整面墙的低对比怪物图案）
void monsterBlob(ImDrawList* dl, const ImVec2& c, float r, ImU32 color) {
    dl->AddCircleFilled(ImVec2(c.x - r * 0.42f, c.y + r * 0.14f), r * 0.60f, color, 16);
    dl->AddCircleFilled(ImVec2(c.x + r * 0.40f, c.y + r * 0.18f), r * 0.52f, color, 16);
    dl->AddCircleFilled(ImVec2(c.x, c.y - r * 0.22f), r * 0.68f, color, 18);
    dl->AddTriangleFilled(ImVec2(c.x - r * 0.95f, c.y - r * 0.10f), ImVec2(c.x - r * 1.52f, c.y - r * 0.94f),
                          ImVec2(c.x - r * 0.30f, c.y - r * 0.72f), color);
    dl->AddTriangleFilled(ImVec2(c.x + r * 0.30f, c.y - r * 0.72f), ImVec2(c.x + r * 1.50f, c.y - r * 0.88f),
                          ImVec2(c.x + r * 0.95f, c.y - r * 0.06f), color);
}

// —— 关卡主题配色（预览卡 / 缩略卡 / 图鉴首领强调色共用）——
struct ThemeStyle {
    ImU32 sky;
    ImU32 ground;
    ImU32 accent;
    ImU32 far;
};

ThemeStyle themeStyle(LevelTheme theme) {
    switch (theme) {
        case LevelTheme::City: return {IM_COL32(96, 104, 132, 255), IM_COL32(148, 112, 88, 255), kAmber,
                                       IM_COL32(58, 62, 82, 255)};
        case LevelTheme::Lab: return {IM_COL32(58, 44, 82, 255), IM_COL32(38, 30, 46, 255), IM_COL32(186, 140, 246, 255),
                                      IM_COL32(40, 32, 58, 255)};
        case LevelTheme::Courtyard: return {IM_COL32(128, 146, 176, 255), IM_COL32(128, 132, 84, 255),
                                            IM_COL32(240, 214, 140, 255), IM_COL32(84, 92, 62, 255)};
        case LevelTheme::Marsh: return {IM_COL32(64, 82, 88, 255), IM_COL32(70, 86, 62, 255), IM_COL32(150, 200, 150, 255),
                                        IM_COL32(44, 58, 54, 255)};
        default: return {IM_COL32(60, 60, 70, 255), IM_COL32(40, 40, 48, 255), kAmber, IM_COL32(30, 30, 38, 255)};
    }
}

ImU32 difficultyColor(const char* difficulty) {
    const std::string d = (difficulty != nullptr && difficulty[0] != '\0') ? difficulty : "标准";
    if (d == "简单") return IM_COL32(112, 205, 144, 255);
    if (d == "高压") return IM_COL32(240, 176, 110, 255);
    if (d == "极限") return IM_COL32(240, 120, 110, 255);
    return IM_COL32(126, 178, 236, 255);
}

// 场景缩略：按关卡主题画一版低多边形剪影（天空渐变 + 远景 + 地标 + 地面）
void drawSceneThumb(ImDrawList* dl, const LayRect& r, LevelTheme theme, bool detailed) {
    const ThemeStyle st = themeStyle(theme);
    const ImVec2 a(r.x, r.y);
    const ImVec2 b(r.right(), r.bottom());
    dl->AddRectFilledMultiColor(a, b, st.sky, st.sky, st.ground, st.ground);
    const float horizon = r.y + r.h * 0.66f;

    switch (theme) {
        case LevelTheme::City: {
            const float widths[6] = {0.14f, 0.10f, 0.17f, 0.12f, 0.15f, 0.11f};
            const float heights[6] = {0.40f, 0.58f, 0.34f, 0.50f, 0.42f, 0.30f};
            float x = r.x;
            for (int i = 0; i < 6; ++i) {
                const float w = r.w * widths[i];
                const float h = r.h * heights[i];
                const ImU32 body = (i % 2 == 0) ? IM_COL32(96, 74, 66, 255) : IM_COL32(78, 60, 54, 255);
                dl->AddRectFilled(ImVec2(x, horizon - h), ImVec2(x + w - 2.0f, horizon), body, 1.0f);
                if (detailed) {
                    for (int wy = 0; wy < 3; ++wy) {
                        for (int wx = 0; wx < 3; ++wx) {
                            const float px = x + 6.0f + static_cast<float>(wx) * (w - 12.0f) / 3.0f;
                            const float py = horizon - h + 8.0f + static_cast<float>(wy) * 14.0f;
                            if (py + 5.0f < horizon - 4.0f) {
                                dl->AddRectFilled(ImVec2(px, py), ImVec2(px + 5.0f, py + 5.0f),
                                                  IM_COL32(240, 205, 140, 200), 1.0f);
                            }
                        }
                    }
                }
                x += w;
            }
            // 路面 + 双黄线
            dl->AddRectFilled(ImVec2(r.x, horizon), ImVec2(b.x, b.y), IM_COL32(52, 48, 52, 255));
            dl->AddLine(ImVec2(r.x, horizon + r.h * 0.16f), ImVec2(b.x, horizon + r.h * 0.16f),
                        IM_COL32(214, 178, 96, 190), 2.0f);
            break;
        }
        case LevelTheme::Lab: {
            dl->AddRectFilled(ImVec2(r.x, horizon - r.h * 0.30f), ImVec2(r.x + r.w * 0.42f, horizon),
                              IM_COL32(46, 36, 60, 255), 2.0f);
            dl->AddRectFilled(ImVec2(r.x + r.w * 0.50f, horizon - r.h * 0.46f), ImVec2(r.x + r.w * 0.78f, horizon),
                              IM_COL32(38, 30, 50, 255), 2.0f);
            dl->AddCircleFilled(ImVec2(r.x + r.w * 0.62f, horizon - r.h * 0.20f), r.h * 0.10f, st.accent, 20);
            dl->AddRectFilled(ImVec2(r.x, horizon), ImVec2(b.x, b.y), IM_COL32(26, 22, 32, 255));
            dl->AddRectFilled(ImVec2(r.x, horizon), ImVec2(b.x, horizon + 2.0f), st.accent, 1.0f);
            break;
        }
        case LevelTheme::Courtyard: {
            // 远处拱廊
            const int arches = 5;
            const float aw = r.w / static_cast<float>(arches + 1);
            for (int i = 0; i < arches; ++i) {
                const float x = r.x + aw * (0.6f + static_cast<float>(i));
                dl->AddRectFilled(ImVec2(x, horizon - r.h * 0.34f), ImVec2(x + aw * 0.72f, horizon),
                                  IM_COL32(120, 112, 92, 255), 2.0f);
                dl->AddCircleFilled(ImVec2(x + aw * 0.36f, horizon - r.h * 0.30f), aw * 0.30f,
                                    IM_COL32(86, 96, 78, 255), 14);
            }
            dl->AddRectFilled(ImVec2(r.x, horizon), ImVec2(b.x, b.y), IM_COL32(96, 104, 66, 255));
            dl->AddRectFilled(ImVec2(r.x, horizon), ImVec2(b.x, horizon + r.h * 0.05f), st.accent, 1.0f);
            break;
        }
        case LevelTheme::Marsh: {
            // 低矮水塘 + 芦苇
            dl->AddRectFilled(ImVec2(r.x, horizon - r.h * 0.10f), ImVec2(b.x, horizon + r.h * 0.06f),
                              IM_COL32(58, 78, 74, 255));
            for (int i = 0; i < 7; ++i) {
                const float x = r.x + r.w * (0.08f + 0.14f * static_cast<float>(i));
                dl->AddLine(ImVec2(x, horizon), ImVec2(x + 2.0f, horizon - r.h * (0.12f + 0.05f * hash01(i))),
                            IM_COL32(92, 112, 72, 235), 2.0f);
            }
            dl->AddRectFilled(ImVec2(r.x, horizon + r.h * 0.06f), ImVec2(b.x, b.y), IM_COL32(58, 68, 52, 255));
            break;
        }
        default:
            dl->AddRectFilled(ImVec2(r.x, horizon), ImVec2(b.x, b.y), IM_COL32(40, 40, 48, 255));
            break;
    }
    // 顶部压暗一点，保证文字可读
    dl->AddRectFilledMultiColor(a, ImVec2(b.x, r.y + r.h * 0.55f), IM_COL32(0, 0, 0, 130), IM_COL32(0, 0, 0, 130),
                                IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0));
}

// 品质 / 威胁档：颜色 + 罗马数字 + pips 三重标识
void qualityPips(ImDrawList* dl, const ImVec2& pos, int quality, float pipW = 7.0f, int alpha = 255) {
    const QualityStyle& q = qualityStyle(quality);
    const ImU32 col = IM_COL32(q.r, q.g, q.b, alpha);
    const int n = clampQuality(quality);
    for (int i = 0; i < n; ++i) {
        const ImVec2 a(pos.x + static_cast<float>(i) * (pipW + 3.0f), pos.y);
        dl->AddRectFilled(a, ImVec2(a.x + pipW, a.y + pipW * 0.68f), col, 1.0f);
    }
}

void qualityChip(ImDrawList* dl, ImFont* font, float fs, ImVec2 pos, int quality, const char* label,
                 ImVec2* sizeOut = nullptr) {
    const QualityStyle& q = qualityStyle(quality);
    char buf[48];
    std::snprintf(buf, sizeof(buf), "%s %s", label, q.mark);
    const ImVec2 sz = measure(font, fs, buf);
    const ImVec2 a(pos.x, pos.y);
    const ImVec2 b(pos.x + sz.x + 18.0f, pos.y + fs + 10.0f);
    dl->AddRectFilled(a, b, IM_COL32(q.r, q.g, q.b, 235), 4.0f);
    dl->AddText(font, fs, ImVec2(a.x + 9.0f, a.y + 5.0f), IM_COL32(16, 14, 20, 245), buf);
    if (sizeOut) *sizeOut = ImVec2(b.x - a.x, b.y - a.y);
}

// 通用按钮（返回 / 确认 / 主菜单竖排）
bool drawButton(ImDrawList* dl, ImFont* font, float fs, const LayRect& r, const std::string& label, bool primary,
                bool rightHint, const char* hint) {
    const ImVec2 a(r.x, r.y);
    const ImVec2 b(r.right(), r.bottom());
    const bool hover = ImGui::IsMouseHoveringRect(a, b, false);
    if (primary) {
        dl->AddRectFilled(a, b, hover ? IM_COL32(255, 250, 240, 255) : IM_COL32(236, 230, 242, 250), 4.0f);
        dl->AddRect(a, b, hover ? IM_COL32(255, 214, 150, 255) : IM_COL32(150, 140, 158, 220), 4.0f, 0,
                    hover ? 3.0f : 1.5f);
        dl->AddRectFilled(ImVec2(a.x, a.y), ImVec2(a.x + 5.0f, b.y), kAmber, 3.0f);
        dl->AddText(font, fs, ImVec2(a.x + 22.0f, a.y + (r.h - fs) * 0.5f), IM_COL32(26, 22, 30, 255), label.c_str());
    } else {
        dl->AddRectFilled(a, b, hover ? IM_COL32(48, 42, 60, 250) : IM_COL32(26, 23, 33, 240), 4.0f);
        dl->AddRect(a, b, hover ? IM_COL32(226, 214, 240, 240) : IM_COL32(84, 76, 100, 230), 4.0f, 0,
                    hover ? 2.5f : 1.5f);
        dl->AddRectFilled(ImVec2(a.x, a.y), ImVec2(a.x + 5.0f, b.y), hover ? kAmber : IM_COL32(96, 86, 116, 255), 3.0f);
        dl->AddText(font, fs, ImVec2(a.x + 22.0f, a.y + (r.h - fs) * 0.5f),
                    hover ? IM_COL32(246, 240, 250, 255) : kTextMain, label.c_str());
    }
    if (rightHint && hint != nullptr) {
        const ImVec2 hsz = measure(font, fs * 0.72f, hint);
        const ImVec2 ha(b.x - hsz.x - 20.0f, b.y - hsz.y - 10.0f);
        dl->AddRectFilled(ha, ImVec2(ha.x + hsz.x + 12.0f, ha.y + hsz.y + 6.0f),
                          primary ? IM_COL32(40, 34, 44, 40) : IM_COL32(210, 200, 224, 28), 3.0f);
        dl->AddText(font, fs * 0.72f, ImVec2(ha.x + 6.0f, ha.y + 3.0f),
                    primary ? IM_COL32(60, 52, 66, 220) : IM_COL32(196, 186, 210, 210), hint);
    }
    return hover && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
}

// 敌人剪影（图鉴用；六种形状对应六类，颜色取该怪配色的强调色）
void drawEnemyShape(ImDrawList* dl, int shape, const ImVec2& c, float s, ImU32 body, ImU32 dark, ImU32 glowCol) {
    const float w = s * 0.5f;
    switch (shape) {
        case 0:   // 突袭体：壮硕躯干 + 大头 + 双臂
            dl->AddRectFilled(ImVec2(c.x - w * 0.46f, c.y - s * 0.10f), ImVec2(c.x + w * 0.46f, c.y + s * 0.30f), body,
                              4.0f);
            dl->AddCircleFilled(ImVec2(c.x, c.y - s * 0.24f), s * 0.20f, body, 18);
            dl->AddCircleFilled(ImVec2(c.x - s * 0.06f, c.y - s * 0.26f), s * 0.030f, dark, 8);
            dl->AddCircleFilled(ImVec2(c.x + s * 0.06f, c.y - s * 0.26f), s * 0.030f, dark, 8);
            dl->AddRectFilled(ImVec2(c.x - w * 0.66f, c.y - s * 0.06f), ImVec2(c.x - w * 0.40f, c.y + s * 0.26f), dark,
                              3.0f);
            dl->AddRectFilled(ImVec2(c.x + w * 0.40f, c.y - s * 0.06f), ImVec2(c.x + w * 0.66f, c.y + s * 0.26f), dark,
                              3.0f);
            break;
        case 1:   // 狙击体：瘦高 + 长枪
            dl->AddRectFilled(ImVec2(c.x - w * 0.18f, c.y - s * 0.16f), ImVec2(c.x + w * 0.18f, c.y + s * 0.34f), body,
                              3.0f);
            dl->AddCircleFilled(ImVec2(c.x, c.y - s * 0.28f), s * 0.13f, body, 14);
            dl->AddRectFilled(ImVec2(c.x - w * 0.36f, c.y - s * 0.02f), ImVec2(c.x + w * 0.92f, c.y + s * 0.04f), dark,
                              2.0f);
            dl->AddCircleFilled(ImVec2(c.x - w * 0.16f, c.y - s * 0.18f), s * 0.05f, glowCol, 10);
            break;
        case 2:   // 自爆体：圆壳 + 尖刺 + 核心
            dl->AddCircleFilled(c, s * 0.30f, body, 22);
            dl->AddCircleFilled(c, s * 0.14f, glowCol, 16);
            for (int i = 0; i < 8; ++i) {
                const float ang = 6.2831853f * static_cast<float>(i) / 8.0f;
                const ImVec2 p1(c.x + std::cos(ang) * s * 0.28f, c.y + std::sin(ang) * s * 0.28f);
                const ImVec2 p2(c.x + std::cos(ang + 0.22f) * s * 0.40f, c.y + std::sin(ang + 0.22f) * s * 0.40f);
                const ImVec2 p3(c.x + std::cos(ang - 0.22f) * s * 0.40f, c.y + std::sin(ang - 0.22f) * s * 0.40f);
                dl->AddTriangleFilled(p1, p2, p3, dark);
            }
            break;
        case 3:   // 盾卫：躯干 + 大塔盾
            dl->AddRectFilled(ImVec2(c.x - w * 0.10f, c.y - s * 0.22f), ImVec2(c.x + w * 0.52f, c.y + s * 0.32f), body,
                              4.0f);
            dl->AddCircleFilled(ImVec2(c.x + w * 0.20f, c.y - s * 0.28f), s * 0.12f, body, 14);
            dl->AddRectFilled(ImVec2(c.x - w * 0.72f, c.y - s * 0.30f), ImVec2(c.x + w * 0.02f, c.y + s * 0.30f), dark,
                              6.0f);
            dl->AddRect(ImVec2(c.x - w * 0.60f, c.y - s * 0.20f), ImVec2(c.x - w * 0.10f, c.y + s * 0.20f), body, 4.0f,
                        0, 2.0f);
            break;
        case 4:   // 精英：宽肩 + 头冠 + 能量核
            dl->AddRectFilled(ImVec2(c.x - w * 0.40f, c.y - s * 0.12f), ImVec2(c.x + w * 0.40f, c.y + s * 0.30f), body,
                              5.0f);
            dl->AddRectFilled(ImVec2(c.x - w * 0.62f, c.y - s * 0.14f), ImVec2(c.x - w * 0.34f, c.y + s * 0.10f), dark,
                              3.0f);
            dl->AddRectFilled(ImVec2(c.x + w * 0.34f, c.y - s * 0.14f), ImVec2(c.x + w * 0.62f, c.y + s * 0.10f), dark,
                              3.0f);
            dl->AddCircleFilled(ImVec2(c.x, c.y - s * 0.26f), s * 0.14f, body, 14);
            dl->AddTriangleFilled(ImVec2(c.x - s * 0.14f, c.y - s * 0.36f), ImVec2(c.x - s * 0.02f, c.y - s * 0.52f),
                                  ImVec2(c.x + s * 0.04f, c.y - s * 0.34f), dark);
            dl->AddTriangleFilled(ImVec2(c.x + s * 0.14f, c.y - s * 0.36f), ImVec2(c.x + s * 0.02f, c.y - s * 0.52f),
                                  ImVec2(c.x - s * 0.04f, c.y - s * 0.34f), dark);
            dl->AddCircleFilled(ImVec2(c.x, c.y + s * 0.10f), s * 0.09f, glowCol, 14);
            break;
        default:   // 首领：巨躯 + 双角 + 熔炉核心
            dl->AddCircleFilled(c, s * 0.34f, body, 24);
            dl->AddRectFilled(ImVec2(c.x - w * 0.52f, c.y - s * 0.04f), ImVec2(c.x + w * 0.52f, c.y + s * 0.34f), body,
                              6.0f);
            dl->AddTriangleFilled(ImVec2(c.x - s * 0.26f, c.y - s * 0.24f), ImVec2(c.x - s * 0.48f, c.y - s * 0.52f),
                                  ImVec2(c.x - s * 0.10f, c.y - s * 0.34f), dark);
            dl->AddTriangleFilled(ImVec2(c.x + s * 0.26f, c.y - s * 0.24f), ImVec2(c.x + s * 0.48f, c.y - s * 0.52f),
                                  ImVec2(c.x + s * 0.10f, c.y - s * 0.34f), dark);
            dl->AddCircleFilled(ImVec2(c.x, c.y + s * 0.10f), s * 0.12f, glowCol, 16);
            dl->AddCircleFilled(ImVec2(c.x, c.y + s * 0.10f), s * 0.05f, IM_COL32(255, 250, 235, 235), 12);
            break;
    }
}

} // namespace

void Menu::drawBackdrop(ImDrawList* dl, const ImVec2& s) const {
    dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(s.x, s.y * 0.55f), rgba(kBgTop[0], kBgTop[1], kBgTop[2]),
                                rgba(kBgTop[0] + 5, kBgTop[1] + 4, kBgTop[2] + 4), rgba(kBgBottom[0] + 14, kBgBottom[1] + 12,
                                                                                        kBgBottom[2] + 18),
                                rgba(kBgBottom[0] + 12, kBgBottom[1] + 10, kBgBottom[2] + 15));
    dl->AddRectFilledMultiColor(ImVec2(0, s.y * 0.55f), s, rgba(kBgBottom[0] + 14, kBgBottom[1] + 12, kBgBottom[2] + 18),
                                rgba(kBgBottom[0] + 12, kBgBottom[1] + 10, kBgBottom[2] + 15),
                                rgba(kBgBottom[0], kBgBottom[1], kBgBottom[2]),
                                rgba(kBgBottom[0], kBgBottom[1], kBgBottom[2]));

    // 标题区后方的暖光（参考图一：标题后面那团灯）
    glow(dl, ImVec2(s.x * 0.5f, s.y * 0.20f), s.y * 0.46f, rgba(186, 132, 84, 26), 24);

    // 暗处怪物剪影：两行铺满，低透明度
    for (int i = 0; i < 26; ++i) {
        const float fx = hash01(i * 3 + 1);
        const float fy = hash01(i * 5 + 7);
        const float r = s.y * (0.035f + 0.045f * hash01(i * 11 + 3));
        const ImVec2 c(s.x * (0.04f + 0.92f * fx), s.y * (0.10f + 0.78f * fy));
        monsterBlob(dl, c, r, rgba(96, 86, 112, 13));
    }
    vignette(dl, s);
}

void Menu::drawBackButton(ImDrawList* dl, const LayRect& rect, bool& clicked) const {
    const bool hover = ImGui::IsMouseHoveringRect(ImVec2(rect.x, rect.y), ImVec2(rect.right(), rect.bottom()), false);
    const ImU32 fill = hover ? IM_COL32(236, 230, 242, 250) : IM_COL32(28, 25, 35, 235);
    dl->AddRectFilled(ImVec2(rect.x, rect.y), ImVec2(rect.right(), rect.bottom()), fill, 4.0f);
    dl->AddRect(ImVec2(rect.x, rect.y), ImVec2(rect.right(), rect.bottom()),
                hover ? IM_COL32(255, 214, 150, 255) : IM_COL32(88, 80, 104, 235), 4.0f, 0, hover ? 2.5f : 1.5f);
    const ImU32 textCol = hover ? IM_COL32(26, 22, 30, 255) : kTextMain;
    // 箭头
    const float ax = rect.x + 20.0f;
    const float ay = rect.y + rect.h * 0.5f;
    dl->AddTriangleFilled(ImVec2(ax - 5.0f, ay), ImVec2(ax + 5.0f, ay - 7.0f), ImVec2(ax + 5.0f, ay + 7.0f), textCol);
    dl->AddRectFilled(ImVec2(ax + 4.0f, ay - 1.5f), ImVec2(ax + 17.0f, ay + 1.5f), textCol, 1.0f);
    textAt(dl, bodyFont(), 18.0f, ImVec2(rect.x + 34.0f, rect.y + (rect.h - 18.0f) * 0.5f), textCol, "返回");
    if (hover && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) clicked = true;
}

void Menu::drawEntryIcon(ImDrawList* dl, const CodexEntry& entry, const ImVec2& center, float size) const {
    if (entry.iconKind == 0 && entry.iconIndex >= 0 && entry.iconIndex < static_cast<int>(mWeaponIcons.size()) &&
        mWeaponIcons[static_cast<size_t>(entry.iconIndex)] != 0) {
        const float half = size * 0.5f;
        dl->AddImage(reinterpret_cast<ImTextureID>(static_cast<intptr_t>(mWeaponIcons[static_cast<size_t>(entry.iconIndex)])),
                     ImVec2(center.x - half, center.y - half), ImVec2(center.x + half, center.y + half));
        return;
    }
    if (entry.iconKind == 1 && entry.iconIndex >= 0 && entry.iconIndex < static_cast<int>(mItemIcons.size()) &&
        mItemIcons[static_cast<size_t>(entry.iconIndex)] != 0) {
        const float half = size * 0.5f;
        dl->AddImage(reinterpret_cast<ImTextureID>(static_cast<intptr_t>(mItemIcons[static_cast<size_t>(entry.iconIndex)])),
                     ImVec2(center.x - half, center.y - half), ImVec2(center.x + half, center.y + half));
        return;
    }
    if (entry.iconKind == 3) {
        const ImU32 body = fromVec(entry.accent * 0.85f + glm::vec3(0.14f));
        const ImU32 dark = fromVec(entry.accent * 0.45f);
        const ImU32 glowCol = fromVec(glm::vec3(1.0f, 0.86f, 0.62f));
        drawEnemyShape(dl, entry.iconIndex, center, size, body, dark, glowCol);
        return;
    }
    // 无图标：2 字标记（机制卡）
    const std::string mark = entry.mark.empty() ? entry.name.substr(0, 6) : entry.mark;
    ImFont* font = mSubFont ? mSubFont : bodyFont();
    const float fs = mark.size() <= 6 ? size * 0.42f : size * 0.26f;
    const ImVec2 sz = measure(font, fs, mark);
    dl->AddText(font, fs, ImVec2(center.x - sz.x * 0.5f, center.y - sz.y * 0.5f), fromVec(entry.accent),
                mark.c_str());
}

MenuResult Menu::draw(const UiContext& ctx, const GameParams& params) {
    MenuResult out;
    const ImVec2 screen(static_cast<float>(ctx.width), static_cast<float>(ctx.height));
    if (screen.x < 8.0f || screen.y < 8.0f) return out;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    switch (mScreen) {
        case UiScreen::MainMenu: drawMainMenu(dl, screen, out); break;
        case UiScreen::LevelSelect: drawLevelSelect(dl, screen, out); break;
        case UiScreen::Codex: drawCodex(dl, screen, params); break;
        default: break;
    }
    return out;
}

void Menu::drawMainMenu(ImDrawList* dl, const ImVec2& screen, MenuResult& out) {
    drawBackdrop(dl, screen);
    const MainMenuLayout l = computeMainMenuLayout(screen.x, screen.y);
    ImFont* tf = mTitleFont ? mTitleFont : bodyFont();
    ImFont* sf = mSubFont ? mSubFont : bodyFont();
    const float logoSize = tf->FontSize;

    // 标题“KESE”：字间距拉开 + 两侧武器装饰条（参考图一的 logo 构图）
    const std::string logo = "KESE";
    const float tracking = logoSize * 0.16f;
    float logoW = 0.0f;
    for (char ch : logo) {
        const std::string s(1, ch);
        logoW += measure(tf, logoSize, s).x + tracking;
    }
    logoW -= tracking;
    const float logoX = screen.x * 0.5f - logoW * 0.5f;
    const float logoY = l.title.y + (l.title.h - logoSize) * 0.5f - 6.0f;
    float penX = logoX;
    for (char ch : logo) {
        const std::string s(1, ch);
        dl->AddText(tf, logoSize, ImVec2(penX + 3.0f, logoY + 4.0f), IM_COL32(0, 0, 0, 160), s.c_str());
        dl->AddText(tf, logoSize, ImVec2(penX, logoY), kAmber, s.c_str());
        penX += measure(tf, logoSize, s).x + tracking;
    }
    // 两侧装饰条
    const float barY = logoY + logoSize * 0.52f;
    dl->AddRectFilled(ImVec2(logoX - 120.0f, barY - 4.0f), ImVec2(logoX - 22.0f, barY + 4.0f),
                      IM_COL32(214, 200, 226, 130), 4.0f);
    dl->AddRectFilled(ImVec2(logoX + logoW + 22.0f, barY - 4.0f), ImVec2(logoX + logoW + 120.0f, barY + 4.0f),
                      IM_COL32(214, 200, 226, 130), 4.0f);

    // 副标题：中文游戏名（用标题字体缩小画，保证字形清晰）
    textMidShadow(dl, tf, tf->FontSize * 0.62f, l.subtitle, IM_COL32(244, 238, 250, 250), "炼 金 实 验 室");
    // 一行玩法说明
    textMid(dl, sf, sf->FontSize * 0.82f,
            LayRect{l.subtitle.x, l.subtitle.bottom() + 20.0f, l.subtitle.w, 26.0f}, IM_COL32(190, 180, 206, 232),
            "四关 · 十波 · 六槽 · 随机成长");

    // 中央瞄准环（填补右侧空白，不挡按钮）
    {
        const ImVec2 c(screen.x * 0.60f, screen.y * 0.52f);
        const float r = std::min(screen.x, screen.y) * 0.17f;
        dl->AddCircle(c, r, IM_COL32(232, 220, 244, 34), 72, 2.0f);
        dl->AddCircle(c, r * 0.62f, IM_COL32(232, 220, 244, 22), 56, 1.5f);
        dl->AddLine(ImVec2(c.x - r * 1.18f, c.y), ImVec2(c.x - r * 0.72f, c.y), IM_COL32(232, 220, 244, 40), 2.0f);
        dl->AddLine(ImVec2(c.x + r * 0.72f, c.y), ImVec2(c.x + r * 1.18f, c.y), IM_COL32(232, 220, 244, 40), 2.0f);
        dl->AddLine(ImVec2(c.x, c.y - r * 0.30f), ImVec2(c.x, c.y + r * 0.30f), IM_COL32(232, 220, 244, 40), 2.0f);
        dl->AddCircleFilled(c, 3.0f, IM_COL32(240, 200, 150, 90), 10);
        glow(dl, c, r * 1.25f, IM_COL32(150, 120, 200, 10), 18);
    }

    const char* labels[3] = {"开始", "图鉴", "退出"};
    const char* keys[3] = {"1", "2", "3"};
    bool clicked[3] = {false, false, false};
    for (int i = 0; i < 3; ++i) {
        clicked[i] = drawButton(dl, sf, sf->FontSize, l.buttons[i], labels[i], i == 0, true, keys[i]);
    }

    if (clicked[0] || ImGui::IsKeyPressed(ImGuiKey_1)) mScreen = UiScreen::LevelSelect;
    if (clicked[1] || ImGui::IsKeyPressed(ImGuiKey_2)) mScreen = UiScreen::Codex;
    if (clicked[2] || ImGui::IsKeyPressed(ImGuiKey_3)) out.quit = true;

    textLeft(dl, bodyFont(), 18.0f, ImVec2(l.hint.x, l.hint.y), kTextFaint,
             "鼠标点击或按 1 / 2 / 3 · 退出会直接结束进程");
    textRight(dl, bodyFont(), 18.0f, l.version.right(), l.version.y, kTextFaint,
              std::string("version ") + KESE_VERSION);
}

void Menu::drawLevelSelect(ImDrawList* dl, const ImVec2& screen, MenuResult& out) {
    drawBackdrop(dl, screen);
    const auto& levels = levelDefs();
    const int n = static_cast<int>(levels.size());
    const LevelSelectLayout l = computeLevelSelectLayout(screen.x, screen.y, n);
    ImFont* tf = mTitleFont ? mTitleFont : bodyFont();
    ImFont* sf = mSubFont ? mSubFont : bodyFont();
    mLevelSel = std::clamp(mLevelSel, 0, std::max(n - 1, 0));

    bool backClicked = false;
    drawBackButton(dl, l.back, backClicked);
    textMidShadow(dl, tf, tf->FontSize * 0.80f, l.title, kTextMain, "选择关卡");
    textLeft(dl, bodyFont(), 18.0f, ImVec2(l.title.x, l.title.bottom() + 2.0f), kTextFaint,
             "四关任选 · 不需要先通关 · 确认后立即以该关起点开局");

    const LevelDef& cur = levels[static_cast<size_t>(mLevelSel)];
    const ThemeStyle st = themeStyle(cur.theme);
    const ImU32 diffCol = difficultyColor(cur.difficulty);

    // —— 左侧大预览卡：缩略图高度由「名称 + 简介 + 胶囊 + 色带」的占位反推 ——
    // V1.10.41：原来缩略图固定 preview.h*0.56、胶囊固定 bottom-92，720p 下简介折成两行，
    // 第二行会钻进胶囊行里（和底部卡片同一类缺陷），这里改成自下而上预留、简介按剩余行数截断。
    const float nameSize = tf->FontSize * 0.56f;
    const float lineSize = sf->FontSize * 0.82f;
    const float lineH = lineSize + 7.0f;
    const float textX = l.preview.x + 22.0f;
    const float textW = l.preview.w - 44.0f;
    const float bandY = l.preview.bottom() - 40.0f;   // 双色带（14 高）
    const float pillsY = bandY - 12.0f - 30.0f;       // 三枚胶囊（30 高）
    float thumbH = std::clamp(l.preview.h * 0.50f, 110.0f, 320.0f);
    int taglineLines = 1;
    for (int guard = 0; guard < 16; ++guard) {
        const float taglineY0 = l.preview.y + 10.0f + thumbH + 16.0f + nameSize + 12.0f;
        taglineLines = static_cast<int>(std::floor((pillsY - 10.0f - taglineY0) / lineH));
        if (taglineLines >= 2 || thumbH <= 112.0f) break;
        thumbH = std::max(110.0f, thumbH - lineH);
    }
    taglineLines = std::max(taglineLines, 1);

    dl->AddRectFilled(ImVec2(l.preview.x, l.preview.y), ImVec2(l.preview.right(), l.preview.bottom()), kPanel, 8.0f);
    dl->AddRect(ImVec2(l.preview.x, l.preview.y), ImVec2(l.preview.right(), l.preview.bottom()), kPanelLine, 8.0f, 0,
                2.0f);
    const LayRect thumb{l.preview.x + 10.0f, l.preview.y + 10.0f, l.preview.w - 20.0f, thumbH};
    drawSceneThumb(dl, thumb, cur.theme, true);
    dl->AddRect(ImVec2(thumb.x, thumb.y), ImVec2(thumb.right(), thumb.bottom()), IM_COL32(0, 0, 0, 120), 6.0f, 0,
                2.0f);
    // 缩略图上的序号与难度角标
    {
        char num[16];
        std::snprintf(num, sizeof(num), "%d", mLevelSel + 1);
        dl->AddRectFilled(ImVec2(thumb.x + 12.0f, thumb.y + 12.0f), ImVec2(thumb.x + 46.0f, thumb.y + 46.0f),
                          st.accent, 6.0f);
        const ImVec2 nsz = measure(tf, 24.0f, num);
        dl->AddText(tf, 24.0f, ImVec2(thumb.x + 29.0f - nsz.x * 0.5f, thumb.y + 17.0f), IM_COL32(20, 16, 24, 245),
                    num);
        const std::string diff = std::string(cur.difficulty) + "难度";
        const ImVec2 dsz = measure(bodyFont(), 18.0f, diff);
        const ImVec2 da(thumb.right() - dsz.x - 32.0f, thumb.y + 14.0f);
        dl->AddRectFilled(da, ImVec2(da.x + dsz.x + 18.0f, da.y + 26.0f), diffCol, 4.0f);
        dl->AddText(bodyFont(), 18.0f, ImVec2(da.x + 9.0f, da.y + 4.0f), IM_COL32(16, 20, 24, 245), diff.c_str());
    }

    // 预览卡下半：关卡名 → 简介（按剩余行数截断）→ 胶囊 → 色带，自上而下顺序排定
    {
        float y = thumb.bottom() + 16.0f;
        dl->AddText(tf, nameSize, ImVec2(textX, y), kTextMain, cur.name);
        y += nameSize + 12.0f;
        for (const std::string& line : wrapLines(sf, lineSize, cur.tagline, textW, taglineLines)) {
            dl->AddText(sf, lineSize, ImVec2(textX, y), kTextDim, line.c_str());
            y += lineH;
        }
        // 三个信息胶囊：波数 / 精英节奏 / 本关首领（固定在色带上方一行）
        {
            char b0[32];
            char b1[64];
            char b2[96];
            std::snprintf(b0, sizeof(b0), "10 波");
            std::snprintf(b1, sizeof(b1), "第 5 / 9 波精英");
            std::snprintf(b2, sizeof(b2), "首领 · %s", cur.bossName);
            const char* pills[3] = {b0, b1, b2};
            float px = textX;
            const float py = pillsY;
            for (int i = 0; i < 3; ++i) {
                const ImVec2 sz = measure(sf, sf->FontSize * 0.76f, pills[i]);
                const float pw = sz.x + 26.0f;
                if (px + pw > l.preview.right() - 22.0f && px > textX) break;   // 放不下就少画一枚，绝不越界
                const ImVec2 a(px, py);
                dl->AddRectFilled(a, ImVec2(a.x + pw, a.y + 30.0f), IM_COL32(30, 26, 38, 235), 15.0f);
                dl->AddRect(a, ImVec2(a.x + pw, a.y + 30.0f), fade(st.accent, 170), 15.0f, 0, 1.5f);
                dl->AddText(sf, sf->FontSize * 0.76f, ImVec2(a.x + 13.0f, a.y + 6.0f), IM_COL32(226, 218, 238, 240),
                            pills[i]);
                px += pw + 10.0f;
            }
        }

        // 底部色带：一眼区分四关
        dl->AddRectFilled(ImVec2(l.preview.x + 22.0f, bandY), ImVec2(l.preview.x + l.preview.w * 0.5f - 4.0f,
                                                                     bandY + 14.0f), st.accent, 3.0f);
        dl->AddRectFilled(ImVec2(l.preview.x + l.preview.w * 0.5f + 4.0f, bandY),
                          ImVec2(l.preview.right() - 22.0f, bandY + 14.0f), st.far, 3.0f);
    }

    // —— 右侧信息 + 确认 ——
    dl->AddRectFilled(ImVec2(l.info.x, l.info.y), ImVec2(l.info.right(), l.info.bottom()), kPanel, 8.0f);
    dl->AddRect(ImVec2(l.info.x, l.info.y), ImVec2(l.info.right(), l.info.bottom()), kPanelLine, 8.0f, 0, 2.0f);
    {
        const float x = l.info.x + 26.0f;
        float y = l.info.y + 22.0f;
        dl->AddText(sf, sf->FontSize, ImVec2(x, y), kTextMain, "关卡详情");
        y += sf->FontSize + 14.0f;

        struct Row {
            const char* label;
            std::string value;
            ImU32 color;
        };
        char buf[96];
        std::snprintf(buf, sizeof(buf), "×%.2f", static_cast<double>(cur.hpMul));
        const Row rows[4] = {
            {"敌人生命", buf, cur.hpMul > 1.001f ? IM_COL32(240, 150, 130, 240) : IM_COL32(150, 210, 172, 240)},
            {"敌人伤害", (std::snprintf(buf, sizeof(buf), "×%.2f", static_cast<double>(cur.dmgMul)), std::string(buf)),
             cur.dmgMul > 1.001f ? IM_COL32(240, 150, 130, 240) : IM_COL32(150, 210, 172, 240)},
            {"刷怪数量", (std::snprintf(buf, sizeof(buf), "×%.2f", static_cast<double>(cur.budgetMul)), std::string(buf)),
             IM_COL32(196, 206, 220, 235)},
            {"货币掉落", (std::snprintf(buf, sizeof(buf), "×%.2f", static_cast<double>(cur.goldMul)), std::string(buf)),
             IM_COL32(240, 208, 132, 235)},
        };
        for (const Row& r : rows) {
            dl->AddText(bodyFont(), 18.0f, ImVec2(x, y + 3.0f), kTextDim, r.label);
            textRight(dl, sf, sf->FontSize, l.info.right() - 26.0f, y, r.color, r.value);
            y += sf->FontSize + 10.0f;
        }
        y += 6.0f;
        std::snprintf(buf, sizeof(buf), "起始 LV %d · 额外货币 +%d", cur.startLevel, cur.startGoldBonus);
        dl->AddText(bodyFont(), 18.0f, ImVec2(x, y), kTextDim, buf);
        y += 26.0f;
        dl->AddText(bodyFont(), 18.0f, ImVec2(x, y), kTextDim, "第 5 / 9 波精英 · 第 10 波首领");
        y += 26.0f;
        dl->AddText(bodyFont(), 18.0f, ImVec2(x, y), kTextFaint, "首领");
        dl->AddText(bodyFont(), 18.0f, ImVec2(x + 44.0f, y), IM_COL32(236, 150, 146, 240), cur.bossName);
        y += 30.0f;
        // 品质/威胁档说明：四档色沿用 Quality.h
        dl->AddText(bodyFont(), 18.0f, ImVec2(x, y), kTextDim, "难度档");
        ImVec2 chipPos(x + 60.0f, y - 4.0f);
        {
            const char* label = (cur.difficulty != nullptr && cur.difficulty[0] != '\0') ? cur.difficulty : "标准";
            const ImVec2 csz = measure(bodyFont(), 18.0f, label);
            dl->AddRectFilled(chipPos, ImVec2(chipPos.x + csz.x + 16.0f, chipPos.y + 24.0f), diffCol, 4.0f);
            dl->AddText(bodyFont(), 18.0f, ImVec2(chipPos.x + 8.0f, chipPos.y + 3.0f), IM_COL32(16, 20, 24, 245),
                        label);
        }

        const bool confirmClicked = drawButton(dl, sf, sf->FontSize, l.confirm, "进入关卡", true, true, "Enter");
        if (confirmClicked || ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)) {
            out.startLevel = mLevelSel;
        }
        textMid(dl, bodyFont(), 18.0f,
                LayRect{l.confirm.x, l.confirm.bottom() + 6.0f, l.confirm.w, 20.0f}, kTextFaint,
                "← → 切换关卡 · Esc 返回主界面");
    }

    // —— 底部四张缩略卡 ——
    for (int i = 0; i < l.cardCount; ++i) {
        const LevelDef& lv = levels[static_cast<size_t>(i)];
        const LayRect& r = l.cards[i];
        const bool selected = (i == mLevelSel);
        const bool hover = ImGui::IsMouseHoveringRect(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()), false);
        if (hover && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            if (selected) {
                out.startLevel = i;   // 再点一次已选中的卡 = 直接进入
            } else {
                mLevelSel = i;
            }
        }
        const ThemeStyle cardTheme = themeStyle(lv.theme);
        const LayRect& cardThumb = l.cardThumb[i];
        const LayRect& nameRow = l.cardName[i];
        const LayRect& metaRow = l.cardMeta[i];
        dl->AddRectFilled(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()),
                          hover ? IM_COL32(40, 35, 50, 245) : kSlot, 6.0f);
        drawSceneThumb(dl, cardThumb, lv.theme, false);
        dl->AddRect(ImVec2(cardThumb.x, cardThumb.y), ImVec2(cardThumb.right(), cardThumb.bottom()),
                    IM_COL32(0, 0, 0, 110), 5.0f, 0, 1.5f);
        // 序号
        char num[8];
        std::snprintf(num, sizeof(num), "%d", i + 1);
        dl->AddRectFilled(ImVec2(cardThumb.x + 6.0f, cardThumb.y + 6.0f), ImVec2(cardThumb.x + 28.0f, cardThumb.y + 28.0f),
                          cardTheme.accent, 4.0f);
        dl->AddText(bodyFont(), 18.0f, ImVec2(cardThumb.x + 12.0f, cardThumb.y + 8.0f), IM_COL32(20, 16, 24, 245), num);
        // 名称行：独占一行，按行宽截断
        const std::string cardName = clipText(bodyFont(), 18.0f, lv.name, nameRow.w);
        dl->AddText(bodyFont(), 18.0f, ImVec2(nameRow.x, nameRow.y),
                    selected ? IM_COL32(255, 244, 226, 250) : IM_COL32(226, 220, 236, 235), cardName.c_str());
        // 信息行：难度胶囊（左）+ 波数（右），与名称行分开，不再压字
        {
            const std::string diffLabel = std::string(lv.difficulty) + "难度";
            const ImVec2 dsz = measure(bodyFont(), 18.0f, diffLabel);
            const ImVec2 chipA(metaRow.x, metaRow.y + 2.0f);
            const ImVec2 chipB(std::min(chipA.x + dsz.x + 16.0f, metaRow.right()), chipA.y + 22.0f);
            dl->AddRectFilled(chipA, chipB, difficultyColor(lv.difficulty), 4.0f);
            dl->AddText(bodyFont(), 18.0f, ImVec2(chipA.x + 8.0f, chipA.y + 3.0f), IM_COL32(16, 20, 24, 245),
                        diffLabel.c_str());
            textRight(dl, bodyFont(), 18.0f, metaRow.right(), metaRow.y + 5.0f, kTextFaint, "10 波");
        }
        // 边框 / 选中态
        if (selected) {
            dl->AddRect(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()), IM_COL32(255, 238, 208, 255), 6.0f, 0, 3.0f);
            dl->AddRectFilled(ImVec2(r.x, r.y), ImVec2(r.right(), r.y + 4.0f), kAmber, 2.0f);
        } else {
            dl->AddRect(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()),
                        hover ? IM_COL32(220, 208, 236, 220) : IM_COL32(72, 64, 88, 220), 6.0f, 0, hover ? 2.0f : 1.5f);
        }
    }

    textMid(dl, bodyFont(), 18.0f, l.hint, kTextFaint,
            "点击卡片选择 · 再点一次或按 Enter 进入 · Esc 返回主界面");
    textMid(dl, bodyFont(), 18.0f, l.credits, IM_COL32(200, 188, 160, 200),
            "素材许可：Quaternius（CC0 1.0）·「Big arm 巨臂」by Quaternius — CC-BY 3.0 · 详见 docs/ASSETS.md");

    // 键盘：← → 切关，Esc 返回
    if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) mLevelSel = (mLevelSel + n - 1) % n;
    if (ImGui::IsKeyPressed(ImGuiKey_RightArrow)) mLevelSel = (mLevelSel + 1) % n;
    if (ImGui::IsKeyPressed(ImGuiKey_Escape) || backClicked) mScreen = UiScreen::MainMenu;
}

void Menu::drawCodex(ImDrawList* dl, const ImVec2& screen, const GameParams& params) {
    drawBackdrop(dl, screen);
    const CodexLayout l = computeCodexLayout(screen.x, screen.y);
    ImFont* tf = mTitleFont ? mTitleFont : bodyFont();
    ImFont* sf = mSubFont ? mSubFont : bodyFont();

    bool backClicked = false;
    drawBackButton(dl, l.back, backClicked);
    textMidShadow(dl, tf, tf->FontSize * 0.80f, l.title, kTextMain, "图鉴");

    // —— 分类标签 ——
    for (int i = 0; i < l.tabCount; ++i) {
        const LayRect& r = l.tabs[i];
        const bool active = (i == mCodexTab);
        const bool hover = ImGui::IsMouseHoveringRect(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()), false);
        if (hover && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            mCodexTab = i;
            mCodexSel = 0;
        }
        const ImU32 fill = active ? IM_COL32(236, 230, 242, 252)
                                  : (hover ? IM_COL32(44, 38, 54, 245) : IM_COL32(24, 21, 30, 235));
        dl->AddRectFilled(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()), fill, 5.0f);
        dl->AddRect(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()),
                    active ? kAmber : (hover ? IM_COL32(200, 190, 216, 220) : IM_COL32(74, 66, 90, 220)), 5.0f, 0,
                    active ? 2.5f : 1.5f);
        char label[48];
        std::snprintf(label, sizeof(label), "%s  %d", codexTabName(i), codexEntryCount(i, params));
        textMid(dl, sf, sf->FontSize * 0.86f, r, active ? IM_COL32(26, 22, 30, 255) : kTextMain, label);
        if (ImGui::IsKeyPressed(static_cast<ImGuiKey>(static_cast<int>(ImGuiKey_1) + i))) {
            mCodexTab = i;
            mCodexSel = 0;
        }
    }

    const std::vector<CodexEntry> entries = buildCodex(mCodexTab, params);
    const int count = static_cast<int>(entries.size());
    mCodexSel = std::clamp(mCodexSel, 0, std::max(count - 1, 0));

    // —— 大面板 ——
    dl->AddRectFilled(ImVec2(l.panel.x, l.panel.y), ImVec2(l.panel.right(), l.panel.bottom()), IM_COL32(16, 14, 20, 245),
                      10.0f);
    dl->AddRect(ImVec2(l.panel.x, l.panel.y), ImVec2(l.panel.right(), l.panel.bottom()), kPanelLine, 10.0f, 0, 2.0f);

    // 图标网格：列数按条目数自适应（8 / 36 / 9 三种规模都不留大片空白），整块居中
    const int countClamped = std::max(count, 1);
    const float ratio = l.grid.w / std::max(l.grid.h, 1.0f);
    int cols = static_cast<int>(std::ceil(std::sqrt(static_cast<float>(countClamped) * ratio * 1.35f)));
    cols = std::clamp(cols, 3, 8);
    const int rows = std::max((count + cols - 1) / cols, 1);
    const float gap = std::clamp(l.grid.w * 0.012f, 5.0f, 10.0f);
    const float cell = std::min((l.grid.w - gap * static_cast<float>(cols - 1)) / static_cast<float>(cols),
                                (l.grid.h - gap * static_cast<float>(rows - 1)) / static_cast<float>(rows));
    const float blockW = cell * static_cast<float>(cols) + gap * static_cast<float>(cols - 1);
    const float blockH = cell * static_cast<float>(rows) + gap * static_cast<float>(rows - 1);
    const float ox = l.grid.x + (l.grid.w - blockW) * 0.5f;
    const float oy = l.grid.y + (l.grid.h - blockH) * 0.5f;
    for (int i = 0; i < count; ++i) {
        const int col = i % cols;
        const int row = i / cols;
        const LayRect r{ox + static_cast<float>(col) * (cell + gap), oy + static_cast<float>(row) * (cell + gap), cell,
                        cell};
        const CodexEntry& e = entries[static_cast<size_t>(i)];
        const bool selected = (i == mCodexSel);
        const bool hover = ImGui::IsMouseHoveringRect(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()), false);
        if (hover) {
            mCodexSel = i;
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) mCodexSel = i;
        }
        const QualityStyle& q = qualityStyle(e.quality);
        const ImU32 accent = fromVec(e.accent);
        const ImU32 tint =
            (e.iconKind == 0) ? fade(accent, selected ? 66 : 40) : IM_COL32(q.r, q.g, q.b, selected ? 62 : 34);
        dl->AddRectFilled(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()), IM_COL32(26, 23, 32, 240), 5.0f);
        dl->AddRectFilled(ImVec2(r.x + 3.0f, r.y + 3.0f), ImVec2(r.right() - 3.0f, r.bottom() - 3.0f), tint, 4.0f);
        // 图标后面的柔光：武器 / 道具图标本身偏暗，暗底上需要一点提亮才看得清
        glow(dl, ImVec2(r.x + r.w * 0.5f, r.y + r.h * 0.46f), cell * 0.34f, IM_COL32(255, 238, 214, 16), 8);
        drawEntryIcon(dl, e, ImVec2(r.x + r.w * 0.5f, r.y + r.h * 0.46f), std::min(r.w, r.h) * 0.62f);
        // 品质 / 威胁 pips（左下）
        qualityPips(dl, ImVec2(r.x + 7.0f, r.bottom() - 11.0f), e.quality, std::max(4.0f, r.w * 0.07f));
        if (selected) {
            dl->AddRect(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()), IM_COL32(255, 240, 214, 255), 5.0f, 0, 2.5f);
        } else {
            dl->AddRect(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()),
                        hover ? IM_COL32(214, 204, 232, 220) : IM_COL32(q.r, q.g, q.b, 110), 5.0f, 0, 1.5f);
        }
    }

    // —— 右侧详情 ——
    dl->AddRectFilled(ImVec2(l.detail.x, l.detail.y), ImVec2(l.detail.right(), l.detail.bottom()),
                      IM_COL32(22, 20, 28, 240), 8.0f);
    dl->AddRect(ImVec2(l.detail.x, l.detail.y), ImVec2(l.detail.right(), l.detail.bottom()), IM_COL32(66, 58, 80, 220),
                8.0f, 0, 1.5f);
    if (count > 0) {
        const CodexEntry& e = entries[static_cast<size_t>(mCodexSel)];
        const QualityStyle& q = qualityStyle(e.quality);
        const ImU32 accent = fromVec(e.accent);
        const float iconSize = std::clamp(l.detail.w * 0.20f, 64.0f, 112.0f);
        const LayRect iconBox{l.detail.x + 22.0f, l.detail.y + 22.0f, iconSize, iconSize};
        dl->AddRectFilled(ImVec2(iconBox.x, iconBox.y), ImVec2(iconBox.right(), iconBox.bottom()),
                          IM_COL32(q.r, q.g, q.b, 34), 8.0f);
        dl->AddRect(ImVec2(iconBox.x, iconBox.y), ImVec2(iconBox.right(), iconBox.bottom()),
                    IM_COL32(q.r, q.g, q.b, 170), 8.0f, 0, 2.0f);
        drawEntryIcon(dl, e, ImVec2(iconBox.x + iconBox.w * 0.5f, iconBox.y + iconBox.h * 0.5f), iconSize * 0.72f);

        const float tx = iconBox.right() + 18.0f;
        float ty = l.detail.y + 24.0f;
        const float nameSize = tf->FontSize * 0.56f;
        dl->AddText(tf, nameSize, ImVec2(tx, ty), kTextMain, e.name.c_str());
        ty += nameSize + 6.0f;
        dl->AddText(bodyFont(), 18.0f, ImVec2(tx, ty), kTextDim, e.kind.c_str());
        ty += 26.0f;
        // 品质 / 威胁 chip + 四档色条
        const char* chipLabel = (mCodexTab == 0) ? "四阶" : (e.threat ? "威胁" : "品质");
        ImVec2 chipSize(0.0f, 0.0f);
        qualityChip(dl, bodyFont(), 18.0f, ImVec2(tx, ty), e.quality, chipLabel, &chipSize);
        qualityPips(dl, ImVec2(tx + chipSize.x + 10.0f, ty + (chipSize.y - 5.0f) * 0.5f + 2.0f), e.quality, 6.0f);
        if (mCodexTab == 0) {
            // 武器：T1–T4 四档色条（白 / 紫 / 金 / 红）
            const float stripX = tx + chipSize.x + 70.0f;
            for (int t = 0; t < 4; ++t) {
                const QualityStyle& tq = qualityStyle(qualityOfTier(t));
                dl->AddRectFilled(ImVec2(stripX + static_cast<float>(t) * 20.0f, ty + 3.0f),
                                  ImVec2(stripX + static_cast<float>(t) * 20.0f + 16.0f, ty + 21.0f),
                                  IM_COL32(tq.r, tq.g, tq.b, 235), 3.0f);
            }
        }
        ty += chipSize.y + 16.0f;

        // 描述（中文逐字换行）
        for (const std::string& line : wrapLines(sf, sf->FontSize * 0.80f, e.desc, l.detail.w - 44.0f)) {
            dl->AddText(sf, sf->FontSize * 0.80f, ImVec2(l.detail.x + 22.0f, ty), IM_COL32(212, 204, 224, 240),
                        line.c_str());
            ty += sf->FontSize * 0.80f + 7.0f;
        }
        ty += 10.0f;
        dl->AddLine(ImVec2(l.detail.x + 22.0f, ty), ImVec2(l.detail.right() - 22.0f, ty), IM_COL32(70, 62, 84, 200),
                    1.0f);
        ty += 14.0f;
        for (int s = 0; s < e.statCount; ++s) {
            dl->AddCircleFilled(ImVec2(l.detail.x + 28.0f, ty + 9.0f), 2.6f, accent, 8);
            dl->AddText(bodyFont(), 18.0f, ImVec2(l.detail.x + 38.0f, ty), IM_COL32(198, 190, 212, 235),
                        e.stats[s].c_str());
            ty += 26.0f;
        }

        char counter[64];
        std::snprintf(counter, sizeof(counter), "共 %d 项 · 第 %d / %d", count, mCodexSel + 1, count);
        dl->AddText(bodyFont(), 18.0f, ImVec2(l.detail.x + 22.0f, l.detail.bottom() - 30.0f), kTextFaint, counter);
    }

    textMid(dl, bodyFont(), 18.0f, l.hint, kTextFaint,
            "悬停或点击图标查看详情 · 1 / 2 / 3 切换分类 · Esc 返回主界面 · 图标沿用游戏内资产，四档品质色与商店一致");

    if (ImGui::IsKeyPressed(ImGuiKey_Escape) || backClicked) mScreen = UiScreen::MainMenu;
}

} // namespace kese
