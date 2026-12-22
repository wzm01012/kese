#pragma once
#include <glm/vec3.hpp>
#include "core/Audio.h"
#include "core/Params.h"

namespace kese {

// GDD v0.5 的 8 把武器（4 把旧武器复用，4 把新增）
enum class WeaponId { Rifle = 0, Pistol, Shotgun, Laser, Blade, Tesla, Grenade, Drone, Count };
constexpr int kWeaponCount = static_cast<int>(WeaponId::Count);

constexpr int kMaxSlots = 6;     // 6 个武器槽
constexpr int kMaxTier = 3;      // T1–T3（B 方案封顶，不再有 T4）
extern const float kTierMul[kMaxTier];   // 1.0 / 1.7 / 2.9

enum class WeaponKind {
    Hitscan,    // 单发/多丸射线
    Explosive,  // 射线命中点 + 范围爆炸
    Melee,      // 扇形近战
    Beam,       // 持续光束
};

// 一把武器在 T1 的完整数值（阶数由 kTierMul 放大伤害）
struct WeaponDef {
    WeaponId id = WeaponId::Rifle;
    const char* name = "";
    const char* role = "";        // 一句话定位
    bool area = false;            // true = 群战武器（吃 areaMul），false = 单体（吃 eliteMul）
    WeaponKind kind = WeaponKind::Hitscan;
    Sfx sfx = Sfx::Rifle;
    float damage = 10.0f;         // 单发 / 单丸 / 单次挥砍 / 激光每秒
    float fireRate = 5.0f;        // 发/秒（激光不用）
    int magSize = 24;             // -1 = 不耗弹药
    float reloadTime = 1.1f;
    float spreadDeg = 0.9f;
    float recoilKickDeg = 0.26f;
    float range = 45.0f;          // 有效射程；近战为挥砍距离
    float explosionRadius = 0.0f; // 0 = 无爆炸
    float splashDamage = 0.0f;
    int pellets = 1;              // 霰弹枪多丸
    int chain = 0;                // 电磁枪连锁目标数
    float energyMax = 0.0f;       // 0 = 不用能量
    float energyDrain = 0.0f;
    float energyRecover = 0.0f;
    float overheatLock = 0.0f;
    float arcDeg = 0.0f;          // 近战扇角
    float baseDps = 22.0f;        // GDD 文档基准 DPS（T1，不含阶数）
    glm::vec3 tracerColor{1.0f, 0.86f, 0.55f};

    // 持续射击（无换弹/过热停机）时的每秒伤害
    float burstDps() const;
    // 把换弹 / 过热停机摊进去的周期平均每秒伤害
    float sustainedDps() const;
    // 按阶数（0=T1）放大后的单发/单秒伤害
    float damageAt(int tier) const;
};

// 步枪数值跟随参数面板（热重载），其余武器读 Params 里的独立字段
WeaponDef weaponDef(WeaponId id, const GameParams& params);

} // namespace kese
