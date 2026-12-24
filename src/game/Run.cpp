#include "game/Run.h"
#include <algorithm>

namespace kese {

// GDD v0.9 §1.2：单只血量降到 v0.8 的 1/7，靠数量堆密度（多、密、脆）
// V1.6：每只怪都掉 1 份材料（xp / gold），普通怪 8 经验 1 货币，精英/首领给大份
// V1.8 经济重平衡：单只货币下调（0.5 / 1.0 / 6 / 22），与下调后的商店价格一起收敛购买力
const EnemyArchetype& enemyArchetype(EnemyType type) {
    static const EnemyArchetype kTable[] = {
        // 名称       hp      伤害   速度   半径   攻击距离 远程  xp     体型  颜色                      货币
        {"突袭体", 20.0f, 4.3f, 2.9f, 0.38f, 1.70f, false, 8.0f, 1.00f, {0.78f, 0.36f, 0.30f}, 0.5f},
        {"狙击体", 14.0f, 3.8f, 2.2f, 0.44f, 14.0f, true, 8.0f, 0.90f, {0.85f, 0.64f, 0.25f}, 0.5f},
        {"自爆体", 10.0f, 8.0f, 3.4f, 0.34f, 1.60f, false, 7.0f, 0.80f, {0.69f, 0.39f, 0.85f}, 0.5f},
        {"盾卫", 40.0f, 5.4f, 1.9f, 0.50f, 1.90f, false, 14.0f, 1.25f, {0.35f, 0.66f, 1.00f}, 1.0f},
        {"守卫者", 420.0f, 11.7f, 2.6f, 0.84f, 2.20f, false, 90.0f, 2.00f, {1.00f, 0.37f, 0.54f}, 6.0f},
        {"熔炉之核", 30000.0f, 7.4f, 1.6f, 2.00f, 3.20f, false, 260.0f, 4.00f, {1.00f, 0.23f, 0.23f}, 22.0f},
    };
    const int i = std::clamp(static_cast<int>(type), 0, static_cast<int>(EnemyType::Count) - 1);
    return kTable[i];
}

// V1.8 关卡表：关卡可自选（不需要先通关），每关只是「主题 + 难度 + 起点」不同
// V1.8.1：第二关重做为「阳光庭院」废墟场景（旧的沉降池方案已整体移除）
// V1.10.8：新增「第一关 · 街区十字路口」（简单难度），原三关整体顺延为第二 / 三 / 四关，不删关
const std::vector<LevelDef>& levelDefs() {
    static const std::vector<LevelDef> kLevels = {
        {"第一关 · 街区十字路口", "简单难度 · 10 波 · 城市街区（大道 / 街道十字口，砖楼店铺与路灯车辆，敌人最弱、刷怪最慢）",
         "简单", LevelTheme::City, 0.78f, 0.72f, 1.10f, 0.70f, 1.50f, 0.60f, 1.15f, 1, 0, "街区碾压者", 9000.0f, true},
        {"第二关 · 废弃实验区", "标准难度 · 10 波 · 暗色炼金实验室", "标准", LevelTheme::Lab, 1.00f, 1.00f, 1.00f,
         1.00f, 1.00f, 1.00f, 1.00f, 1, 0},
        {"第三关 · 阳光庭院", "高压难度 · 10 波 · 石砌庭院废墟（暖阳与藤蔓，敌人更硬、掉落更多）", "高压",
         LevelTheme::Courtyard, 1.20f, 1.10f, 1.15f, 1.00f, 1.00f, 1.00f, 1.00f, 3, 12},
        {"第四关 · 雾沼湿地", "极限难度 · 10 波 · 草地泥沼与少量水塘（悬崖围合、木桥跨溪，敌人更硬、掉落更高）", "极限",
         LevelTheme::Marsh, 1.35f, 1.18f, 1.25f, 1.00f, 1.00f, 1.00f, 1.00f, 5, 24},
    };
    return kLevels;
}

int levelDefCount() { return static_cast<int>(levelDefs().size()); }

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
// V1.6：一关 10 回合（波次）。普通波 30-42s，精英/首领波 45-60s（Brotato 节奏）。
// V1.10.25：精英节奏固定——第 5 波 1 只、第 9 波 2 只，其余波次不刷精英；
// 第 10 波首领开场即在场，普通怪按预算照常继续刷（首领一死即通关）。
// V1.10.27：自爆体从第 3 波起纳入编成——第 1/2 波不刷；第 3 波沿用 2/10（20%），
// 第 4–10 波各加 2 份（2/12 ≈ 16.7%，含精英波与首领波），之后各波照常按编成铺满预算。
// V1.10.34：四关所有波次的刷怪预算整体 +15%（向下取整，合计 1464 → 1680）；
// 同屏上限（14/18/22）、精英 5/9 波、盾卫第 5 波起、首领波节奏与波次限时全部不动。
// V1.10.30：盾卫从第 5 波起纳入编成——第 1–4 波不刷，第 5–10 波各 1 份（1/13 ≈ 7.7%），
// 只做前排硬点，占比压在杂兵之下（别喧宾夺主）。
const std::vector<RoomNode>& roomNodes() {
    static const std::vector<RoomNode> kNodes = {
        // —— 第一层 · 废弃实验区（4 波）——
        {0, false, false, "装卸区", 71, 5, 1.5f, 4, {{EnemyType::Grunt, 8}, {EnemyType::Shooter, 2}}, 30.0f},
        {0, false, false, "冷却管道", 120, 5, 1.5f, 4, {{EnemyType::Grunt, 10}}, 32.0f},
        {0, false, false, "控制室", 142, 5, 1.4f, 4,
         {{EnemyType::Grunt, 5}, {EnemyType::Shooter, 3}, {EnemyType::Bomber, 2}}, 35.0f},
        {0, false, false, "样品仓库", 115, 4, 1.8f, 4,
         {{EnemyType::Grunt, 6}, {EnemyType::Shooter, 4}, {EnemyType::Bomber, 2}}, 42.0f},

        // —— 第二层 · 熔炉核心（3 波）——
        // 第 5 波：层末精英 ×1（精英房开场即在场，不计预算）
        {1, true, false, "熔渣走廊", 208, 6, 1.3f, 5,
         {{EnemyType::Grunt, 7}, {EnemyType::Shooter, 3}, {EnemyType::Bomber, 2}, {EnemyType::Shield, 1}}, 45.0f},
        {1, false, false, "观测塔", 208, 6, 1.3f, 5,
         {{EnemyType::Grunt, 5}, {EnemyType::Shooter, 5}, {EnemyType::Bomber, 2}, {EnemyType::Shield, 1}}, 40.0f},
        {1, false, false, "熔炉前厅", 163, 5, 1.6f, 5,
         {{EnemyType::Grunt, 7}, {EnemyType::Shooter, 3}, {EnemyType::Bomber, 2}, {EnemyType::Shield, 1}}, 42.0f},

        // —— 第三层 · 地心裂隙（3 波）——
        {2, false, false, "核心通道", 282, 7, 1.1f, 6,
         {{EnemyType::Grunt, 7}, {EnemyType::Shooter, 3}, {EnemyType::Bomber, 2}, {EnemyType::Shield, 1}}, 40.0f},
        // 第 9 波：精英 ×2（精英房 1 只 + 编成内额外 1 只）
        {2, true, false, "熔毁区", 302, 7, 1.0f, 6,
         {{EnemyType::Grunt, 8}, {EnemyType::Shooter, 2}, {EnemyType::Bomber, 2}, {EnemyType::Shield, 1}}, 50.0f},

        // —— 第 10 波：最终首领（开场即在场，普通怪照常继续刷，无倒计时）——
        {2, false, true, "熔炉之核", 69, 5, 1.6f, 5,
         {{EnemyType::Grunt, 7}, {EnemyType::Shooter, 3}, {EnemyType::Bomber, 2}, {EnemyType::Shield, 1}}, 60.0f},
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

        // —— 攻击 9 ——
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
        // V1.8：攻击距离（脚下范围圈）
        e = CardEffect{};
        e.attackRange = 2.5f;
        add("i_range", "测距仪", "测距", ItemCategory::Attack, 1, 3, "攻击距离 +2.5 m（脚下范围圈变大）", e);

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

        // —— 传说（红）2 件：数值明显更高，但商店出现权重只有 2%–8% ——
        e = CardEffect{};
        e.dmgAdd = 0.18f;
        add("i_reddmg", "熔核弹头", "熔核", ItemCategory::Attack, 4, 2, "全部武器伤害 +18%（传说）", e);
        e = CardEffect{};
        e.dmgReduce = 0.10f;
        e.shieldMax = 20.0f;
        add("i_reddef", "不动壁垒", "壁垒", ItemCategory::Defense, 4, 1, "减伤 +10%，每房开局 +20 护盾（传说）", e);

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
        add("m_furnace", "熔炉协议", 4, "群战伤害 +22%，对精英/首领 +12%（传说）", 0.22f, 0.12f);
        add("m_tune", "弹道校准", 1, "群战伤害 +6%，对精英 +2%", 0.06f, 0.02f);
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
        // V1.8：攻击距离属性强化
        e = CardEffect{};
        e.attackRange = 1.5f;
        add("a_range", "战术测距", ItemCategory::Attack, 1, "攻击距离 +1.5 m", e);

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

        // —— 史诗（金）2 张 ——
        e = CardEffect{};
        e.critAdd = 0.10f;
        e.critMulAdd = 0.25f;
        add("a_goldcrit", "致命校准", ItemCategory::Attack, 3, "暴击率 +10%，暴击倍率 +0.25（史诗）", e);
        e = CardEffect{};
        e.windowAdd = 0.12f;
        e.dmgReduce = 0.05f;
        add("a_goldwindow", "极限闪避", ItemCategory::Defense, 3, "闪避预警窗口 +0.12s，减伤 +5%（史诗）", e);

        // —— 传说（红）2 张：属性升级卡也会出红，但概率低 ——
        e = CardEffect{};
        e.dmgAdd = 0.16f;
        e.rateAdd = 0.08f;
        add("a_reddmg", "超载回路", ItemCategory::Attack, 4, "全部武器伤害 +16%，射速 +8%（传说）", e);
        e = CardEffect{};
        e.maxHp = 40.0f;
        e.healNow = 40.0f;
        e.dmgReduce = 0.08f;
        add("a_reddef", "钢铁意志", ItemCategory::Defense, 4, "生命上限 +40 并回复 40，减伤 +8%（传说）", e);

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
