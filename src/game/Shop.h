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
    // V1.6：改为 Brotato 式「每只怪必掉 1 份材料」，经验/货币的具体数值在
    // Run.cpp 的 EnemyArchetype 表里（突袭体 8 经验 / 1 货币，首领 260 / 45）。
    float magnetRadius = 6.5f;      // 进入这个半径自动吸附
    float collectRadius = 1.8f;     // 收进背包的距离
    float attractSpeed = 14.0f;     // 吸附初速（m/s）
    float lifetime = 45.0f;         // 存在时间
    float blinkTime = 4.0f;         // 消失前闪烁时间
    float dropJitter = 0.55f;       // 掉落点随机偏移
    int maxPickups = 40;            // 同屏核心上限，超出收入最早的
    float dropCollectRate = 0.92f;  // 吸附/拾取成功率基准（只用于设计口径与验收估算）

    // —— 波次节奏（V1.6，Brotato 参照）——
    // 波末三段：波次结算 → 升级属性选择 → 商店；结算面板按此秒数自动推进
    float settleAutoSeconds = 4.0f;

    // —— 开局 ——
    int startGold = 20;   // V1.8 经济重平衡：29 → 20（单只货币下调，首店仍能买 1.5–3 件）

    // —— 价格（GDD v1.0 §3 / V1.8 重平衡）——
    // price = 基准价 × (1 + 7.6% × 已过波次数) × (1 - 商店折扣)；第 1 店 ×1.076、第 9 店 ×1.684
    // V1.8：产出与价格两头一起收（gold 0.7 / 8 / 28 对应 12 / 19 / 32 / 24 / 10），避免只砍一头
    int shopItemCount = 4;
    int priceCommon = 12;
    int priceRare = 19;
    int priceEpic = 32;
    int priceLegendary = 46;   // V1.10.4：红档（传说）售价，明显高于史诗
    int priceWeapon = 24;
    int priceConsumable = 10;
    float priceGrowthPerNode = 0.076f;
    float refundFrac = 0.30f;       // 异名替换分解返还 30% 售价（最少 1）

    // —— 品质权重（V1.10.4 四档）：按层 62/28/8/2 → 45/35/15/5 → 30/38/24/8 ——
    // 红档（第 4 列）每层 2% / 5% / 8%，保证“不烂大街”
    float quality[3][4] = {
        {62.0f, 28.0f, 8.0f, 2.0f},
        {45.0f, 35.0f, 15.0f, 5.0f},
        {30.0f, 38.0f, 24.0f, 8.0f},
    };
    // 每次刷新：普通 -7 / 精良 +3 / 史诗 +3 / 传说 +1，每次进店最多累计 3 次
    float qualityRerollStep[4] = {-7.0f, 3.0f, 3.0f, 1.0f};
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
    bool locked = false;   // V1.10.6：玩家锁定 → 跨回合保留在货架上（价格冻结）
    int action = 0;        // 武器：0 装填空槽 / 1 升阶 / 2 需选替换
    int targetSlot = -1;   // 武器：升阶所在槽
    std::string name;
    std::string desc;
};

// —— 品质权重与价格 ——
struct QualityWeights {
    float normal = 62.0f;     // 白 · 普通
    float rare = 28.0f;       // 紫 · 精良
    float epic = 8.0f;        // 金 · 史诗
    float legendary = 2.0f;   // 红 · 传说
};

// 层数（0 起的 zone）+ 本次进店已刷新次数 + 幸运齿轮偏移
QualityWeights shopQualityWeights(int zone, int rerolls, float luck);
int priceOfRarity(int rarity, int nodesPassed, float discount);
// 武器售价按阶数上浮：T1–T4 → ×1.00 / ×1.45 / ×2.00 / ×2.75
int priceOfWeapon(int nodesPassed, float discount = 0.0f, int tier = 0);
int costOfSupply(int nodesPassed, float discount);
int priceOfCard(const CardDef& def, int nodesPassed, float discount);

// 第 n 次刷新（n 从 0 开始）的价格
int rerollPriceFor(int rerolls, float discount = 0.0f);
int cardRerollPriceFor(int rerolls);

} // namespace kese
