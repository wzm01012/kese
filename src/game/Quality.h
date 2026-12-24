#pragma once
#include <algorithm>
#include <glm/vec3.hpp>

namespace kese {

// ============================================================================
//  V1.10.4：品质四档（武器 / 被动道具 / 人物属性升级卡共用）
//  1 = 普通（白） 2 = 精良（紫） 3 = 史诗（金） 4 = 传说（红）
//  色值与文字/图标标识只允许写在这一处，UI 与逻辑都从这里取。
// ============================================================================
constexpr int kQualityCount = 4;

struct QualityStyle {
    const char* name = "";    // 文字标识（不能只靠颜色区分）
    const char* mark = "";    // 图标标识（pips 数量 = 档位，mark 用作紧凑文本）
    unsigned char r = 255;
    unsigned char g = 255;
    unsigned char b = 255;
};

inline const QualityStyle& qualityStyle(int rarity) {
    static const QualityStyle kStyles[kQualityCount] = {
        {"普通", "I", 230, 234, 240},     // 白
        {"精良", "II", 178, 118, 250},    // 紫
        {"史诗", "III", 255, 200, 74},    // 金
        {"传说", "IV", 255, 76, 72},      // 红
    };
    return kStyles[std::clamp(rarity, 1, kQualityCount) - 1];
}

inline glm::vec3 qualityColor(int rarity) {
    const QualityStyle& s = qualityStyle(rarity);
    return glm::vec3(static_cast<float>(s.r), static_cast<float>(s.g), static_cast<float>(s.b)) / 255.0f;
}

inline int clampQuality(int rarity) { return std::clamp(rarity, 1, kQualityCount); }

// 武器阶数（0..3）→ 品质档位（1..4）：T1 白 / T2 紫 / T3 金 / T4 红
inline int qualityOfTier(int tier) { return clampQuality(tier + 1); }

} // namespace kese
