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
    float roomWidth      = 48.0f;   // 房间宽（m）：默认 = 炼金实验室原生 48 m
    float roomDepth      = 34.0f;   // 房间深（m）：默认 = 炼金实验室原生 34 m

    // —— V1.10.29：第一关（城市街区）黄昏氛围 ——
    // 暖主光 + 薄雾 + 空气尘埃 + 路灯/招牌光晕；关掉即回到 V1.10.28 的白天配色
    // （自检与对比截图用），其它关卡不受影响。
    bool cityAtmosphere = true;

    // —— V1.10.33：第一关黄昏太阳方位（度）——
    // yaw  = 绕 Y 轴方位角（0° = 太阳在 -Z 方向的正前方，顺时针增大）
    // elev = 太阳仰角；抬高仰角 → 楼影变短、更多街面 / 路口 / 楼体迎光面被直射，背光暗区变少
    // 默认 120° / 46°：从东南偏南照过来，街谷两侧立面和大部分路面都能吃到光
    float citySunYawDeg = 120.0f;
    float citySunElevDeg = 46.0f;

    // —— 规格固定项（面板只读显示）——
    int   magSize        = 24;
    float reloadTime     = 1.1f;
    float spreadDeg      = 0.9f;
    float playerMaxHp    = 120.0f;   // GDD v0.8：开局最大生命 120
    float hpPerLevel     = 4.0f;     // 每级上限 +4，并直接补满这 4 点
    float levelHealFrac  = 0.15f;    // 升级时额外回复「已损失生命」的 15%
    float dashCooldown   = 1.0f;
    float dashInvuln     = 0.25f;
    float dashDuration   = 0.16f;
    float dashSpeed      = 20.0f;
    float enemyMaxHp     = 20.0f;   // GDD v0.9：单只血量 10–40（调试假人取突袭体 20）
    float enemySpeed     = 2.9f;
    float enemyDamage    = 4.3f;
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
    bool  vncMouseMode     = false;    // 默认锁定指针、移动鼠标直接转视角；仅远程桌面（Xvnc/noVNC）需要打开
    bool  rawMouseMotion   = true;     // 非 VNC 模式锁定指针时启用 GLFW_RAW_MOUSE_MOTION（V1.4.2 修复"锁定后画面不动"）
    float roomHeight     = 11.5f;
    float demoLength     = 60.0f;
    int   aliveEnemyTarget = 3;

    // —— 场景 ——
    // true（默认）= V0.2 炼金实验室地图（48×34×11.5 m，4 个出怪点）；
    // false = 参数化灰盒房间（12–60 m，2 个出怪点），用于对照/调试。
    bool  labScene       = true;

    // —— 武器：榴弹 / 振动刀 / 激光枪（步枪沿用上面「单发伤害 / 射速 / 后坐力 / 弹匣 / 换弹 / 散布」）——
    // 榴弹发射器：低射速、高伤害、范围爆炸、弹药少、换弹慢
    float grenadeDamage        = 62.0f;
    float grenadeFireRate      = 1.1f;
    int   grenadeMagSize       = 4;
    float grenadeReloadTime    = 2.6f;
    float grenadeSpreadDeg     = 1.1f;
    float grenadeRecoilKickDeg = 2.1f;
    float grenadeSplashDamage  = 26.0f;   // 爆心边缘伤害，按距离线性衰减到 35%
    float grenadeSplashRadius  = 3.4f;
    // 振动刀：近战、短距离、快速、不耗弹药（只有挥砍冷却）
    float bladeDamage   = 30.0f;
    float bladeFireRate = 2.0f;
    float bladeRange    = 2.6f;
    float bladeArcDeg   = 65.0f;
    // 激光枪：持续光束、能量条、过热锁死，不能无限扫射
    float laserDps           = 77.0f;
    float laserEnergyMax     = 100.0f;
    float laserEnergyDrain   = 30.0f;   // 每秒耗能 → 满能量 3.33s 喷射
    float laserEnergyRecover = 26.0f;   // 每秒回能
    float laserOverheatLock  = 0.8f;    // 过热后强制停机
    float laserRange         = 45.0f;

    // —— 成长循环（GDD v0.5 B 方案）——
    int   startSlots      = 6;      // GDD v0.8：6 槽开局全开，起手 rifle + pistol
    int   tierCap         = 4;      // V1.10.4：T1–T4 封顶（T4 = 红档）
    float xpBase          = 170.0f; // GDD v0.9 §5.2：升级经验 = 170 + 20 × (等级-1)
    float xpPerLevel      = 20.0f;
    // GDD v0.9 §1.5：删除 minTime 兜底与增援补刷，改为预算式连续涌入
    float spawnBannerTime = 3.0f;   // 进节点横幅时长

    // —— 同屏密度上限（V1.4.7）——
    // 每个区域（层）独立的同屏上限，是「普通怪 + 精英/首领」的总量天花板；
    // 精英房/首领房会预留 zoneSpecialCap 个名额给特殊怪（普通怪最多占 总上限 - 预留），
    // 普通房没有特殊怪，普通怪可占满总上限。达到上限后刷怪暂停，有怪死亡腾出名额才继续补。
    // 改这里即全局生效，不要在刷怪逻辑里写死。
    int   zoneScreenCap[3]  = {14, 18, 22};   // 一层 / 二层 / 三层 同屏总数上限
    int   zoneSpecialCap[3] = {1, 1, 1};      // 每层为精英/首领预留的同屏名额

    // —— 密度 / 性能预算（GDD v0.9 §1.6 降级阶梯）——
    bool  softwareRenderer = false; // 软渲染（llvmpipe）自动降级；由 App 在 GL 初始化后置位
    int   maxEnemiesHw     = 24;    // 同屏敌人上限（真机，GDD §1.6 参考值）
    int   maxEnemiesSoft   = 14;    // 同屏敌人上限（软渲染，会再夹一层 zoneScreenCap）
    int   damageNumHw      = 48;    // 伤害数字上限（真机）
    int   damageNumSoft    = 24;    // 伤害数字上限（软渲染）
    int   outlineCutCount  = 12;    // 同屏超过这个数关描边
    int   shadowCutCount   = 16;    // 同屏超过这个数关阴影

    // —— 卡顿诊断 / 动态降级（V1.4.3）——
    // hitch 日志：整帧耗时超过阈值就记录一次分阶段明细（启动预热帧不计）
    float hitchThresholdMs = 100.0f;
    int   hitchLogMax      = 240;   // 单次运行最多记这么多条，防日志刷爆
    int   warmupFrames     = 90;    // 启动后前 N 帧不计 hitch（覆盖驱动懒编译）
    // 降级滞回：只在波次边界评估；关闭后要低于「阈值 - 滞回」才回开，避免边界反复开关
    int   degradeHysteresis = 4;
    // 批量生成分摊：一批怪不再一帧刷完，每帧最多刷这么多只
    int   spawnPerFrame    = 2;
    // 动态降级：帧 CPU 成本持续高于 degradeCostMs 直接关阴影；低于 recoverCostMs 才允许回开
    float degradeCostMs    = 22.0f;
    float recoverCostMs    = 14.0f;

    // —— V1.7：逐波成长 / 随机出生 / 精英数量 / 弹幕 / 射击手感 ——
    // 逐波成长（Brotato 式压力曲线）：每推进 1 波敌人更硬更疼，Boss 血量不参与（首领是固定纪念碑）
    float waveHpGrowth    = 0.12f;   // 每波 +12% 生命
    float waveDmgGrowth   = 0.07f;   // 每波 +7% 伤害
    float waveSpeedGrowth = 0.010f;  // 每波 +1% 移速
    float waveSpeedCap    = 1.20f;   // 移速成长封顶 +20%
    // 随机出生：边缘带 + 内部随机混合，远离玩家，固定出怪点只作兜底
    float spawnEdgeChance    = 0.55f;   // 边缘出生的比例
    float spawnEdgeBand      = 3.2f;    // 边缘带宽度（m）
    float spawnMinPlayerDist = 7.0f;    // 出生点离玩家的最小距离（m）
    int   elitePerWaveDiv    = 4;       // 每 N 波多 1 只精英（越往后越多）
    int   eliteExtraMax      = 3;       // 额外精英数量上限
    // 敌人弹幕（精英 / Boss 反击）
    int   bulletCap          = 96;      // 同屏弹幕上限（性能保护）
    float eliteVolleyCd      = 3.4f;    // 精英弹幕间隔（s）
    float eliteVolleyCharge  = 0.60f;   // 精英蓄力前摇（s，可读）
    float bossVolleyCd       = 2.6f;    // Boss 弹幕间隔（s）
    float bossVolleyCharge   = 0.75f;   // Boss 蓄力前摇（s，可读）
    float bulletSpeed        = 10.5f;   // 弹幕基础速度（m/s）
    // V1.10.5：狙击体（黄色普通远程怪）单发弹丸——原先走瞬时结算，玩家看不到弹丸就掉血
    float sniperVolleyCd     = 2.10f;   // 狙击体射击间隔（s）
    float sniperVolleyCharge = 0.80f;   // 狙击体蓄力前摇（s，可读，配合瞄准线）
    float sniperBulletSpeed  = 16.0f;   // 狙击弹速（m/s）：快于普通弹幕，但 12m 仍有 ~0.75s 可见飞行
    // 射击手感：移动散布惩罚 + 连射扩散（准心同步放大）
    float moveSpreadMul      = 1.45f;   // 移动时散布倍率
    float bloomPerShotDeg    = 0.16f;   // 每发累加的扩散角（度）
    float bloomMaxDeg        = 1.10f;   // 扩散上限（度）
    float bloomDecayPerSec   = 2.20f;   // 停火后每秒回落的扩散角

    // —— V1.8：攻击距离（脚下范围圈）——
    // 只有与玩家水平距离 ≤ 生效范围（attackRange + 道具/属性加成）的敌人才结算伤害；
    // 圈外敌人完全不掉血（射线/爆炸/近战/连锁/自动锁敌全部按这一条过滤）。
    float attackRange      = 14.0f;  // 基础攻击距离（m）
    float attackRangeMin   = 6.0f;   // 加成叠到下限（防止负数道具把范围打到 0）
    float attackRangeMax   = 30.0f;  // 加成叠到上限（圈不能大到等于全图）
    float attackRangeRingSegments = 96.0f;   // 脚下范围圈的 HUD 采样段数（仅视觉）

    // 关卡难度倍率不在这里：V1.8 起由 LevelDef（Run.h / levelDefs()）按关卡给出

    // —— 音频 ——
    bool  audio           = true;    // 程序化音效（无音频设备时自动静音）

    // —— 兼容 / 诊断 ——
    // true = 跳过 MRT / 描边 / FXAA / 色阶，直接画到默认帧缓冲（--safe 或 F9）
    bool  safeRender      = false;

    // —— 渲染 ——
    bool  toonShading     = false;   // 默认关闭：Toon 色阶 + 描边（菜单可手动打开）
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
    bool  outlines        = true;    // 同屏 >12 时自动关（GDD v0.9 §1.6 降级阶梯）
    // V1.10.39 画质开关（命令行 --lowfx 全部关闭；关闭后回到 V1.10.38 的硬阴影 / 无 bloom / 无环境浮尘）
    bool  softShadows     = true;    // 3x3 PCF 软阴影
    bool  bloom           = true;    // 武器能量 / 枪口 / 粒子泛光
    bool  ambientFx       = true;    // 四关环境浮尘 / 余烬（纯装饰）
    // V1.10.42：敌人分段变形动作（走路 / 攻击 / 受击）；--lowfx 时一并关闭，回到纯静态模型
    bool  enemyAnim       = true;
    float vignette        = 0.32f;
    float saturation      = 1.06f;
    float contrast        = 1.04f;

    // —— V1.7 曲线求值（wave = 0 基波次号，第 1 波为 0）——
    float waveHpMul(int wave) const { return 1.0f + waveHpGrowth * static_cast<float>(wave > 0 ? wave : 0); }
    float waveDmgMul(int wave) const { return 1.0f + waveDmgGrowth * static_cast<float>(wave > 0 ? wave : 0); }
    float waveSpeedMul(int wave) const {
        const float m = 1.0f + waveSpeedGrowth * static_cast<float>(wave > 0 ? wave : 0);
        return m < waveSpeedCap ? m : waveSpeedCap;
    }
    // 本波「编成内」额外精英数（不含精英房开场那只）
    // V1.10.25：精英节奏改为固定表——第 5 波 1 只（精英房）、第 9 波 2 只（精英房 + 1 只额外），
    // 其余波次一律 0；先前的「每 4 波 +1」公式已废弃（参数保留给自检读取）。
    int waveEliteExtra(int wave) const { return wave == 8 ? 1 : 0; }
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
