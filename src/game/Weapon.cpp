#include "game/Weapon.h"
#include <algorithm>

namespace kese {

// B 方案：T1–T3，倍率 [1, 1.7, 2.9]，不再有 T4
const float kTierMul[kMaxTier] = {1.0f, 1.7f, 2.9f};

float WeaponDef::burstDps() const {
    if (kind == WeaponKind::Beam) return damage;          // 激光的 damage 就是每秒伤害
    return damage * static_cast<float>(std::max(pellets, 1)) * std::max(fireRate, 0.05f);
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

float WeaponDef::damageAt(int tier) const {
    const int t = std::clamp(tier, 0, kMaxTier - 1);
    return damage * kTierMul[t];
}

WeaponDef weaponDef(WeaponId id, const GameParams& p) {
    WeaponDef d;
    d.id = id;

    switch (id) {
        case WeaponId::Rifle:
            // 战术步枪：手动瞄准主武器，数值跟随参数面板
            d.name = "战术步枪";
            d.role = "中距离通用 · 手动瞄准";
            d.area = false;
            d.kind = WeaponKind::Hitscan;
            d.sfx = Sfx::Rifle;
            d.damage = p.weaponDamage;
            d.fireRate = p.fireRate;
            d.magSize = p.magSize;
            d.reloadTime = p.reloadTime;
            d.spreadDeg = p.spreadDeg;
            d.recoilKickDeg = p.recoilKickDeg;
            d.range = 45.0f;
            d.baseDps = 22.0f;
            d.tracerColor = glm::vec3(1.0f, 0.86f, 0.55f);
            break;

        case WeaponId::Pistol:
            // 手枪：自动锁敌，稳定单体
            d.name = "手枪";
            d.role = "自动锁敌 · 稳定单体";
            d.area = false;
            d.kind = WeaponKind::Hitscan;
            d.sfx = Sfx::Rifle;
            d.damage = 9.0f;
            d.fireRate = 4.0f;
            d.magSize = 12;
            d.reloadTime = 1.0f;
            d.spreadDeg = 1.4f;
            d.recoilKickDeg = 0.30f;
            d.range = 40.0f;
            d.baseDps = 16.0f;
            d.tracerColor = glm::vec3(1.0f, 0.90f, 0.62f);
            break;

        case WeaponId::Shotgun:
            // 霰弹枪：近距离扇形多丸，群战强
            d.name = "霰弹枪";
            d.role = "近距离扇形 · 群战强";
            d.area = true;
            d.kind = WeaponKind::Hitscan;
            d.sfx = Sfx::Shotgun;
            d.damage = 8.0f;
            d.fireRate = 1.4f;
            d.magSize = 6;
            d.reloadTime = 2.0f;
            d.spreadDeg = 4.5f;
            d.recoilKickDeg = 1.2f;
            d.range = 18.0f;
            d.pellets = 7;
            d.baseDps = 34.0f;
            d.tracerColor = glm::vec3(1.0f, 0.72f, 0.42f);
            break;

        case WeaponId::Laser:
            // 激光枪：持续光束，单体最强，靠能量/过热限制
            d.name = "激光枪";
            d.role = "持续光束 · 单体最强";
            d.area = false;
            d.kind = WeaponKind::Beam;
            d.sfx = Sfx::Laser;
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
            d.baseDps = 34.0f;
            d.tracerColor = glm::vec3(0.35f, 0.92f, 1.0f);
            break;

        case WeaponId::Blade:
            // 振动刀：贴身速攻，不耗弹药
            d.name = "振动刀";
            d.role = "贴身速攻 · 不耗弹药";
            d.area = true;
            d.kind = WeaponKind::Melee;
            d.sfx = Sfx::Knife;
            d.damage = p.bladeDamage;
            d.fireRate = p.bladeFireRate;
            d.magSize = -1;
            d.reloadTime = 0.0f;
            d.spreadDeg = 0.0f;
            d.recoilKickDeg = 0.0f;
            d.range = p.bladeRange;
            d.arcDeg = p.bladeArcDeg;
            d.baseDps = 26.0f;
            d.tracerColor = glm::vec3(0.86f, 0.94f, 1.0f);
            break;

        case WeaponId::Tesla:
            // 电磁枪：连锁电击，清群
            d.name = "电磁枪";
            d.role = "连锁电击 · 清群";
            d.area = true;
            d.kind = WeaponKind::Hitscan;
            d.sfx = Sfx::Tesla;
            d.damage = 15.6f;
            d.fireRate = 3.2f;
            d.magSize = 20;
            d.reloadTime = 1.4f;
            d.spreadDeg = 2.0f;
            d.recoilKickDeg = 0.35f;
            d.range = 28.0f;
            d.chain = 2;
            d.baseDps = 22.0f;
            d.tracerColor = glm::vec3(0.55f, 0.85f, 1.0f);
            break;

        case WeaponId::Grenade:
            // 榴弹发射器：范围爆炸，对群极强，弹药少换弹慢
            d.name = "榴弹发射器";
            d.role = "范围爆炸 · 对群极强";
            d.area = true;
            d.kind = WeaponKind::Explosive;
            d.sfx = Sfx::Cannon;
            d.damage = p.grenadeDamage;
            d.fireRate = p.grenadeFireRate;
            d.magSize = p.grenadeMagSize;
            d.reloadTime = p.grenadeReloadTime;
            d.spreadDeg = p.grenadeSpreadDeg;
            d.recoilKickDeg = p.grenadeRecoilKickDeg;
            d.range = 40.0f;
            d.explosionRadius = p.grenadeSplashRadius;
            d.splashDamage = p.grenadeSplashDamage;
            d.baseDps = 30.0f;
            d.tracerColor = glm::vec3(1.0f, 0.62f, 0.24f);
            break;

        case WeaponId::Drone:
            // 无人机：自动跟随射击，最安全但单体最低
            d.name = "无人机";
            d.role = "自动跟随 · 最安全";
            d.area = false;
            d.kind = WeaponKind::Hitscan;
            d.sfx = Sfx::Drone;
            d.damage = 7.1f;
            d.fireRate = 4.5f;
            d.magSize = 30;
            d.reloadTime = 1.8f;
            d.spreadDeg = 1.6f;
            d.recoilKickDeg = 0.0f;
            d.range = 34.0f;
            d.baseDps = 14.0f;
            d.tracerColor = glm::vec3(0.62f, 1.0f, 0.78f);
            break;

        case WeaponId::Count:
            break;
    }
    return d;
}

} // namespace kese
