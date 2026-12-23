#pragma once
#include "game/Run.h"

namespace kese {

// V1.10.0：按「提升的身体部位」给属性/升级卡配图标（Brotato 风）。
// 图标由 tools/gen_icons.py 程序化生成到 assets/icons/stats/，键名一一对应。
enum class StatIconId : int {
    Speed = 0,   // 疾跑鞋：移动速度
    Range,       // 眼睛：攻击距离
    Vitality,    // 肺：生命上限 / 再生
    Damage,      // 肌肉：伤害
    Rate,        // 反应能力：攻速
    Crit,        // 靶心：暴击率
    CritMul,     // 爆裂星：暴击伤害
    Armor,       // 胸甲：护甲 / 减伤
    Dodge,       // 步法：闪避窗口
    Magnet,      // 磁铁：拾取范围
    Xp,          // 笔记：经验获取
    Gold,        // 金币：货币获取
    Area,        // 爆炸：群战伤害
    Elite,       // 骷髅：精英 / 首领伤害
    Accuracy,    // 准星：命中精度
    Discount,    // 优惠券：商店 / 刷新折扣
    Barrier,     // 能量罩：护盾
    Slot,        // 齿轮：槽位 / 等级等杂项
    Count
};

struct StatIconDef {
    const char* key = "";    // 文件名（不含 .png）
    const char* label = "";  // 中文部位 / 属性名（无图标时的文字回退）
};

inline const StatIconDef* statIconTable() {
    static const StatIconDef kTable[static_cast<int>(StatIconId::Count)] = {
        {"speed", "移速"},
        {"range", "攻击范围"},
        {"vitality", "生命"},
        {"damage", "伤害"},
        {"rate", "攻速"},
        {"crit", "暴击率"},
        {"critmul", "暴击伤害"},
        {"armor", "护甲"},
        {"dodge", "闪避"},
        {"magnet", "拾取范围"},
        {"xp", "经验"},
        {"gold", "货币"},
        {"area", "群战"},
        {"elite", "精英伤害"},
        {"accuracy", "命中"},
        {"discount", "折扣"},
        {"barrier", "护盾"},
        {"slot", "槽位"},
    };
    return kTable;
}

inline int statIconCount() { return static_cast<int>(StatIconId::Count); }

inline StatIconId clampStatIcon(int index) {
    if (index < 0 || index >= statIconCount()) return StatIconId::Slot;
    return static_cast<StatIconId>(index);
}

inline const StatIconDef& statIconDef(StatIconId id) {
    return statIconTable()[static_cast<int>(clampStatIcon(static_cast<int>(id)))];
}

// 卡牌效果 → 主属性图标（按「最能代表这张卡」的字段优先匹配）
inline StatIconId statIconForEffect(const CardEffect& e) {
    if (e.dmgAdd != 0.0f || e.lowHpDmg != 0.0f) return StatIconId::Damage;
    if (e.rateAdd != 0.0f) return StatIconId::Rate;
    if (e.critMulAdd != 0.0f) return StatIconId::CritMul;
    if (e.critAdd != 0.0f) return StatIconId::Crit;
    if (e.accuracyAdd != 0.0f) return StatIconId::Accuracy;
    if (e.maxHp != 0.0f || e.healNow != 0.0f) return StatIconId::Vitality;
    if (e.shieldMax != 0.0f) return StatIconId::Barrier;
    if (e.dmgReduce != 0.0f) return StatIconId::Armor;
    if (e.windowAdd != 0.0f) return StatIconId::Dodge;
    if (e.xpAdd != 0.0f) return StatIconId::Xp;
    if (e.currencyAdd != 0.0f || e.goldNow != 0) return StatIconId::Gold;
    if (e.areaAdd != 0.0f) return StatIconId::Area;
    if (e.eliteAdd != 0.0f) return StatIconId::Elite;
    if (e.pickupRange != 0.0f) return StatIconId::Magnet;
    if (e.attackRange != 0.0f) return StatIconId::Range;
    if (e.shopDiscount != 0.0f || e.rerollDiscount != 0.0f) return StatIconId::Discount;
    if (e.shopLuck != 0.0f) return StatIconId::Crit;
    if (e.interest != 0.0f) return StatIconId::Gold;
    if (e.freeReroll != 0) return StatIconId::Slot;
    return StatIconId::Slot;
}

} // namespace kese
