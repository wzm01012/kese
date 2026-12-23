#pragma once
#include <string>
#include "core/Params.h"
#include "game/Run.h"
#include "game/Weapon.h"

namespace kese {

// ============================================================================
//  经济 / 商店数值
//  来源：GDD v0.9（docs/GDD_v0.9.md，97d439d）§5 商店降价 + §1.2 掉落份额
//  所有经济与商店相关数字**只允许**出现在这里，后续调参改这一个文件即可。
// ============================================================================
struct EconomyTuning {
    // —— 掉落物「能量核心」 ——
    // V1.5：提高击杀收益（经验 24 → 40，货币 3.4 → 5.0），升级与购物节奏更快
    int xpPerCore = 40;             // 每个核心经验
    float currencyPerCore = 5.0f;   // 每个核心货币（浮点累计后取整）
    float magnetRadius = 6.5f;      // 进入这个半径自动吸附
    float collectRadius = 1.8f;     // 收进背包的距离
    float attractSpeed = 14.0f;     // 吸附初速（m/s）
    float lifetime = 45.0f;         // 存在时间
    float blinkTime = 4.0f;         // 消失前闪烁时间
    float dropJitter = 0.55f;       // 掉落点随机偏移
    int maxPickups = 40;            // 同屏核心上限，超出收入最早的

    // GDD v1.0 §2：掉落改为「每节点整数核心数」，引擎按 cores ÷ 本节点预算折算成每杀核心率，
    // 不再使用「每杀掉落份额」（v0.9 的 0.045 会让首店只掉 2 个核心）。合计 165，期望实收 152。
    int nodeCores[19] = {6, 6, 6, 6, 5, 8,   9, 9, 9, 9, 8, 11,   12, 12, 12, 12, 11, 14,   0};
    float coreCollectRate = 0.92f;  // 吸附/拾取成功率基准（只用于设计口径与验收估算）

    // —— 开局 ——
    int startGold = 29;   // GDD v1.0：20 → 29（首店能买 2–3 件）

    // —— 价格（GDD v1.0 §3）——
    // price = 基准价 × (1 + 7.6% × 已过节点数) × (1 - 商店折扣)；第 1 店 ×1.076、第 18 店 ×2.368
    int shopItemCount = 4;
    int priceCommon = 15;
    int priceRare = 24;
    int priceEpic = 40;
    int priceWeapon = 28;
    int priceConsumable = 12;
    float priceGrowthPerNode = 0.076f;
    float refundFrac = 0.30f;       // 异名替换分解返还 30% 售价（最少 1）

    // —— 品质权重（v0.9 沿用 v0.8）：按层 62/32/6 → 45/40/15 → 30/42/28 ——
    float quality[3][3] = {
        {62.0f, 32.0f, 6.0f},
        {45.0f, 40.0f, 15.0f},
        {30.0f, 42.0f, 28.0f},
    };
    // 每次刷新：普通 -7 / 稀有 +5 / 史诗 +2，每次进店最多累计 3 次
    float qualityRerollStep[3] = {-7.0f, 5.0f, 2.0f};
    int qualityRerollCap = 3;

    // —— 商店货架构成（GDD v0.8 §4.5）：道具 50 / 武器 24 / 机制 8 / 消耗 18 ——
    float shopMixItem = 50.0f;
    float shopMixWeapon = 24.0f;
    float shopMixMech = 8.0f;
    float shopMixConsumable = 18.0f;

    // —— 升级三选一（GDD v0.8 §10 roll）：道具 55 / 武器 25 / 机制 20 ——
    float rollItem = 55.0f;
    float rollWeapon = 25.0f;
    float rollMech = 20.0f;

    // —— 刷新价（每次进店重置，v0.9 降价 -20%）——
    int rerollPrices[6] = {5, 8, 12, 18, 26, 38};
    int rerollPricesCount = 6;
    int cardRerollPrices[6] = {3, 4, 7, 10, 15, 22};   // 三选一刷新更便宜（-15%）
    int cardRerollPricesCount = 6;
    int cardRerollMaxPerLevel = 2;

    // —— 消耗品「应急修复」 ——
    int supplyHeal = 40;
};

const EconomyTuning& economyTuning();

enum class ShopItemKind { Item, Weapon, Mech, Supply };

struct ShopItem {
    ShopItemKind kind = ShopItemKind::Item;
    int weaponId = -1;
    int tier = 0;          // 武器：货架阶数（V1.5：购买即按此阶入槽）
    const CardDef* def = nullptr;
    int price = 0;
    int rarity = 1;
    bool sold = false;
    int action = 0;        // 武器：0 装填空槽 / 1 升阶 / 2 需选替换
    int targetSlot = -1;   // 武器：升阶所在槽
    std::string name;
    std::string desc;
};

// —— 品质权重与价格 ——
struct QualityWeights {
    float normal = 62.0f;
    float rare = 32.0f;
    float epic = 6.0f;
};

// 层数（0 起的 zone）+ 本次进店已刷新次数 + 幸运齿轮偏移
QualityWeights shopQualityWeights(int zone, int rerolls, float luck);
int priceOfRarity(int rarity, int nodesPassed, float discount);
int priceOfWeapon(int nodesPassed, float discount);
int costOfSupply(int nodesPassed, float discount);
int priceOfCard(const CardDef& def, int nodesPassed, float discount);

// 第 n 次刷新（n 从 0 开始）的价格
int rerollPriceFor(int rerolls, float discount = 0.0f);
int cardRerollPriceFor(int rerolls);

} // namespace kese
