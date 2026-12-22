#include "game/Shop.h"
#include <algorithm>

namespace kese {

const EconomyTuning& economyTuning() {
    static const EconomyTuning kTuning;
    return kTuning;
}

int rerollPriceFor(int rerolls) {
    const EconomyTuning& t = economyTuning();
    const int idx = std::clamp(rerolls, 0, t.rerollPricesCount - 1);
    return t.rerollPrices[idx];
}

int cardRerollPriceFor(int rerolls) {
    const EconomyTuning& t = economyTuning();
    const int idx = std::clamp(rerolls, 0, t.cardRerollPricesCount - 1);
    return t.cardRerollPrices[idx];
}

int priceOfWeapon(WeaponId id) {
    (void)id;
    return economyTuning().weaponPrice;
}

int priceOfCard(const CardDef& def) {
    const EconomyTuning& t = economyTuning();
    const int rarity = std::clamp(def.rarity, 1, 3) - 1;
    return def.kind == CardKind::Mech ? t.mechPrice[rarity] : t.attrPrice[rarity];
}

} // namespace kese
