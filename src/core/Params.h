#pragma once
#include <glm/vec3.hpp>
#include <string>

namespace kese {

// 全部可调数值集中在这里：参数面板改写后下一帧立即生效（热重载）
struct GameParams {
    // —— 建设说明要求的六项可调参数 ——
    float weaponDamage   = 10.0f;   // 单发伤害
    float fireRate       = 5.0f;    // 射速（发/秒）
    float moveSpeed      = 6.5f;    // 玩家移速（m/s）
    float recoilKickDeg  = 0.26f;   // 后坐力：每发抬枪角（度）
    float enemyWindup    = 0.6f;    // 敌人攻击前摇（秒）
    float roomWidth      = 30.0f;   // 房间宽（m）
    float roomDepth      = 20.0f;   // 房间深（m）

    // —— 规格固定项（面板只读显示）——
    int   magSize        = 24;
    float reloadTime     = 1.1f;
    float spreadDeg      = 0.9f;
    float playerMaxHp    = 100.0f;
    float dashCooldown   = 1.0f;
    float dashInvuln     = 0.25f;
    float dashDuration   = 0.16f;
    float dashSpeed      = 20.0f;
    float enemyMaxHp     = 75.0f;
    float enemySpeed     = 2.9f;
    float enemyDamage    = 8.0f;
    float enemyRange     = 1.7f;
    float enemyAttackCd  = 1.8f;
    float enemyRadius    = 0.34f;
    float eyeHeight      = 1.62f;
    float playerRadius   = 0.35f;
    float fovYDeg        = 60.0f;
    // —— 输入 ——
    float mouseSensitivity = 0.115f;   // 度/像素
    bool  invertLookY      = false;
    float keyLookSpeed     = 130.0f;   // 键盘转视角速度（度/秒）
    bool  vncMouseMode     = true;     // 开：不锁定指针，右键拖拽/键盘转视角（Xvnc/noVNC 必需）
    float roomHeight     = 5.0f;
    float demoLength     = 60.0f;
    int   aliveEnemyTarget = 3;

    // —— 武器：炮 / 刀 / 激光枪（步枪沿用上面「单发伤害 / 射速 / 后坐力 / 弹匣 / 换弹 / 散布」）——
    // 炮：低射速、高伤害、范围爆炸、弹药少、换弹慢
    float cannonDamage        = 50.0f;
    float cannonFireRate      = 0.9f;
    int   cannonMagSize       = 4;
    float cannonReloadTime    = 2.6f;
    float cannonSpreadDeg     = 1.1f;
    float cannonRecoilKickDeg = 2.1f;
    float cannonSplashDamage  = 26.0f;   // 爆心边缘伤害，按距离线性衰减到 35%
    float cannonSplashRadius  = 3.4f;
    // 刀：近战、短距离、快速、不耗弹药（只有挥砍冷却）
    float knifeDamage   = 22.0f;
    float knifeFireRate = 2.0f;
    float knifeRange    = 2.4f;
    float knifeArcDeg   = 60.0f;
    // 激光枪：持续光束、能量条、过热锁死，不能无限扫射
    float laserDps           = 55.0f;
    float laserEnergyMax     = 100.0f;
    float laserEnergyDrain   = 24.0f;   // 每秒耗能 → 满能量 4.17s 喷射
    float laserEnergyRecover = 24.0f;   // 每秒回能
    float laserOverheatLock  = 0.9f;    // 过热后强制停机
    float laserRange         = 45.0f;

    // —— 音频 ——
    bool  audio           = true;    // 程序化音效（无音频设备时自动静音）

    // —— 兼容 / 诊断 ——
    // true = 跳过 MRT / 描边 / FXAA / 色阶，直接画到默认帧缓冲（--safe 或 F9）
    bool  safeRender      = false;

    // —— 渲染 ——
    bool  toonShading     = true;
    float outlineWidthPx  = 1.5f;
    float outlineDepthEps = 0.030f;   // 1080p 基准（米），运行时按 height/1080 缩放
    float outlineDepthRef = 8.0f;
    float outlineNormalEps = 0.55f;
    float outlineDepthCoarse = 0.35f;   // 1080p 粗判据基准（米），按 depth² 缩放
    int   outlineDebug = 0;             // 1 = 描边来源调试视图

    // —— 环境光 / 房间配色（r4 起可配；默认值 = r3 现值）——
    glm::vec3 ambientSky{0.33f, 0.36f, 0.43f};      // 半球环境光·天空色（r2/r3 前为 0.30,0.33,0.40）
    glm::vec3 ambientGround{0.39f, 0.35f, 0.29f};   // 半球环境光·地面色（r2/r3 前为 0.35,0.31,0.26）
    glm::vec3 ceilingColor{0.33f, 0.34f, 0.37f};    // 天花板基色（r2/r3 前为 0.30,0.31,0.34）
    bool  shadows         = true;
    float vignette        = 0.32f;
    float saturation      = 1.06f;
    float contrast        = 1.04f;
};

enum class PowerTier { Base, Upgraded, Extreme };

inline const char* tierName(PowerTier tier) {
    switch (tier) {
        case PowerTier::Base:     return "基础";
        case PowerTier::Upgraded: return "强化";
        case PowerTier::Extreme:  return "极限";
    }
    return "基础";
}

// 三档强化预设：用于「切三档数值打同一个假人」的强化可感知性验证
inline void applyTier(GameParams& p, PowerTier tier) {
    switch (tier) {
        case PowerTier::Base:
            p.weaponDamage = 10.0f;
            p.fireRate = 5.0f;
            p.recoilKickDeg = 0.26f;
            break;
        case PowerTier::Upgraded:
            p.weaponDamage = 15.0f;
            p.fireRate = 7.0f;
            p.recoilKickDeg = 0.26f;
            break;
        case PowerTier::Extreme:
            p.weaponDamage = 24.0f;
            p.fireRate = 9.0f;
            p.recoilKickDeg = 0.20f;
            break;
    }
}

struct LayerSettings {
    bool toon = true;
    bool shadows = true;
    float outlineWidth = 1.5f;
};

} // namespace kese
