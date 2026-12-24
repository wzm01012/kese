#include "game/Shop.h"
#include <algorithm>
#include <cmath>

namespace kese {

const EconomyTuning& economyTuning() {
    static const EconomyTuning kTuning;
    return kTuning;
}

QualityWeights shopQualityWeights(int zone, int rerolls, float luck) {
    const EconomyTuning& t = economyTuning();
    const int z = std::clamp(zone, 0, 2);
    // 幸运齿轮：品质权重 +8（普通 → 精良），每层 8 点，最多 3 层
    const float luckShift = std::clamp(luck, 0.0f, 24.0f);
    const float steps = static_cast<float>(std::clamp(rerolls, 0, t.qualityRerollCap));

    QualityWeights w;
    w.normal = t.quality[z][0] + t.qualityRerollStep[0] * steps - luckShift;
    w.rare = t.quality[z][1] + t.qualityRerollStep[1] * steps + luckShift;
    w.epic = t.quality[z][2] + t.qualityRerollStep[2] * steps;
    w.legendary = t.quality[z][3] + t.qualityRerollStep[3] * steps;
    w.normal = std::max(0.0f, w.normal);
    w.rare = std::max(0.0f, w.rare);
    w.epic = std::max(0.0f, w.epic);
    w.legendary = std::max(0.0f, w.legendary);
    return w;
}

int priceOfRarity(int rarity, int nodesPassed, float discount) {
    const EconomyTuning& t = economyTuning();
    int base = t.priceCommon;
    switch (std::clamp(rarity, 1, 4)) {
        case 2: base = t.priceRare; break;
        case 3: base = t.priceEpic; break;
        case 4: base = t.priceLegendary; break;
        default: base = t.priceCommon; break;
    }
    const float scale = 1.0f + t.priceGrowthPerNode * static_cast<float>(std::max(nodesPassed, 0));
    const float dis = std::clamp(discount, 0.0f, 0.32f);
    return std::max(1, static_cast<int>(std::lround(static_cast<double>(base) * scale * (1.0f - dis))));
}

int priceOfWeapon(int nodesPassed, float discount, int tier) {
    const EconomyTuning& t = economyTuning();
    // 阶数越高卖得越贵：T4（红档）约 2.75 倍基准价，买它要攒钱
    static const float kTierPrice[kMaxTier] = {1.00f, 1.45f, 2.00f, 2.75f};
    const float tierMul = kTierPrice[std::clamp(tier, 0, kMaxTier - 1)];
    const float scale = 1.0f + t.priceGrowthPerNode * static_cast<float>(std::max(nodesPassed, 0));
    const float dis = std::clamp(discount, 0.0f, 0.32f);
    return std::max(1, static_cast<int>(std::lround(static_cast<double>(t.priceWeapon) * tierMul * scale *
                                                    (1.0f - dis))));
}

int costOfSupply(int nodesPassed, float discount) {
    const EconomyTuning& t = economyTuning();
    const float scale = 1.0f + t.priceGrowthPerNode * static_cast<float>(std::max(nodesPassed, 0));
    const float dis = std::clamp(discount, 0.0f, 0.32f);
    return std::max(1, static_cast<int>(std::lround(static_cast<double>(t.priceConsumable) * scale * (1.0f - dis))));
}

int priceOfCard(const CardDef& def, int nodesPassed, float discount) {
    return priceOfRarity(def.rarity, nodesPassed, discount);
}

int rerollPriceFor(int rerolls, float discount) {
    const EconomyTuning& t = economyTuning();
    const int idx = std::clamp(rerolls, 0, t.rerollPricesCount - 1);
    const float dis = std::clamp(discount, 0.0f, 0.45f);
    return std::max(1, static_cast<int>(std::floor(static_cast<double>(t.rerollPrices[idx]) * (1.0f - dis) + 1.0e-6)));
}

int cardRerollPriceFor(int rerolls) {
    const EconomyTuning& t = economyTuning();
    const int idx = std::clamp(rerolls, 0, t.cardRerollPricesCount - 1);
    return t.cardRerollPrices[idx];
}

} // namespace kese
