#pragma once
#include <string>
#include "core/Params.h"
#include "game/Run.h"
#include "game/Weapon.h"

namespace kese {

// ============================================================================
//  经济 / 商店数值
//  来源：GDD v0.6（docs/GDD_v0.6.md，分支 docs/gdd-v0.6，a4f7907）+ V1.2 占位值
//  ⚠ GDD v0.7（docs/gdd-v0.7）尚未推送：磁吸半径 6.5m 与升级刷新曲线 4/6/9/13/20
//    按用户给定占位值，集中在下面这张表，v0.7 到位后只改这里。
//  所有经济与商店相关数字**只允许**出现在这里，后续调参改这一个文件即可。
// ============================================================================
struct EconomyTuning {
    // —— 掉落物「能量核心」 ——
    int xpPerCore = 16;            // 每个核心经验
    int currencyPerCore = 3;       // 每个核心货币（经验 : 货币 ≈ 5.3 : 1）
    float magnetRadius = 6.5f;     // 进入这个半径自动吸附（V1.2：3.5 → 6.5，占位待 GDD v0.7）
    float collectRadius = 1.8f;    // 收进背包的距离
    float attractSpeed = 14.0f;    // 吸附初速（m/s，GDD v0.7：11 → 14）
    float lifetime = 45.0f;        // 存在时间
    float blinkTime = 4.0f;        // 消失前闪烁时间
    float dropJitter = 0.55f;      // 掉落点随机偏移
    int maxPickups = 40;           // 同屏核心上限，超出收入最早的（GDD v0.7 §1.3）

    // 每档敌人的核心数（首领不掉，避免通关瞬间满地捡）
    int coresGrunt = 1;
    int coresShooter = 1;
    int coresBomber = 1;
    int coresShield = 2;
    int coresElite = 6;
    int coresBoss = 0;

    // —— 商店 ——
    int shopItemCount = 4;
    int weaponPrice = 68;                    // 武器统一 68
    int attrPrice[3] = {40, 60, 88};         // 属性卡 普通/稀有/史诗
    int mechPrice[3] = {40, 60, 88};         // 机制卡 稀有/史诗
    int supplyPrice = 32;                    // 应急修复
    int supplyHeal = 40;                     // 回复量
    int rerollPrices[6] = {8, 12, 18, 27, 40, 60};   // 第 1..6+ 次刷新价
    int rerollPricesCount = 6;

    // 升级三选一刷新：比商店便宜、同样递增、每次升级重置；每次升级最多 2 次（GDD v0.7 §3）
    int cardRerollPrices[6] = {4, 6, 9, 13, 20, 28};
    int cardRerollPricesCount = 6;
    int cardRerollMaxPerLevel = 2;

    // 抽卡权重（百分比，累计 100）
    float weightWeapon = 32.0f;
    float weightAttr = 45.0f;
    float weightMech = 20.0f;
    float weightSupply = 3.0f;
};

const EconomyTuning& economyTuning();

enum class ShopItemKind { Weapon, Attr, Mech, Supply };

struct ShopItem {
    ShopItemKind kind = ShopItemKind::Attr;
    int weaponId = -1;
    const CardDef* def = nullptr;
    int price = 0;
    int rarity = 1;
    bool sold = false;
    std::string name;
    std::string desc;
};

// 第 n 次刷新（n 从 0 开始）的价格
int rerollPriceFor(int rerolls);
int cardRerollPriceFor(int rerolls);
int priceOfWeapon(WeaponId id);
int priceOfCard(const CardDef& def);

} // namespace kese
