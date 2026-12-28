#pragma once
#include <string>
#include <vector>
#include <glm/vec3.hpp>
#include "core/Params.h"

namespace kese {

// ============================================================================
//  V1.10.40：图鉴数据层（纯数据，不依赖 ImGui / GL）
//  分类：武器 8 / 道具 32（26 被动 + 6 机制）/ 敌人 9（4 小怪 + 精英 + 4 首领）。
//  UI（ui/Menu.cpp）只负责画，--verify 可以直接断言条目数量与字段完整性。
// ============================================================================
enum class CodexTab { Weapons = 0, Items, Enemies };
constexpr int kCodexTabCount = 3;

const char* codexTabName(int tab);

struct CodexEntry {
    std::string name;
    std::string kind;      // 类型标签（"武器 · 射线 · 单体" / "道具 · 攻击" / "首领 · 第 1 关"）
    std::string desc;
    std::string mark;      // 无图标时的 2 字标记（机制卡）
    std::string stats[4];  // 数值行
    int statCount = 0;
    int quality = 1;       // 1..4 档（武器=四阶中的最高档位示意；道具=品质；敌人=威胁档）
    bool threat = false;   // true → 标签写「威胁」，false → 写「品质」
    int iconKind = 0;      // 0 = 武器图标 / 1 = 道具图标 / 2 = 字形标记 / 3 = 敌人剪影
    int iconIndex = 0;     // 武器 id / 道具下标 / 敌人剪影形状号
    glm::vec3 accent{1.0f};   // 剪影 / 强调色
};

std::vector<CodexEntry> buildCodex(int tab, const GameParams& params);
int codexEntryCount(int tab, const GameParams& params);

} // namespace kese
