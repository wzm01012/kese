#include "game/Run.h"
#include <algorithm>

namespace kese {

// GDD v0.9 §1.2：单只血量降到 v0.8 的 1/7，靠数量堆密度（多、密、脆）
const EnemyArchetype& enemyArchetype(EnemyType type) {
    static const EnemyArchetype kTable[] = {
        // 名称         hp      伤害   速度   半径   攻击距离 远程  xp     体型  颜色                      掉落份额
        {"突袭体", 20.0f, 4.3f, 2.9f, 0.34f, 1.70f, false, 26.0f, 1.00f, {0.78f, 0.36f, 0.30f}, 0.045f},
        {"狙击体", 14.0f, 3.8f, 2.2f, 0.30f, 14.0f, true, 26.0f, 0.90f, {0.85f, 0.64f, 0.25f}, 0.045f},
        {"自爆体", 10.0f, 8.0f, 3.4f, 0.30f, 1.60f, false, 26.0f, 0.80f, {0.69f, 0.39f, 0.85f}, 0.045f},
        {"盾卫", 40.0f, 5.4f, 1.9f, 0.46f, 1.90f, false, 26.0f, 1.25f, {0.35f, 0.66f, 1.00f}, 0.09f},
        {"守卫者", 420.0f, 11.7f, 2.6f, 0.80f, 2.20f, false, 26.0f, 2.00f, {1.00f, 0.37f, 0.54f}, 0.55f},
        {"熔炉之核", 30000.0f, 7.4f, 1.6f, 2.00f, 3.20f, false, 0.0f, 4.00f, {1.00f, 0.23f, 0.23f}, 0.0f},
    };
    const int i = std::clamp(static_cast<int>(type), 0, static_cast<int>(EnemyType::Count) - 1);
    return kTable[i];
}

// GDD v0.9 §1.2：层倍率大幅压平（HP 1.00/1.35/1.70，伤害 1.00/1.08/1.18）
int nodeCoreDrops(int index) {
    const int table[19] = {6, 6, 6, 6, 5, 8, 9, 9, 9, 9, 8, 11, 12, 12, 12, 12, 11, 14, 0};
    if (index < 0 || index >= 19) return 0;
    return table[index];
}

const ZoneDef& zoneDef(int zone) {
    static const ZoneDef kZones[] = {
        {"第一层 · 废弃实验区", 1.00f, 1.00f},
        {"第二层 · 熔炉核心", 1.35f, 1.08f},
        {"第三层 · 地心裂隙", 1.70f, 1.18f},
    };
    return kZones[std::clamp(zone, 0, 2)];
}

bool showsHealthBar(EnemyType type) {
    return type == EnemyType::Elite || type == EnemyType::Boss;
}

// 19 个节点：3 层 ×（5 普通 + 1 精英）+ 1 首领
// V1.5：每层最后一个节点（"回合"）多刷一只 Boss（精英房 → 精英 + 层末首领），最终节点仍是熔炉之核。
// GDD v0.9 §1.3 每节点 budget / batch / gap / atk + 编成权重；同屏上限按层配置在 GameParams
const std::vector<RoomNode>& roomNodes() {
    static const std::vector<RoomNode> kNodes = {
        // —— 第一层 ——
        {0, false, false, "装卸区", 62, 5, 1.5f, 4, {{EnemyType::Grunt, 8}, {EnemyType::Shooter, 2}}},
        {0, false, false, "冷却管道", 105, 5, 1.5f, 4, {{EnemyType::Grunt, 10}}},
        {0, false, false, "控制室", 124, 5, 1.4f, 4,
         {{EnemyType::Grunt, 5}, {EnemyType::Shooter, 3}, {EnemyType::Bomber, 2}}},
        {0, false, false, "维护通道", 120, 5, 1.4f, 4, {{EnemyType::Grunt, 7}, {EnemyType::Shooter, 3}}},
        {0, false, false, "观测平台", 110, 4, 1.5f, 4, {{EnemyType::Shield, 3}, {EnemyType::Grunt, 7}}},
        {0, true, true, "样品仓库", 100, 4, 1.8f, 4, {{EnemyType::Grunt, 6}, {EnemyType::Shooter, 4}}},

        // —— 第二层 ——
        {1, false, false, "熔渣走廊", 181, 6, 1.3f, 5, {{EnemyType::Grunt, 7}, {EnemyType::Shooter, 3}}},
        {1, false, false, "过载平台", 191, 6, 1.3f, 5, {{EnemyType::Grunt, 8}, {EnemyType::Shooter, 2}}},
        {1, false, false, "观测塔", 181, 6, 1.3f, 5, {{EnemyType::Grunt, 5}, {EnemyType::Shooter, 5}}},
        {1, false, false, "冷却塔", 188, 6, 1.2f, 5,
         {{EnemyType::Grunt, 6}, {EnemyType::Shooter, 2}, {EnemyType::Bomber, 2}}},
        {1, false, false, "反应堆环", 172, 5, 1.3f, 5,
         {{EnemyType::Shield, 2}, {EnemyType::Grunt, 6}, {EnemyType::Shooter, 2}}},
        {1, true, true, "熔炉前厅", 142, 5, 1.6f, 5, {{EnemyType::Grunt, 7}, {EnemyType::Shooter, 3}}},

        // —— 第三层 ——
        {2, false, false, "核心通道", 246, 7, 1.1f, 6, {{EnemyType::Grunt, 7}, {EnemyType::Shooter, 3}}},
        {2, false, false, "熔毁区", 263, 7, 1.0f, 6, {{EnemyType::Grunt, 8}, {EnemyType::Shooter, 2}}},
        {2, false, false, "高压舱", 236, 6, 1.1f, 6,
         {{EnemyType::Shield, 2}, {EnemyType::Grunt, 5}, {EnemyType::Shooter, 3}}},
        {2, false, false, "主控室", 253, 7, 1.0f, 6, {{EnemyType::Grunt, 5}, {EnemyType::Shooter, 5}}},
        {2, false, false, "裂隙", 244, 6, 1.1f, 6, {{EnemyType::Grunt, 7}, {EnemyType::Shield, 3}}},
        {2, true, false, "熔炉之门", 176, 6, 1.4f, 6, {{EnemyType::Grunt, 8}, {EnemyType::Shooter, 2}}},

        // —— 首领：单只，无预算 ——
        {2, false, true, "熔炉之核", 1, 1, 1.0f, 1, {{EnemyType::Boss, 1}}},
    };
    return kNodes;
}

int roomNodeCount() { return static_cast<int>(roomNodes().size()); }

const char* itemCategoryName(ItemCategory cat) {
    switch (cat) {
        case ItemCategory::Attack:  return "攻击";
        case ItemCategory::Defense: return "防御";
        case ItemCategory::Utility: return "功能";
        case ItemCategory::Economy: return "经济";
        default: break;
    }
    return "攻击";
}

glm::ivec3 itemCategoryColor(ItemCategory cat) {
    switch (cat) {
        case ItemCategory::Attack:  return {226, 96, 88};
        case ItemCategory::Defense: return {96, 158, 232};
        case ItemCategory::Utility: return {104, 208, 138};
        case ItemCategory::Economy: return {236, 198, 96};
        default: break;
    }
    return {226, 96, 88};
}

// ============================================================================
//  被动道具 25 件（GDD v0.8 §4.2）+ 机制卡 6 张（唯一）
// ============================================================================
const std::vector<CardDef>& passiveItems() {
    static const std::vector<CardDef> kItems = [] {
        std::vector<CardDef> v;
        auto add = [&](const char* id, const char* name, const char* abbr, ItemCategory cat, int rarity, int stackMax,
                       const char* desc, const CardEffect& e) {
            CardDef d;
            d.id = id;
            d.name = name;
            d.abbr = abbr;
            d.kind = CardKind::Item;
            d.cat = cat;
            d.rarity = rarity;
            d.stackMax = stackMax;
            d.desc = desc;
            d.effect = e;
            v.push_back(d);
        };

        CardEffect e;

        // —— 攻击 8 ——
        e = CardEffect{};
        e.dmgAdd = 0.07f;
        add("i_dmg", "弹头镀层", "镀层", ItemCategory::Attack, 1, 10, "全部武器伤害 +7%", e);
        e = CardEffect{};
        e.rateAdd = 0.06f;
        add("i_rate", "快枪机匣", "机匣", ItemCategory::Attack, 1, 10, "全部武器射速 +6%", e);
        e = CardEffect{};
        e.critAdd = 0.05f;
        add("i_crit", "精密瞄具", "瞄具", ItemCategory::Attack, 1, 6, "暴击率 +5%（最多 +30%）", e);
        e = CardEffect{};
        e.accuracyAdd = 0.05f;
        add("i_acc", "稳定枪管", "枪管", ItemCategory::Attack, 1, 6, "命中率 +5%（散布更小）", e);
        e = CardEffect{};
        e.critMulAdd = 0.20f;
        add("i_critmul", "空尖弹", "空尖", ItemCategory::Attack, 2, 5, "暴击倍率 +0.20", e);
        e = CardEffect{};
        e.eliteAdd = 0.10f;
        add("i_ap", "破甲弹", "破甲", ItemCategory::Attack, 2, 5, "对精英/首领伤害 +10%", e);
        e = CardEffect{};
        e.areaAdd = 0.08f;
        add("i_burn", "燃烧涂层", "燃烧", ItemCategory::Attack, 2, 5, "群战伤害 +8%", e);
        e = CardEffect{};
        e.areaAdd = 0.07f;
        e.accuracyAdd = 0.03f;
        add("i_pierce", "穿透弹头", "穿透", ItemCategory::Attack, 2, 4, "群战伤害 +7%，命中率 +3%", e);

        // —— 防御 6 ——
        e = CardEffect{};
        e.maxHp = 15.0f;
        e.healNow = 15.0f;
        add("i_hp", "强化装甲", "装甲", ItemCategory::Defense, 1, 8, "生命上限 +15 并立即回复 15", e);
        e = CardEffect{};
        e.dmgReduce = 0.04f;
        add("i_armor", "复合甲片", "甲片", ItemCategory::Defense, 1, 6, "减伤 +4%（上限 50%）", e);
        e = CardEffect{};
        e.windowAdd = 0.05f;
        add("i_buffer", "缓冲护具", "护具", ItemCategory::Defense, 1, 5, "闪避预警窗口 +0.05s", e);
        e = CardEffect{};
        e.shieldMax = 12.0f;
        add("i_shield", "能量护盾", "护盾", ItemCategory::Defense, 2, 6, "每房开局 +12 护盾", e);
        e = CardEffect{};
        e.windowAdd = 0.15f;
        e.dmgReduce = 0.05f;
        add("i_dodge", "闪避专家", "闪避", ItemCategory::Defense, 3, 2, "闪避窗口 +0.15s，减伤 +5%", e);
        e = CardEffect{};
        e.lowHpDmg = 1.30f;
        add("i_adren", "肾上腺素", "肾上", ItemCategory::Defense, 3, 1, "生命低于 30% 时伤害 +30%", e);

        // —— 功能 6 ——
        e = CardEffect{};
        e.pickupRange = 0.8f;
        add("i_magnet", "磁力线圈", "线圈", ItemCategory::Utility, 1, 5, "拾取范围 +0.8m（吸附更快）", e);
        e = CardEffect{};
        e.xpAdd = 0.10f;
        add("i_notes", "战术笔记", "笔记", ItemCategory::Utility, 1, 6, "经验获取 +10%", e);
        e = CardEffect{};
        e.currencyAdd = 0.10f;
        add("i_scav", "拾荒徽章", "拾荒", ItemCategory::Utility, 1, 6, "货币获取 +10%", e);
        e = CardEffect{};
        e.windowAdd = 0.06f;
        add("i_boots", "轻量战靴", "战靴", ItemCategory::Utility, 1, 4, "闪避窗口 +0.06s", e);
        e = CardEffect{};
        e.pickupRange = 1.0f;
        e.accuracyAdd = 0.03f;
        add("i_magnetcore", "磁吸核心", "磁核", ItemCategory::Utility, 2, 3, "拾取范围 +1m，命中率 +3%", e);
        e = CardEffect{};
        e.shopLuck = 8.0f;
        add("i_luck", "幸运齿轮", "齿轮", ItemCategory::Utility, 2, 3, "商店品质权重 +8（普通→稀有）", e);

        // —— 经济 5 ——
        e = CardEffect{};
        e.goldNow = 25;
        add("i_cash", "启动资金", "资金", ItemCategory::Economy, 1, 4, "立即获得 25 货币", e);
        e = CardEffect{};
        e.rerollDiscount = 0.15f;
        add("i_coupon", "折扣券", "折扣", ItemCategory::Economy, 1, 3, "商店刷新价 -15%（上限 -45%）", e);
        e = CardEffect{};
        e.interest = 0.08f;
        add("i_interest", "利息芯片", "利息", ItemCategory::Economy, 2, 3, "每次进店结算 8% 余额利息", e);
        e = CardEffect{};
        e.shopDiscount = 0.08f;
        add("i_license", "采购许可", "许可", ItemCategory::Economy, 2, 4, "商店商品价 -8%（上限 -32%）", e);
        e = CardEffect{};
        e.freeReroll = 1;
        add("i_freereroll", "免费刷新", "刷新", ItemCategory::Economy, 3, 1, "每家商店首次刷新免费", e);

        return v;
    }();
    return kItems;
}

const std::vector<CardDef>& mechCards() {
    static const std::vector<CardDef> kCards = [] {
        std::vector<CardDef> v;
        auto add = [&](const char* id, const char* name, int rarity, const char* desc, float areaAdd, float eliteAdd) {
            CardDef d;
            d.id = id;
            d.name = name;
            d.abbr = name;
            d.kind = CardKind::Mech;
            d.cat = ItemCategory::Attack;
            d.rarity = rarity;
            d.stackMax = 1;
            d.desc = desc;
            d.effect.areaAdd = areaAdd;
            d.effect.eliteAdd = eliteAdd;
            v.push_back(d);
        };
        add("m_pierce", "穿透弹", 2, "群战伤害 +12%，对精英 +4%", 0.12f, 0.04f);
        add("m_burn", "燃烧涂层", 2, "群战伤害 +10%，对精英/首领 +6%", 0.10f, 0.06f);
        add("m_chain", "连锁电弧", 3, "群战伤害 +18%，对精英 +6%", 0.18f, 0.06f);
        add("m_ap", "破甲弹", 2, "对精英/首领伤害 +18%", 0.0f, 0.18f);
        add("m_grenade", "榴弹挂载", 2, "群战伤害 +15%，对精英 +5%", 0.15f, 0.05f);
        add("m_over", "过载核心", 3, "对精英/首领 +12%，群战 +6%", 0.06f, 0.12f);
        return v;
    }();
    return kCards;
}

// V1.5：升级三选一卡池 —— 只有人物属性，不含武器 / 道具 / 机制
const std::vector<CardDef>& attributeUpgrades() {
    static const std::vector<CardDef> kAttrs = [] {
        std::vector<CardDef> v;
        auto add = [&](const char* id, const char* name, ItemCategory cat, int rarity, const char* desc,
                       const CardEffect& e) {
            CardDef d;
            d.id = id;
            d.name = name;
            d.abbr = name;
            d.kind = CardKind::Attr;
            d.cat = cat;
            d.rarity = rarity;
            d.stackMax = 99;   // 属性无层数上限（只影响本局数值）
            d.desc = desc;
            d.effect = e;
            v.push_back(d);
        };

        CardEffect e;
        e = CardEffect{};
        e.dmgAdd = 0.08f;
        add("a_dmg", "弹头淬炼", ItemCategory::Attack, 1, "全部武器伤害 +8%", e);
        e = CardEffect{};
        e.rateAdd = 0.06f;
        add("a_rate", "扳机调校", ItemCategory::Attack, 1, "全部武器射速 +6%", e);
        e = CardEffect{};
        e.critAdd = 0.05f;
        add("a_crit", "要害直觉", ItemCategory::Attack, 2, "暴击率 +5%", e);
        e = CardEffect{};
        e.critMulAdd = 0.20f;
        add("a_critmul", "致命一击", ItemCategory::Attack, 2, "暴击倍率 +0.20", e);
        e = CardEffect{};
        e.accuracyAdd = 0.05f;
        add("a_acc", "稳枪训练", ItemCategory::Attack, 1, "命中率 +5%（散布更小）", e);
        e = CardEffect{};
        e.eliteAdd = 0.10f;
        add("a_ap", "破甲技巧", ItemCategory::Attack, 2, "对精英/首领伤害 +10%", e);
        e = CardEffect{};
        e.areaAdd = 0.08f;
        add("a_area", "群体压制", ItemCategory::Attack, 2, "群战伤害 +8%", e);

        e = CardEffect{};
        e.maxHp = 15.0f;
        e.healNow = 15.0f;
        add("a_hp", "体质强化", ItemCategory::Defense, 1, "生命上限 +15 并立即回复 15", e);
        e = CardEffect{};
        e.dmgReduce = 0.04f;
        add("a_armor", "护甲训练", ItemCategory::Defense, 1, "减伤 +4%（上限 50%）", e);
        e = CardEffect{};
        e.windowAdd = 0.05f;
        add("a_window", "预判身法", ItemCategory::Defense, 1, "闪避预警窗口 +0.05s", e);
        e = CardEffect{};
        e.shieldMax = 12.0f;
        add("a_shield", "能量屏障", ItemCategory::Defense, 2, "每房开局 +12 护盾", e);

        e = CardEffect{};
        e.pickupRange = 0.8f;
        add("a_magnet", "磁力亲和", ItemCategory::Utility, 1, "拾取范围 +0.8m", e);
        e = CardEffect{};
        e.xpAdd = 0.10f;
        add("a_xp", "战术复盘", ItemCategory::Utility, 1, "经验获取 +10%", e);
        e = CardEffect{};
        e.currencyAdd = 0.10f;
        add("a_gold", "拾荒本能", ItemCategory::Economy, 1, "货币获取 +10%", e);

        return v;
    }();
    return kAttrs;
}

// GDD v0.8 §1.2：槽位恒定 6，不再随等级解锁
int maxSlotsForLevel(int level, const GameParams& params) {
    (void)level;
    (void)params;
    return kMaxSlots;
}

float xpNeedForLevel(int level, const GameParams& params) {
    return params.xpBase + params.xpPerLevel * static_cast<float>(std::max(level, 1) - 1);
}

} // namespace kese
