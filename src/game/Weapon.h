#pragma once
#include <glm/vec3.hpp>
#include "core/Params.h"

namespace kese {

// 四把武器：0 自动步枪 / 1 炮 / 2 刀 / 3 激光枪
enum class WeaponId { Rifle = 0, Cannon, Knife, Laser, Count };
constexpr int kWeaponCount = static_cast<int>(WeaponId::Count);

enum class WeaponKind {
    Hitscan,    // 单发射线
    Explosive,  // 射线命中点 + 范围爆炸
    Melee,      // 扇形近战
    Beam,       // 持续光束
};

// 一把武器的完整数值（不含运行时状态，运行时状态在 Game::WeaponState）
struct WeaponDef {
    WeaponId id = WeaponId::Rifle;
    const char* name = "";
    const char* role = "";        // 一句话定位
    WeaponKind kind = WeaponKind::Hitscan;
    float damage = 10.0f;         // 单发 / 单次挥砍 / 激光每秒
    float fireRate = 5.0f;        // 发/秒（激光不用）
    int magSize = 24;             // -1 = 不耗弹药
    float reloadTime = 1.1f;
    float spreadDeg = 0.9f;
    float recoilKickDeg = 0.26f;
    float range = 45.0f;          // 有效射程；近战为挥砍距离
    float explosionRadius = 0.0f; // 0 = 无爆炸
    float splashDamage = 0.0f;
    float energyMax = 0.0f;       // 0 = 不用能量
    float energyDrain = 0.0f;
    float energyRecover = 0.0f;
    float overheatLock = 0.0f;
    float arcDeg = 0.0f;          // 近战扇角
    glm::vec3 tracerColor{1.0f, 0.86f, 0.55f};

    // 持续射击（无换弹/过热停机）时的每秒伤害
    float burstDps() const;
    // 把换弹 / 过热停机摊进去的周期平均每秒伤害
    float sustainedDps() const;
};

// 步枪数值跟随参数面板（热重载），其余武器读 Params 里的独立字段
WeaponDef weaponDef(WeaponId id, const GameParams& params);

} // namespace kese
