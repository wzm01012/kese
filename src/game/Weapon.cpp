#include "game/Weapon.h"
#include <algorithm>

namespace kese {

float WeaponDef::burstDps() const {
    if (kind == WeaponKind::Beam) return damage;          // 激光的 damage 就是每秒伤害
    return damage * std::max(fireRate, 0.05f);
}

float WeaponDef::sustainedDps() const {
    const float burst = burstDps();
    if (kind == WeaponKind::Melee || magSize < 0) return burst;

    if (kind == WeaponKind::Beam) {
        const float drain = std::max(energyDrain, 0.01f);
        const float recover = std::max(energyRecover, 0.01f);
        const float fireTime = energyMax / drain;
        const float downTime = energyMax / recover + std::max(overheatLock, 0.0f);
        return burst * fireTime / (fireTime + downTime);
    }

    const float fireTime = static_cast<float>(std::max(magSize, 1)) / std::max(fireRate, 0.05f);
    return burst * fireTime / (fireTime + std::max(reloadTime, 0.0f));
}

WeaponDef weaponDef(WeaponId id, const GameParams& p) {
    WeaponDef d;
    d.id = id;

    switch (id) {
        case WeaponId::Rifle:
            d.name = "自动步枪";
            d.role = "中距离通用";
            d.kind = WeaponKind::Hitscan;
            d.damage = p.weaponDamage;
            d.fireRate = p.fireRate;
            d.magSize = p.magSize;
            d.reloadTime = p.reloadTime;
            d.spreadDeg = p.spreadDeg;
            d.recoilKickDeg = p.recoilKickDeg;
            d.range = 45.0f;
            d.tracerColor = glm::vec3(1.0f, 0.86f, 0.55f);
            break;

        case WeaponId::Cannon:
            d.name = "炮";
            d.role = "近距离群伤";
            d.kind = WeaponKind::Explosive;
            d.damage = p.cannonDamage;
            d.fireRate = p.cannonFireRate;
            d.magSize = p.cannonMagSize;
            d.reloadTime = p.cannonReloadTime;
            d.spreadDeg = p.cannonSpreadDeg;
            d.recoilKickDeg = p.cannonRecoilKickDeg;
            d.range = 40.0f;
            d.explosionRadius = p.cannonSplashRadius;
            d.splashDamage = p.cannonSplashDamage;
            d.tracerColor = glm::vec3(1.0f, 0.62f, 0.24f);
            break;

        case WeaponId::Knife:
            d.name = "刀";
            d.role = "贴身速攻";
            d.kind = WeaponKind::Melee;
            d.damage = p.knifeDamage;
            d.fireRate = p.knifeFireRate;
            d.magSize = -1;
            d.reloadTime = 0.0f;
            d.spreadDeg = 0.0f;
            d.recoilKickDeg = 0.0f;
            d.range = p.knifeRange;
            d.arcDeg = p.knifeArcDeg;
            d.tracerColor = glm::vec3(0.86f, 0.94f, 1.0f);
            break;

        case WeaponId::Laser:
            d.name = "激光枪";
            d.role = "持续光束";
            d.kind = WeaponKind::Beam;
            d.damage = p.laserDps;
            d.fireRate = 1.0f;
            d.magSize = 0;
            d.reloadTime = 0.0f;
            d.spreadDeg = 0.0f;
            d.recoilKickDeg = 0.0f;
            d.range = p.laserRange;
            d.energyMax = p.laserEnergyMax;
            d.energyDrain = p.laserEnergyDrain;
            d.energyRecover = p.laserEnergyRecover;
            d.overheatLock = p.laserOverheatLock;
            d.tracerColor = glm::vec3(0.35f, 0.92f, 1.0f);
            break;

        case WeaponId::Count:
            break;
    }
    return d;
}

} // namespace kese
