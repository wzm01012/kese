#include "ui/Codex.h"
#include "game/Quality.h"
#include "game/Run.h"
#include "game/Weapon.h"

#include <cstdio>

namespace kese {
namespace {

const char* weaponKindName(WeaponKind kind) {
    switch (kind) {
        case WeaponKind::Hitscan: return "射线";
        case WeaponKind::Explosive: return "爆炸";
        case WeaponKind::Melee: return "近战";
        case WeaponKind::Beam: return "光束";
    }
    return "武器";
}

void pushStat(CodexEntry& e, const char* text) {
    if (e.statCount < 4) e.stats[e.statCount++] = text;
}

std::string format(const char* fmt, double a = 0.0, double b = 0.0, double c = 0.0, double d = 0.0) {
    char buf[160];
    std::snprintf(buf, sizeof(buf), fmt, a, b, c, d);
    return std::string(buf);
}

// 四关主题强调色（与选关卡片、场景缩略色一致的暖/冷对比）
glm::vec3 themeAccent(LevelTheme theme) {
    switch (theme) {
        case LevelTheme::City: return glm::vec3(0.83f, 0.61f, 0.46f);
        case LevelTheme::Lab: return glm::vec3(0.55f, 0.42f, 0.78f);
        case LevelTheme::Courtyard: return glm::vec3(0.88f, 0.77f, 0.50f);
        case LevelTheme::Marsh: return glm::vec3(0.46f, 0.60f, 0.42f);
        default: return glm::vec3(0.7f, 0.7f, 0.7f);
    }
}

void buildWeapons(std::vector<CodexEntry>& out, const GameParams& params) {
    for (int i = 0; i < kWeaponCount; ++i) {
        const WeaponDef d = weaponDef(static_cast<WeaponId>(i), params);
        CodexEntry e;
        e.name = d.name;
        e.kind = std::string("武器 · ") + weaponKindName(d.kind) + (d.area ? " · 群战" : " · 单体");
        e.desc = d.role;
        e.quality = 2;          // 武器统一「装备」标识，四阶色由详情里的 T1–T4 条表达
        e.threat = false;
        e.iconKind = 0;
        e.iconIndex = i;
        e.accent = d.tracerColor;
        e.stats[0] = format("伤害 T1–T4   %.0f / %.0f / %.0f / %.0f", d.tierDamage[0], d.tierDamage[1],
                            d.tierDamage[2], d.tierDamage[3]);
        e.statCount = 1;
        if (d.magSize > 0) {
            pushStat(e, format("射速 %.1f 发/秒 · 弹匣 %.0f 发", d.fireRate, d.magSize).c_str());
        } else if (d.energyMax > 0.0f) {
            pushStat(e, format("持续输出 · 能量 %.0f（过热 %.1f 秒）", d.energyMax, d.overheatLock).c_str());
        } else {
            pushStat(e, format("射速 %.1f 发/秒 · 不耗弹药", d.fireRate).c_str());
        }
        pushStat(e, format("持续 DPS ≈ %.0f · 基准 DPS %.0f", d.sustainedDps(), d.baseDps).c_str());
        pushStat(e, format("射程 %.0f m · 散布 %.2f°", d.range, d.spreadDeg).c_str());
        out.push_back(e);
    }
}

void buildItems(std::vector<CodexEntry>& out) {
    const auto& items = passiveItems();
    for (size_t i = 0; i < items.size(); ++i) {
        const CardDef& c = items[i];
        CodexEntry e;
        e.name = c.name;
        e.kind = std::string("道具 · ") + itemCategoryName(c.cat);
        e.desc = c.desc;
        e.quality = c.rarity;
        e.iconKind = 1;
        e.iconIndex = static_cast<int>(i);
        const glm::ivec3 cat = itemCategoryColor(c.cat);
        e.accent = glm::vec3(static_cast<float>(cat.x), static_cast<float>(cat.y), static_cast<float>(cat.z)) / 255.0f;
        pushStat(e, format("叠加上限 %.0f 层", c.stackMax).c_str());
        pushStat(e, (std::string("品质 ") + qualityStyle(c.rarity).name + " · 分类 " + itemCategoryName(c.cat)).c_str());
        out.push_back(e);
    }
    const auto& mechs = mechCards();
    for (size_t i = 0; i < mechs.size(); ++i) {
        const CardDef& c = mechs[i];
        CodexEntry e;
        e.name = c.name;
        e.kind = "机制卡 · 唯一（不可叠加）";
        e.desc = c.desc;
        e.mark = c.abbr;
        e.quality = c.rarity;
        e.iconKind = 2;
        e.iconIndex = static_cast<int>(i);
        pushStat(e, "获得后整局生效，商店只会刷出未拥有的机制卡");
        pushStat(e, (std::string("品质 ") + qualityStyle(c.rarity).name).c_str());
        out.push_back(e);
    }
}

void buildEnemies(std::vector<CodexEntry>& out) {
    struct NormalDesc {
        EnemyType type;
        const char* kind;
        const char* desc;
        int threat;
        int shape;
    };
    static const NormalDesc kNormals[] = {
        {EnemyType::Grunt, "敌人 · 近战 · 基础",
         "从街口 / 走廊正面压上的基础近战怪，抬手 0.6 秒后挥击。数量最多、单体最脆，是每波刷怪预算的主力。", 1, 0},
        {EnemyType::Shooter, "敌人 · 远程 · 蓄力",
         "14 m 外停下蓄力 0.8 秒，脚下橙色警示环 + 地面瞄准线，随后打出可躲避的弹丸。伤害不高但会持续消耗，优先绕后点掉。",
         2, 1},
        {EnemyType::Bomber, "敌人 · 自爆 · 高速",
         "冲到 1.6 m 内自爆，8 点范围伤害。第 3 波起进入编成：血最少、跑最快，贴身就炸，建议在冲刺距离外先击穿。", 2, 2},
        {EnemyType::Shield, "敌人 · 重甲 · 举盾",
         "正面举盾的坦克：40 血 / 1.9 m/s，正面减伤，绕到侧后才打得快。第 5 波起进入编成，和精英同波出现时最难缠。", 3, 3},
    };
    for (const NormalDesc& n : kNormals) {
        const EnemyArchetype& a = enemyArchetype(n.type);
        CodexEntry e;
        e.name = a.name;
        e.kind = n.kind;
        e.desc = n.desc;
        e.quality = n.threat;
        e.threat = true;
        e.iconKind = 3;
        e.iconIndex = n.shape;
        e.accent = a.color;
        e.stats[0] = format("生命 %.0f · 伤害 %.1f · 移速 %.1f m/s", a.hp, a.damage, a.speed);
        e.statCount = 1;
        pushStat(e, format("经验 %.0f · 货币 %.1f · 体型 ×%.2f", a.xp, a.gold, a.scale).c_str());
        out.push_back(e);
    }

    {
        const EnemyArchetype& a = enemyArchetype(EnemyType::Elite);
        CodexEntry e;
        e.name = std::string(a.name) + " · 精英";
        e.kind = "敌人 · 精英 · 第 5 / 9 波";
        e.desc =
            "第 5 波 1 只、第 9 波 2 只；420 血 + 环形弹幕反击，击杀必掉一把武器。第一 / 二关是机械守卫，第三 / 四关换成巨臂，"
            "骨架与碰撞一致。";
        e.quality = 3;
        e.threat = true;
        e.iconKind = 3;
        e.iconIndex = 4;
        e.accent = a.color;
        e.stats[0] = format("生命 %.0f · 伤害 %.1f · 移速 %.1f m/s", a.hp, a.damage, a.speed);
        e.statCount = 1;
        pushStat(e, format("经验 %.0f · 货币 %.1f · 体型 ×%.2f", a.xp, a.gold, a.scale).c_str());
        out.push_back(e);
    }

    const auto& levels = levelDefs();
    for (size_t i = 0; i < levels.size(); ++i) {
        const LevelDef& lv = levels[i];
        const EnemyArchetype& a = enemyArchetype(EnemyType::Boss);
        CodexEntry e;
        e.name = lv.bossName;
        e.kind = "首领 · 第 " + std::to_string(i + 1) + " 关";
        e.desc =
            "第 10 波开场即在场：先在中心 4 秒出土（出土期间免伤），之后按冷却打出弹幕反击；第一关另有地面预警 → 冲撞。"
            "击杀立即通关结算。";
        e.quality = 4;
        e.threat = true;
        e.iconKind = 3;
        e.iconIndex = 5;
        e.accent = themeAccent(lv.theme);
        if (lv.bossHp > 0.0f) {
            e.stats[0] = format("生命 %.0f · 伤害 %.1f · 移速 %.1f m/s", lv.bossHp, a.damage, a.speed);
        } else {
            e.stats[0] = format("生命 %.0f（基础，另计关卡与波次加成）", a.hp);
        }
        e.statCount = 1;
        pushStat(e, format("经验 %.0f · 货币 %.0f · 体型 ×%.2f", a.xp, a.gold, a.scale).c_str());
        pushStat(e, (std::string("场景：") + lv.name).c_str());
        out.push_back(e);
    }
}

} // namespace

const char* codexTabName(int tab) {
    switch (static_cast<CodexTab>(tab)) {
        case CodexTab::Weapons: return "武器";
        case CodexTab::Items: return "道具";
        case CodexTab::Enemies: return "敌人";
        default: return "图鉴";
    }
}

std::vector<CodexEntry> buildCodex(int tab, const GameParams& params) {
    std::vector<CodexEntry> out;
    switch (static_cast<CodexTab>(tab)) {
        case CodexTab::Weapons: buildWeapons(out, params); break;
        case CodexTab::Items: buildItems(out); break;
        case CodexTab::Enemies: buildEnemies(out); break;
        default: break;
    }
    return out;
}

int codexEntryCount(int tab, const GameParams& params) { return static_cast<int>(buildCodex(tab, params).size()); }

} // namespace kese
