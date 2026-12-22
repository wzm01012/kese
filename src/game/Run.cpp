#include "game/Run.h"
#include <algorithm>

namespace kese {

const EnemyArchetype& enemyArchetype(EnemyType type) {
    static const EnemyArchetype kTable[] = {
        // 名称         hp    伤害  速度  半径  攻击距离 远程  xp    体型  颜色
        {"突袭体", 140.0f, 5.5f, 2.9f, 0.34f, 1.70f, false, 24.0f, 1.00f, {0.78f, 0.36f, 0.30f}},
        {"狙击体", 75.0f, 4.5f, 2.2f, 0.30f, 14.0f, true, 19.0f, 0.90f, {0.85f, 0.64f, 0.25f}},
        {"自爆体", 55.0f, 10.0f, 4.2f, 0.30f, 1.60f, false, 17.0f, 0.80f, {0.69f, 0.39f, 0.85f}},
        {"盾卫", 260.0f, 6.5f, 1.6f, 0.46f, 1.90f, false, 42.0f, 1.25f, {0.35f, 0.66f, 1.00f}},
        {"守卫者", 900.0f, 7.0f, 2.4f, 0.80f, 2.20f, false, 144.0f, 2.00f, {1.00f, 0.37f, 0.54f}},
        {"熔炉之核", 24500.0f, 5.7f, 1.8f, 2.00f, 3.20f, false, 0.0f, 4.00f, {1.00f, 0.23f, 0.23f}},
    };
    const int i = std::clamp(static_cast<int>(type), 0, static_cast<int>(EnemyType::Count) - 1);
    return kTable[i];
}

const ZoneDef& zoneDef(int zone) {
    static const ZoneDef kZones[] = {
        {"第一层 · 废弃实验区", 1.45f, 1.00f},
        {"第二层 · 熔炉核心", 4.20f, 1.12f},
        {"第三层 · 地心裂隙", 4.40f, 1.28f},
    };
    return kZones[std::clamp(zone, 0, 2)];
}

// 19 个节点：3 层 ×（5 普通 + 1 精英）+ 1 首领；精英房两波（先杂兵后精英）
const std::vector<RoomNode>& roomNodes() {
    static const std::vector<RoomNode> kNodes = {
        // —— 第一层 ——
        {0, false, false, "装卸区", 30.0f, {{EnemyType::Grunt, 4}, {EnemyType::Shooter, 1}}, {}},
        {0, false, false, "冷却管道", 30.0f, {{EnemyType::Grunt, 5}}, {}},
        {0, false, false, "控制室", 30.0f,
         {{EnemyType::Grunt, 3}, {EnemyType::Shooter, 2}, {EnemyType::Bomber, 1}}, {}},
        {0, false, false, "维护通道", 30.0f, {{EnemyType::Grunt, 4}, {EnemyType::Shooter, 2}}, {}},
        {0, false, false, "观测平台", 30.0f, {{EnemyType::Shield, 2}, {EnemyType::Grunt, 3}}, {}},
        {0, true, false, "样品仓库", 38.0f,
         {{EnemyType::Grunt, 2}, {EnemyType::Shooter, 1}},
         {{EnemyType::Elite, 1}, {EnemyType::Grunt, 2}}},

        // —— 第二层 ——
        {1, false, false, "熔渣走廊", 42.0f, {{EnemyType::Grunt, 5}, {EnemyType::Shooter, 2}}, {}},
        {1, false, false, "过载平台", 42.0f, {{EnemyType::Grunt, 6}, {EnemyType::Bomber, 1}}, {}},
        {1, false, false, "观测塔", 42.0f, {{EnemyType::Shooter, 4}, {EnemyType::Grunt, 3}}, {}},
        {1, false, false, "冷却塔", 42.0f,
         {{EnemyType::Grunt, 5}, {EnemyType::Shooter, 2}, {EnemyType::Bomber, 2}}, {}},
        {1, false, false, "反应堆环", 42.0f,
         {{EnemyType::Shield, 2}, {EnemyType::Grunt, 4}, {EnemyType::Shooter, 1}}, {}},
        {1, true, false, "熔炉前厅", 50.0f,
         {{EnemyType::Grunt, 3}, {EnemyType::Bomber, 1}},
         {{EnemyType::Elite, 1}, {EnemyType::Grunt, 3}}},

        // —— 第三层 ——
        {2, false, false, "核心通道", 48.0f, {{EnemyType::Grunt, 6}, {EnemyType::Shooter, 3}}, {}},
        {2, false, false, "熔毁区", 48.0f, {{EnemyType::Grunt, 7}, {EnemyType::Bomber, 2}}, {}},
        {2, false, false, "高压舱", 48.0f,
         {{EnemyType::Shield, 3}, {EnemyType::Grunt, 4}, {EnemyType::Shooter, 2}}, {}},
        {2, false, false, "主控室", 48.0f, {{EnemyType::Shooter, 5}, {EnemyType::Grunt, 4}}, {}},
        {2, false, false, "裂隙", 48.0f,
         {{EnemyType::Elite, 1}, {EnemyType::Grunt, 4}, {EnemyType::Shield, 1}}, {}},
        {2, true, false, "熔炉之门", 56.0f,
         {{EnemyType::Grunt, 4}, {EnemyType::Shooter, 2}},
         {{EnemyType::Elite, 1}, {EnemyType::Grunt, 3}}},

        // —— 首领 ——
        {2, false, true, "熔炉之核", 0.0f, {{EnemyType::Boss, 1}}, {}},
    };
    return kNodes;
}

int roomNodeCount() { return static_cast<int>(roomNodes().size()); }

const std::vector<CardDef>& attrCards() {
    static const std::vector<CardDef> kCards = {
        {"dmg", "高压弹头", CardKind::Attr, 1, "全部武器伤害 +12%", {1.12f}},
        {"rate", "快枪机匣", CardKind::Attr, 1, "全部武器射速 +10%", {1.0f, 1.10f}},
        {"crit", "精密瞄具", CardKind::Attr, 1, "暴击率 +6%", {1.0f, 1.0f, 0.06f}},
        {"critmul", "空尖弹", CardKind::Attr, 2, "暴击倍率 +0.4", {1.0f, 1.0f, 0.0f, 0.4f}},
        {"acc", "稳定枪管", CardKind::Attr, 1, "命中率 +8%（散布更小）", {1.0f, 1.0f, 0.0f, 0.0f, 1.08f}},
        {"hp", "强化装甲", CardKind::Attr, 1, "生命上限 +25 并回复 25", {1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 25.0f}},
        {"regen", "纳米修复", CardKind::Attr, 1, "每房开始回复 +8 生命",
         {1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 8.0f}},
        {"shield", "能量护盾", CardKind::Attr, 2, "每房开局获得 +25 护盾",
         {1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 25.0f}},
        {"armor", "重甲", CardKind::Attr, 1, "减伤 +6%，闪避窗口 -0.05s",
         {1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.06f, -0.05f}},
        {"boots", "轻量战靴", CardKind::Attr, 1, "闪避窗口 +0.12s，减伤 +3%",
         {1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.03f, 0.12f}},
        {"notes", "战术笔记", CardKind::Attr, 2, "经验获取 +20%",
         {1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.20f}},
        {"adren", "肾上腺素", CardKind::Attr, 3, "生命低于 30% 时伤害 +40%",
         {1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.40f}},
        // GDD v0.7 §1.4：拾取范围 +1.5m / +2.5m（后者额外经验 +5%）
        {"magnet", "磁力线圈", CardKind::Attr, 1, "拾取范围 +1.5m（能量核心吸得更远）",
         {1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.5f}},
        {"gravity", "引力场", CardKind::Attr, 2, "拾取范围 +2.5m，经验获取 +5%",
         {1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.05f, 1.0f, 1.0f, 1.0f, 2.5f}},
    };
    return kCards;
}

const std::vector<CardDef>& mechCards() {
    static const std::vector<CardDef> kCards = {
        {"m_pierce", "穿透弹", CardKind::Mech, 2, "群战伤害 +12%，对精英 +4%",
         {1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.12f, 1.04f}},
        {"m_burn", "燃烧涂层", CardKind::Mech, 2, "群战伤害 +10%，对精英/首领 +6%",
         {1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.10f, 1.06f}},
        {"m_chain", "连锁电弧", CardKind::Mech, 3, "群战伤害 +18%，对精英 +6%",
         {1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.18f, 1.06f}},
        {"m_ap", "破甲弹", CardKind::Mech, 2, "对精英/首领伤害 +18%",
         {1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.18f}},
        {"m_grenade", "榴弹挂载", CardKind::Mech, 2, "群战伤害 +15%，对精英 +5%",
         {1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.15f, 1.05f}},
        {"m_over", "过载核心", CardKind::Mech, 3, "对精英/首领 +12%，群战 +6%",
         {1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.06f, 1.12f}},
    };
    return kCards;
}

int maxSlotsForLevel(int level, const GameParams& params) {
    const int lv = std::max(level, 1);
    return std::min(kMaxSlots, params.startSlots + (lv - 1) / 3);
}

float xpNeedForLevel(int level, const GameParams& params) {
    return params.xpBase + params.xpPerLevel * static_cast<float>(std::max(level, 1) - 1);
}

} // namespace kese
