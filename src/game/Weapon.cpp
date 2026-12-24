#include "game/Weapon.h"
#include <algorithm>

namespace kese {

// V1.10.4：T1–T4，累计倍率 [1, 1.7, 2.9, 4.4]；实际数值读四阶表，倍率只用于 UI 展示
const float kTierMul[kMaxTier] = {1.0f, 1.7f, 2.9f, 4.4f};

namespace {

// GDD v0.9 §3：每把武器 ×4 阶的逐项数值。前两阶 DPS 乘积固定 ≈×1.7，
// 第三阶（红档）再乘 ≈×1.55，但倍率拆到不同参数（穿透/连锁/弹丸/架数/扇角），
// 保证“手感”变化而不只是数字变大。
struct TierRow {
    float damage = 10.0f;
    float rate = 5.0f;
    int mag = 24;
    float spread = 0.9f;
    float recoilMul = 1.0f;
    int pellets = 1;
    int chain = 0;
    float chainFalloff = 0.7f;
    float paralyze = 0.0f;
    float arcDeg = 0.0f;
    float range = 45.0f;
    int pierce = 0;
    int drones = 1;
    float critAdd = 0.0f;
    float knockback = 0.0f;
    float beamWidth = 0.06f;
    float energyRecover = 0.0f;
    float splashDamage = 0.0f;
    float explosionRadius = 0.0f;
    float reloadTime = 1.1f;
    bool markWeak = false;
    bool secondBurst = false;
    float energyOnSwing = 0.0f;
    bool doubleWield = false;
};

const TierRow kRows[kWeaponCount][kMaxTier] = {
    // 战术步枪 T1–T4：伤害 10→28.5，射速 5.0→8.2，T3 穿透 1 体，T4 穿透 2 体
    {
        {10.0f, 5.00f, 24, 0.90f, 1.00f, 1, 0, 0.70f, 0.0f, 0.0f, 45.0f, 0, 1, 0.0f, 0.0f, 0.06f, 0.0f, 0.0f, 0.0f, 1.10f},
        {13.7f, 6.20f, 27, 0.90f, 0.80f, 1, 0, 0.70f, 0.0f, 0.0f, 45.0f, 0, 1, 0.0f, 0.0f, 0.06f, 0.0f, 0.0f, 0.0f, 1.05f},
        {19.6f, 7.45f, 30, 0.90f, 0.80f, 1, 0, 0.70f, 0.0f, 0.0f, 45.0f, 1, 1, 0.0f, 0.0f, 0.06f, 0.0f, 0.0f, 0.0f, 1.00f},
        {28.5f, 8.20f, 34, 0.85f, 0.72f, 1, 0, 0.70f, 0.0f, 0.0f, 48.0f, 2, 1, 0.0f, 0.0f, 0.06f, 0.0f, 0.0f, 0.0f, 0.95f},
    },
    // 手枪：T2 暴击 +5%，T3 双持（弹匣 18），T4 暴击 +10% / 弹匣 22
    {
        {6.50f, 4.20f, 12, 1.40f, 1.00f, 1, 0, 0.70f, 0.0f, 0.0f, 40.0f, 0, 1, 0.00f, 0.0f, 0.06f, 0.0f, 0.0f, 0.0f, 1.00f},
        {8.80f, 5.30f, 12, 1.30f, 1.00f, 1, 0, 0.70f, 0.0f, 0.0f, 40.0f, 0, 1, 0.05f, 0.0f, 0.06f, 0.0f, 0.0f, 0.0f, 0.95f},
        {11.6f, 6.80f, 18, 1.20f, 1.00f, 1, 0, 0.70f, 0.0f, 0.0f, 40.0f, 0, 1, 0.05f, 0.0f, 0.06f, 0.0f, 0.0f, 0.0f, 0.90f, false, false, 0.0f, true},
        {15.8f, 7.80f, 22, 1.15f, 1.00f, 1, 0, 0.70f, 0.0f, 0.0f, 42.0f, 0, 1, 0.10f, 0.0f, 0.06f, 0.0f, 0.0f, 0.0f, 0.85f, false, false, 0.0f, true},
    },
    // 霰弹枪：6→9→12→16 弹丸，散布收紧，T3 击退，T4 击退 2.2m
    {
        {9.0f, 1.40f, 6, 6.0f, 1.00f, 6, 0, 0.70f, 0.0f, 0.0f, 18.0f, 0, 1, 0.0f, 0.0f, 0.06f, 0.0f, 0.0f, 0.0f, 2.00f},
        {10.0f, 1.45f, 6, 5.0f, 1.00f, 9, 0, 0.70f, 0.0f, 0.0f, 18.0f, 0, 1, 0.0f, 0.0f, 0.06f, 0.0f, 0.0f, 0.0f, 1.90f},
        {12.0f, 1.55f, 7, 3.8f, 1.00f, 12, 0, 0.70f, 0.0f, 0.0f, 19.0f, 0, 1, 0.0f, 1.60f, 0.06f, 0.0f, 0.0f, 0.0f, 1.80f},
        {13.6f, 1.62f, 8, 3.4f, 1.00f, 16, 0, 0.70f, 0.0f, 0.0f, 20.0f, 0, 1, 0.0f, 2.20f, 0.06f, 0.0f, 0.0f, 0.0f, 1.70f},
    },
    // 激光枪：束宽 0.06→0.17 是割草关键，T2 回能 +20%，T3 贯穿 3 体，T4 贯穿 4 体
    {
        {77.0f, 1.0f, 0, 0.0f, 0.0f, 1, 0, 0.70f, 0.0f, 0.0f, 45.0f, 0, 1, 0.0f, 0.0f, 0.060f, 26.0f, 0.0f, 0.0f, 0.0f},
        {131.0f, 1.0f, 0, 0.0f, 0.0f, 1, 0, 0.70f, 0.0f, 0.0f, 45.0f, 0, 1, 0.0f, 0.0f, 0.090f, 31.2f, 0.0f, 0.0f, 0.0f},
        {223.0f, 1.0f, 0, 0.0f, 0.0f, 1, 0, 0.70f, 0.0f, 0.0f, 45.0f, 3, 1, 0.0f, 0.0f, 0.130f, 36.0f, 0.0f, 0.0f, 0.0f},
        {356.0f, 1.0f, 0, 0.0f, 0.0f, 1, 0, 0.70f, 0.0f, 0.0f, 48.0f, 4, 1, 0.0f, 0.0f, 0.170f, 40.0f, 0.0f, 0.0f, 0.0f},
    },
    // 振动刀：扇角 65→115°，射程变长，T3 挥砍回 4 能，T4 回 6 能
    {
        {30.0f, 2.00f, -1, 0.0f, 0.0f, 1, 0, 0.70f, 0.0f, 65.0f, 2.60f, 0, 1, 0.0f, 0.0f, 0.06f, 0.0f, 0.0f, 0.0f, 0.0f},
        {40.0f, 2.55f, -1, 0.0f, 0.0f, 1, 0, 0.70f, 0.0f, 80.0f, 2.90f, 0, 1, 0.0f, 0.0f, 0.06f, 0.0f, 0.0f, 0.0f, 0.0f},
        {60.0f, 2.90f, -1, 0.0f, 0.0f, 1, 0, 0.70f, 0.0f, 100.0f, 3.10f, 0, 1, 0.0f, 0.0f, 0.06f, 0.0f, 0.0f, 0.0f, 0.0f, false, false, 4.0f, false},
        {82.0f, 3.25f, -1, 0.0f, 0.0f, 1, 0, 0.70f, 0.0f, 115.0f, 3.30f, 0, 1, 0.0f, 0.0f, 0.06f, 0.0f, 0.0f, 0.0f, 0.0f, false, false, 6.0f, false},
    },
    // 电磁枪：连锁 2→7，衰减 15%→6%，T2/T3/T4 带麻痹
    {
        {15.6f, 3.20f, 20, 2.0f, 1.00f, 1, 2, 0.85f, 0.0f, 0.0f, 28.0f, 0, 1, 0.0f, 0.0f, 0.06f, 0.0f, 0.0f, 0.0f, 1.40f},
        {26.5f, 3.20f, 24, 1.8f, 1.00f, 1, 3, 0.88f, 0.3f, 0.0f, 28.0f, 0, 1, 0.0f, 0.0f, 0.06f, 0.0f, 0.0f, 0.0f, 1.30f},
        {45.0f, 3.20f, 28, 1.6f, 1.00f, 1, 5, 0.92f, 0.5f, 0.0f, 30.0f, 0, 1, 0.0f, 0.0f, 0.06f, 0.0f, 0.0f, 0.0f, 1.20f},
        {69.0f, 3.30f, 32, 1.4f, 1.00f, 1, 7, 0.94f, 0.7f, 0.0f, 32.0f, 0, 1, 0.0f, 0.0f, 0.06f, 0.0f, 0.0f, 0.0f, 1.10f},
    },
    // 榴弹：半径 3.4→5.6，T3/T4 二段爆
    {
        {62.0f, 1.10f, 4, 1.1f, 1.00f, 1, 0, 0.70f, 0.0f, 0.0f, 40.0f, 0, 1, 0.0f, 0.0f, 0.06f, 0.0f, 26.0f, 3.4f, 2.60f},
        {92.0f, 1.25f, 4, 1.0f, 0.95f, 1, 0, 0.70f, 0.0f, 0.0f, 40.0f, 0, 1, 0.0f, 0.0f, 0.06f, 0.0f, 40.0f, 4.0f, 2.40f},
        {150.0f, 1.32f, 5, 1.0f, 0.90f, 1, 0, 0.70f, 0.0f, 0.0f, 42.0f, 0, 1, 0.0f, 0.0f, 0.06f, 0.0f, 64.0f, 4.8f, 2.20f, false, true},
        {215.0f, 1.44f, 6, 0.9f, 0.85f, 1, 0, 0.70f, 0.0f, 0.0f, 44.0f, 0, 1, 0.0f, 0.0f, 0.06f, 0.0f, 88.0f, 5.6f, 2.00f, false, true},
    },
    // 无人机：1→4 架，T3/T4 标记弱点
    {
        {3.11f, 4.50f, 30, 1.6f, 0.0f, 1, 0, 0.70f, 0.0f, 0.0f, 34.0f, 0, 1, 0.0f, 0.0f, 0.06f, 0.0f, 0.0f, 0.0f, 1.80f},
        {2.70f, 4.50f, 30, 1.6f, 0.0f, 1, 0, 0.70f, 0.0f, 0.0f, 34.0f, 0, 2, 0.0f, 0.0f, 0.06f, 0.0f, 0.0f, 0.0f, 1.70f},
        {3.11f, 4.50f, 30, 1.6f, 0.0f, 1, 0, 0.70f, 0.0f, 0.0f, 34.0f, 0, 3, 0.0f, 0.0f, 0.06f, 0.0f, 0.0f, 0.0f, 1.60f, true},
        {3.55f, 4.60f, 34, 1.5f, 0.0f, 1, 0, 0.70f, 0.0f, 0.0f, 36.0f, 0, 4, 0.0f, 0.0f, 0.06f, 0.0f, 0.0f, 0.0f, 1.50f, true},
    },
};

} // namespace

float WeaponDef::burstDps() const {
    if (kind == WeaponKind::Beam) return damage;          // 激光的 damage 就是每秒伤害
    const int shots = std::max(drones, 1);
    return damage * static_cast<float>(std::max(pellets, 1)) * std::max(fireRate, 0.05f) *
           static_cast<float>(shots);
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

float WeaponDef::damageAt(int t) const {
    return tierDamage[std::clamp(t, 0, kMaxTier - 1)];
}

float WeaponDef::tierRatio(WeaponId id, int fromTier, const GameParams& params) {
    const int a = std::clamp(fromTier, 0, kMaxTier - 2);
    const WeaponDef lo = weaponDefAt(id, a, params);
    const WeaponDef hi = weaponDefAt(id, a + 1, params);
    const float d0 = std::max(lo.burstDps(), 0.001f);
    return hi.burstDps() / d0;
}

WeaponDef weaponDefAt(WeaponId id, int tier, const GameParams& p) {
    WeaponDef d;
    d.id = id;
    d.tier = std::clamp(tier, 0, kMaxTier - 1);

    // —— 不随阶数变化的基础信息 ——
    switch (id) {
        case WeaponId::Rifle:
            d.name = "战术步枪";
            d.role = "中距离通用 · 手动瞄准";
            d.area = false;
            d.kind = WeaponKind::Hitscan;
            d.sfx = Sfx::Rifle;
            d.tracerColor = glm::vec3(1.0f, 0.86f, 0.55f);
            break;
        case WeaponId::Pistol:
            d.name = "手枪";
            d.role = "自动锁敌 · 稳定单体";
            d.area = false;
            d.kind = WeaponKind::Hitscan;
            d.sfx = Sfx::Rifle;
            d.tracerColor = glm::vec3(1.0f, 0.90f, 0.62f);
            break;
        case WeaponId::Shotgun:
            d.name = "霰弹枪";
            d.role = "近距离扇形 · 群战强";
            d.area = true;
            d.kind = WeaponKind::Hitscan;
            d.sfx = Sfx::Shotgun;
            d.tracerColor = glm::vec3(1.0f, 0.72f, 0.42f);
            break;
        case WeaponId::Laser:
            d.name = "激光枪";
            d.role = "持续光束 · 单体最强";
            d.area = false;
            d.kind = WeaponKind::Beam;
            d.sfx = Sfx::Laser;
            d.range = p.laserRange;
            d.energyMax = p.laserEnergyMax;
            d.energyDrain = p.laserEnergyDrain;
            d.overheatLock = p.laserOverheatLock;
            d.tracerColor = glm::vec3(0.35f, 0.92f, 1.0f);
            break;
        case WeaponId::Blade:
            d.name = "振动刀";
            d.role = "贴身速攻 · 不耗弹药";
            d.area = true;
            d.kind = WeaponKind::Melee;
            d.sfx = Sfx::Knife;
            d.tracerColor = glm::vec3(0.86f, 0.94f, 1.0f);
            break;
        case WeaponId::Tesla:
            d.name = "电磁枪";
            d.role = "连锁电击 · 清群";
            d.area = true;
            d.kind = WeaponKind::Hitscan;
            d.sfx = Sfx::Tesla;
            d.tracerColor = glm::vec3(0.55f, 0.85f, 1.0f);
            break;
        case WeaponId::Grenade:
            d.name = "榴弹发射器";
            d.role = "范围爆炸 · 对群极强";
            d.area = true;
            d.kind = WeaponKind::Explosive;
            d.sfx = Sfx::Cannon;
            d.tracerColor = glm::vec3(1.0f, 0.62f, 0.24f);
            break;
        case WeaponId::Drone:
            d.name = "无人机";
            d.role = "自动跟随 · 最安全";
            d.area = false;
            d.kind = WeaponKind::Hitscan;
            d.sfx = Sfx::Drone;
            d.tracerColor = glm::vec3(0.62f, 1.0f, 0.78f);
            break;
        case WeaponId::Count:
            break;
    }

    const int idx = std::clamp(static_cast<int>(id), 0, kWeaponCount - 1);
    const TierRow& r = kRows[idx][d.tier];
    d.damage = r.damage;
    d.fireRate = r.rate;
    d.magSize = r.mag;
    d.spreadDeg = r.spread;
    d.reloadTime = r.reloadTime;
    d.pellets = r.pellets;
    d.chain = r.chain;
    d.chainFalloff = r.chainFalloff;
    d.paralyze = r.paralyze;
    d.arcDeg = r.arcDeg;
    d.range = r.range;
    d.pierce = r.pierce;
    d.drones = r.drones;
    d.critAdd = r.critAdd;
    d.knockback = r.knockback;
    d.beamWidth = r.beamWidth;
    d.markWeak = r.markWeak;
    d.secondBurst = r.secondBurst;
    d.energyOnSwing = r.energyOnSwing;
    d.doubleWield = r.doubleWield;
    d.splashDamage = r.splashDamage;
    d.explosionRadius = r.explosionRadius;
    if (r.energyRecover > 0.0f) d.energyRecover = r.energyRecover;

    // 后坐力：三阶表只给倍率，T1 的基准仍跟随参数面板（热重载）
    float baseKick = p.recoilKickDeg;
    switch (id) {
        case WeaponId::Pistol: baseKick = 0.30f; break;
        case WeaponId::Shotgun: baseKick = 1.20f; break;
        case WeaponId::Tesla: baseKick = 0.35f; break;
        case WeaponId::Grenade: baseKick = p.grenadeRecoilKickDeg; break;
        default: break;
    }
    d.recoilKickDeg = baseKick * r.recoilMul;

    // 三阶绝对伤害表（damageAt 查这张表，UI 与伤害结算共用）
    for (int t = 0; t < kMaxTier; ++t) {
        d.tierDamage[t] = kRows[idx][t].damage;
        d.tierMag[t] = kRows[idx][t].mag;
    }

    // 参数面板热重载：面板里的六项可调参数仍是「T1 基准」，其余阶按三阶表比例缩放
    auto scaleOf = [](float param, float t1) { return param / std::max(t1, 1.0e-4f); };
    switch (id) {
        case WeaponId::Rifle: {
            const float ds = scaleOf(p.weaponDamage, 10.0f);
            d.damage = r.damage * ds;
            d.fireRate = p.fireRate * (r.rate / 5.0f);
            for (int t = 0; t < kMaxTier; ++t) d.tierDamage[t] = kRows[idx][t].damage * ds;
            break;
        }
        case WeaponId::Laser:
            d.damage = p.laserDps * (r.damage / 77.0f);
            for (int t = 0; t < kMaxTier; ++t) d.tierDamage[t] = p.laserDps * (kRows[idx][t].damage / 77.0f);
            break;
        case WeaponId::Blade:
            d.damage = p.bladeDamage * (r.damage / 30.0f);
            d.fireRate = p.bladeFireRate * (r.rate / 2.0f);
            for (int t = 0; t < kMaxTier; ++t) {
                d.tierDamage[t] = p.bladeDamage * (kRows[idx][t].damage / 30.0f);
            }
            break;
        case WeaponId::Grenade:
            d.damage = p.grenadeDamage * (r.damage / 62.0f);
            d.fireRate = p.grenadeFireRate * (r.rate / 1.10f);
            d.magSize = r.mag + (p.grenadeMagSize - 4);
            d.reloadTime = p.grenadeReloadTime * (r.reloadTime / 2.60f);
            d.spreadDeg = p.grenadeSpreadDeg * (r.spread / 1.10f);
            d.splashDamage = p.grenadeSplashDamage * (r.splashDamage / 26.0f);
            d.explosionRadius = p.grenadeSplashRadius * (r.explosionRadius / 3.4f);
            for (int t = 0; t < kMaxTier; ++t) {
                d.tierDamage[t] = p.grenadeDamage * (kRows[idx][t].damage / 62.0f);
            }
            break;
        default:
            break;
    }

    // 基准 DPS（卡面文案用 T1）
    d.baseDps = kRows[idx][0].damage * static_cast<float>(std::max(kRows[idx][0].pellets, 1)) *
                std::max(kRows[idx][0].rate, 0.05f) * static_cast<float>(std::max(kRows[idx][0].drones, 1));
    if (id == WeaponId::Laser) d.baseDps = kRows[idx][0].damage;
    if (id == WeaponId::Rifle) {
        d.baseDps = p.weaponDamage * std::max(p.fireRate, 0.05f);
    } else if (id == WeaponId::Blade) {
        d.baseDps = p.bladeDamage * std::max(p.bladeFireRate, 0.05f);
    } else if (id == WeaponId::Grenade) {
        d.baseDps = p.grenadeDamage * std::max(p.grenadeFireRate, 0.05f);
    } else if (id == WeaponId::Laser) {
        d.baseDps = p.laserDps;
    }

    return d;
}

WeaponDef weaponDef(WeaponId id, const GameParams& p) { return weaponDefAt(id, 0, p); }

} // namespace kese
