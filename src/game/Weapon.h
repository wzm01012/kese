#pragma once
#include <glm/vec3.hpp>
#include "core/Audio.h"
#include "core/Params.h"
#include "game/Quality.h"

namespace kese {

// GDD v0.5 的 8 把武器（4 把旧武器复用，4 把新增）
enum class WeaponId { Rifle = 0, Pistol, Shotgun, Laser, Blade, Tesla, Grenade, Drone, Count };
constexpr int kWeaponCount = static_cast<int>(WeaponId::Count);

constexpr int kMaxSlots = 6;     // 6 个武器槽
constexpr int kMaxTier = 4;      // V1.10.4：T1–T4（T4 = 红档，更高属性 / 更高售价 / 更低出现权重）
extern const float kTierMul[kMaxTier];   // 1.0 / 1.7 / 2.9 / 4.4（累计）

enum class WeaponKind {
    Hitscan,    // 单发/多丸射线
    Explosive,  // 射线命中点 + 范围爆炸
    Melee,      // 扇形近战
    Beam,       // 持续光束
};

// 一把武器在某一阶的完整数值（GDD v0.9 §3 三阶表逐项解析）
struct WeaponDef {
    WeaponId id = WeaponId::Rifle;
    const char* name = "";
    const char* role = "";        // 一句话定位
    int tier = 0;                 // 0/1/2/3 → T1/T2/T3/T4（T4 = 红档）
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
    float chainFalloff = 0.7f;    // 每次跳跃的伤害衰减
    float paralyze = 0.0f;        // 电磁枪 T2/T3：命中麻痹时长（秒）
    int pierce = 0;               // 步枪 T3 / 激光 T3：可穿透的额外目标数
    int drones = 1;               // 无人机架数（每架独立输出）
    float critAdd = 0.0f;         // 手枪 T2/T3：暴击率加成
    float knockback = 0.0f;       // 霰弹枪 T3：击退强度（m）
    float beamWidth = 0.06f;      // 激光束宽（m）
    bool markWeak = false;        // 无人机 T3：标记弱点（目标受伤 +15%）
    bool secondBurst = false;     // 榴弹 T3：0.35s 后二段爆
    float energyOnSwing = 0.0f;   // 振动刀 T3：挥砍回复激光能量
    bool doubleWield = false;     // 手枪 T3：双持（左右交替，视觉/音效分层）
    float energyMax = 0.0f;       // 0 = 不用能量
    float energyDrain = 0.0f;
    float energyRecover = 0.0f;
    float overheatLock = 0.0f;
    float arcDeg = 0.0f;          // 近战扇角
    float baseDps = 22.0f;        // GDD 文档基准 DPS（T1）
    glm::vec3 tracerColor{1.0f, 0.86f, 0.55f};
    // 四阶绝对伤害（不含任何倍率），damageAt() 直接查这张表
    float tierDamage[kMaxTier] = {10.0f, 17.0f, 29.0f, 42.0f};
    float tierMag[kMaxTier] = {24, 24, 24, 24};

    // 持续射击（无换弹/过热停机）时的每秒伤害（无人机按架数累加）
    float burstDps() const;
    // 把换弹 / 过热停机摊进去的周期平均每秒伤害
    float sustainedDps() const;
    // 按阶数（0=T1）取该阶的绝对伤害
    float damageAt(int t) const;
    // T1→T2 / T2→T3 / T3→T4 的 DPS 比值（验证用）
    static float tierRatio(WeaponId id, int fromTier, const GameParams& params);
};

// 指定阶数的完整数值（GDD v0.9 §3）；weaponDef() = T1
WeaponDef weaponDefAt(WeaponId id, int tier, const GameParams& params);
WeaponDef weaponDef(WeaponId id, const GameParams& params);

} // namespace kese
