#pragma once
#include <string>
#include "core/Params.h"
#include "game/Run.h"
#include "game/Weapon.h"

namespace kese {

// ============================================================================
//  经济 / 商店数值
//  来源：GDD v0.8（docs/gdd-v0.8，a1bcc67）§3 商店随关卡成长 + §10 参数总表
//  所有经济与商店相关数字**只允许**出现在这里，后续调参改这一个文件即可。
// ============================================================================
struct EconomyTuning {
    // —— 掉落物「能量核心」 ——
    int xpPerCore = 16;             // 每个核心经验
    float currencyPerCore = 2.4f;   // 每个核心货币（v0.8：2 → 2.4，浮点累计取整）
    float magnetRadius = 6.5f;      // 进入这个半径自动吸附
    float collectRadius = 1.8f;     // 收进背包的距离
    float attractSpeed = 14.0f;     // 吸附初速（m/s）
    float lifetime = 45.0f;         // 存在时间
    float blinkTime = 4.0f;         // 消失前闪烁时间
    float dropJitter = 0.55f;       // 掉落点随机偏移
    int maxPickups = 40;            // 同屏核心上限，超出收入最早的

    // 每档敌人的核心数（首领不掉，避免通关瞬间满地捡）
    int coresGrunt = 1;
    int coresShooter = 1;
    int coresBomber = 1;
    int coresShield = 2;
    int coresElite = 6;
    int coresBoss = 0;

    // —— 开局 ——
    int startGold = 20;             // v0.8：40 → 20

    // —— 价格（GDD v0.8 §3.1）——
    // price = 基准价 × (1 + 8.5% × 已过节点数) × (1 - 商店折扣)
    int shopItemCount = 4;
    int priceCommon = 18;
    int priceRare = 30;
    int priceEpic = 48;
    int priceWeapon = 34;
    int priceConsumable = 14;
    float priceGrowthPerNode = 0.085f;

    // —— 品质权重（GDD v0.8 §3.2）：按层 62/32/6 → 45/40/15 → 30/42/28 ——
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

    // —— 刷新价（每次进店重置）——
    int rerollPrices[6] = {6, 10, 15, 22, 32, 46};
    int rerollPricesCount = 6;
    int cardRerollPrices[6] = {3, 5, 8, 12, 18, 26};   // 三选一刷新更便宜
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
