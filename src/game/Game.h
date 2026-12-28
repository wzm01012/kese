#pragma once
#include <glm/glm.hpp>
#include <algorithm>
#include <string>
#include <vector>
#include "core/Params.h"
#include "game/Room.h"
#include "game/Run.h"
#include "game/Shop.h"
#include "game/Weapon.h"
#include "gfx/Camera.h"
#include "gfx/Scene.h"

namespace kese {

class AudioSystem;
class AssetLibrary;

struct GameInput {
    glm::vec2 move{0.0f};   // x = 右, y = 前
    glm::vec2 look{0.0f};   // 度
    bool fire = false;      // 左键：只作用于当前选中（手动）槽
    bool dash = false;
    bool reload = false;
    bool restart = false;
    bool autoAim = false;   // 稳定性测试的自动驾驶
    int weaponSwitch = -1;  // 数字键 1-6 → 槽位 0-5，-1 = 无
    int weaponCycle = 0;    // 滚轮：+1 下一槽 / -1 上一槽
    int cardChoice = -1;    // 三选一：0-2，-1 = 无
    bool cardReroll = false;   // 三选一刷新（扣货币重抽 3 张）
    int shopBuy = -1;       // 商店购买：0-3，-1 = 无
    bool shopReroll = false;
    bool shopContinue = false;
    int replaceSlot = -1;   // 异名替换确认框：0 = 取消 / 1 = 确认
    bool replaceCancel = false;
    int levelChoice = -1;        // V1.8 关卡选择：0..N-1，-1 = 无
    bool levelSelectCancel = false;
};

struct PlayerState {
    glm::vec3 pos{0.0f};
    float yawDeg = 0.0f;
    float pitchDeg = 0.0f;
    float hp = 120.0f;
    float maxHp = 120.0f;
    float shield = 0.0f;
    float dashTimer = 0.0f;
    float dashCooldown = 0.0f;
    float invulnTimer = 0.0f;
    glm::vec3 dashDir{0.0f, 0.0f, -1.0f};
    bool alive = true;
    float hurtFlash = 0.0f;
    float dodgeFlash = 0.0f;
    float toxicExposure = 0.0f;       // 本轮在毒水里的连续停留时间，离开即清零
    float poisonRemaining = 0.0f;     // 中毒剩余时间；离开后仍持续
    float poisonTickTimer = 0.0f;     // 距离下一次每秒毒伤
};

// 一个武器槽的运行时状态（弹药/能量/射速计时全部独立）
struct WeaponSlot {
    int weaponId = -1;      // -1 = 空槽
    int tier = 0;           // 0/1/2/3 → T1/T2/T3/T4（V1.10.4 四档）
    int ammo = 0;
    float energy = 0.0f;
    float fireTimer = 0.0f;
    bool reloading = false;
    float reloadTimer = 0.0f;
    bool overheated = false;
    float overheatTimer = 0.0f;
    float swingTimer = 0.0f;
    float muzzleTimer = 0.0f;
    float sinceShot = 99.0f;
    float bloom = 0.0f;     // V1.7：连射扩散（度），停火后回落

    bool occupied() const { return weaponId >= 0; }
};

struct WeaponState {
    WeaponSlot slots[kMaxSlots];
    int unlocked = kMaxSlots;   // GDD v0.8：槽位恒 6，不再随等级解锁
    int equipped = 0;   // 已装备武器数
    int selected = 0;   // 手动槽（左键瞄准/开火），其余槽自动锁敌
    float recoilPitch = 0.0f;
    float recoilYaw = 0.0f;
    float punchPitch = 0.0f;
    float punchYaw = 0.0f;
    float switchTimer = 0.0f;
    float sinceShot = 99.0f;   // 最近一次开火（用于后坐力回正）
};

struct Enemy {
    enum class State { Chase, Windup, Recover, Dead };
    EnemyType type = EnemyType::Grunt;
    int uid = -1;             // 伤害数字合并 / 血条用的稳定 id
    glm::vec3 pos{0.0f};
    float yawDeg = 0.0f;
    float hp = 20.0f;
    float maxHp = 20.0f;
    float damage = 4.3f;
    float speed = 2.9f;
    float radius = 0.34f;
    float attackRange = 1.7f;
    float xp = 8.0f;
    float gold = 1.0f;        // V1.6：击杀必掉的货币
    float scale = 1.0f;
    bool ranged = false;
    // V1.10.14：平滑转向——模型正面始终朝玩家，按体型限制角速度并留死区（贴身不抖）
    float turnSpeedDeg = 420.0f;
    bool reinforce = false;   // 保留字段：GDD v0.9 起不再补刷增援，恒 false
    glm::vec3 color{0.78f, 0.36f, 0.30f};
    State state = State::Chase;
    float stateTime = 0.0f;
    float attackCd = 0.0f;
    float hitFlash = 0.0f;
    float animPhase = 0.0f;          // V1.10.42：走路相位（仅视觉，按速度推进）
    float spawnAnim = 0.0f;
    float spawnRise = 0.0f;          // 最终 Boss：剩余出土时间；>0 时冻结 AI 且不可受伤
    float spawnRiseDuration = 4.0f;
    float spawnRiseDepth = 0.0f;     // 仅视觉负 Y 偏移，不改变逻辑 XZ 坐标
    float emergeFxTimer = 0.0f;
    float firstHitTime = -1.0f;
    float deathTime = 0.0f;
    float slideTimer = 0.0f;   // 撞到掩体后沿墙滑行的剩余时间
    float slideSign = 1.0f;
    int slot = 0;
    bool alive = true;
    // —— GDD v0.9 §4 反馈层 ——
    float hpBarTimer = 0.0f;   // 普通怪：受击后 3s 显血条
    float stunTimer = 0.0f;    // 电磁枪麻痹
    float markTimer = 0.0f;    // 无人机 T3 标记弱点
    // —— V1.7 弹幕反击（精英 / Boss）——
    float volleyCd = 0.0f;       // 距离下次弹幕的冷却
    float volleyCharge = 0.0f;   // >0 蓄力中（可读前摇，蓄满发射）
    float volleyChargeMax = 0.0f;// 本次蓄力总时长（渲染进度用）
    int volleyPattern = 0;       // 已发射次数（Boss 用来轮换弹幕形态）
    // —— V1.10.11 第一关 BOSS 冲撞（前摇 → 冲撞 → 硬直）——
    bool charger = false;        // 本关 BOSS 是否带冲撞
    float slamCd = 0.0f;         // 距离下次冲撞
    float slamWind = 0.0f;       // >0 前摇倒计时（地面预警）
    float slamWindMax = 0.0f;    // 本次前摇总时长（渲染进度）
    float slamDash = 0.0f;       // >0 冲撞剩余时间
    float slamRecover = 0.0f;    // >0 撞完硬直
    glm::vec3 slamDir{0.0f, 0.0f, -1.0f};  // 冲撞方向（前摇结束时锁定）
    bool slamHit = false;        // 本次冲撞是否已撞到玩家
};

inline float enemySpawnYOffset(const Enemy& e) {
    if (e.spawnRise <= 0.0f || e.spawnRiseDuration <= 0.0f) return 0.0f;
    const float t = glm::clamp(1.0f - e.spawnRise / e.spawnRiseDuration, 0.0f, 1.0f);
    const float smooth = t * t * (3.0f - 2.0f * t);
    return -e.spawnRiseDepth * (1.0f - smooth);
}

struct ShotRecord {
    glm::vec3 camPos{0.0f};
    float yawDeg = 0.0f;
    float pitchDeg = 0.0f;
    glm::vec3 impact{0.0f};
    bool hitEnemy = false;
    float time = 0.0f;
};

struct TracerFx {
    glm::vec3 a{0.0f};
    glm::vec3 b{0.0f};
    float time = 0.0f;
    float life = 0.055f;
    float thickness = 0.012f;
    glm::vec3 color{1.0f, 0.86f, 0.55f};
};

struct ImpactFx {
    glm::vec3 pos{0.0f};
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    float time = 0.0f;
    float life = 0.35f;
    bool onEnemy = false;
};

struct ExplosionFx {
    glm::vec3 pos{0.0f};
    float radius = 3.0f;
    float time = 0.0f;
    float life = 0.45f;
};

// 击杀/登场共用的真实粒子：速度、重力、阻尼、落地反弹与旋转均在 updateFx 中推进
struct BurstParticle {
    glm::vec3 pos{0.0f};
    glm::vec3 vel{0.0f};
    glm::vec3 color{1.0f};
    float age = 0.0f;
    float life = 1.0f;
    float size = 0.10f;
    float gravity = 9.0f;
    float drag = 1.0f;
    float spin = 0.0f;
    float emissive = 1.0f;
    int shape = 0;   // 0 厚重碎块 / 1 发光余烬 / 2 速度拉伸火花
};

struct BurstRing {
    glm::vec3 pos{0.0f};
    glm::vec3 color{1.0f};
    float age = 0.0f;
    float life = 0.5f;
    float startRadius = 0.1f;
    float endRadius = 2.0f;
    float width = 0.08f;
    float alpha = 0.65f;
    float delay = 0.0f;
};

// V1.7：敌人弹幕（精英 / Boss 反击）。直线飞行，撞墙即消失，命中玩家按 damage 结算。
// V1.10.42：敌人动作参数（纯函数、无随机、无时间依赖）
// x = 走路相位, y = 攻击权重 0..1, z = 受击权重 0..1, w = 体型档（1 小怪 / 2 精英 / 3 首领）
// 只影响顶点变形，不参与碰撞 / 伤害结算 / 攻击时序；--verify 用它断言确定性与取值范围。
inline glm::vec4 enemyAnimParams(const Enemy& e) {
    float kind = 1.0f;
    if (e.type == EnemyType::Elite) kind = 2.0f;
    else if (e.type == EnemyType::Boss) kind = 3.0f;
    float attack = 0.0f;
    if (e.state == Enemy::State::Windup) {
        attack = std::min(1.0f, e.stateTime / 0.25f);
    } else if (e.state == Enemy::State::Recover) {
        attack = std::max(0.0f, 1.0f - e.stateTime / 0.25f);
    }
    const float hurt = std::clamp(e.hitFlash * 8.0f, 0.0f, 1.0f);
    return glm::vec4(e.animPhase, attack, hurt, kind);
}

struct EnemyBullet {
    glm::vec3 pos{0.0f};
    glm::vec3 vel{0.0f};
    glm::vec3 color{1.0f, 0.62f, 0.25f};
    float radius = 0.20f;   // V1.10.4：弹体略放大，远距离也能看清
    float damage = 4.0f;
    float age = 0.0f;
    float life = 4.5f;
    bool boss = false;
    bool alive = true;
};

// V1.10.4：弹体视觉规格——渲染（buildScene）与自检（--verify）共用同一套数值，
// 保证「白热核心 + 彩色外发光 + 拖尾」三件事不会因为改渲染代码而悄悄退化。
struct BulletVisualSpec {
    float coreSize = 0.0f;    // 白热核心直径（米）
    float glowSize = 0.0f;    // 外发光直径（米）
    glm::vec3 coreColor{1.0f};
    float coreEmissive = 0.0f;
    float glowAlpha = 0.0f;
    int tailSegments = 0;
    float tailStep = 0.0f;
};
BulletVisualSpec bulletVisualSpec(const EnemyBullet& b);

// GDD v0.9 §2 的 6 格暂存区已移除（V1.5）：获得武器直接装备 / 同名升阶 / 满槽替换。
// 满槽替换时可以选择「出售被替换掉的那把武器」换取返还，或直接替换（不出售）。

// 获得武器的结果
enum class AcquireResult { Equipped, Upgraded, NeedsReplace, MaxTier, Invalid };

// 满槽替换确认框的选择
enum class ReplaceChoice { Cancel = 0, Sell = 1, Keep = 2 };

// GDD v0.9 §4.3：伤害数字（池化，同目标 100ms 合并，上限 48 / 软渲 24）
struct DamageNumber {
    glm::vec3 pos{0.0f};
    float value = 0.0f;
    bool crit = false;
    float age = 0.0f;
    float life = 0.62f;
    int targetId = -1;
    float mergeTimer = 0.0f;
    bool alive = false;
};

// 击杀掉落的经验/货币拾取物（两者共用资源）
struct Pickup {
    glm::vec3 pos{0.0f};
    float xp = 0.0f;
    float gold = 0.0f;      // GDD v0.8：每个核心 2.4 货币，浮点累计后取整
    float age = 0.0f;
    float bob = 0.0f;
    bool attracted = false;
    float attractTime = 0.0f;   // 已被吸附的时长（0 = 静止），用于加速与视觉拖尾
    bool alive = true;
};

// 每帧重建的光束（手动槽 + 自动槽的激光都会进这个列表）
struct BeamFx {
    glm::vec3 a{0.0f};
    glm::vec3 b{0.0f};
    glm::vec3 color{0.35f, 0.92f, 1.0f};
    float power = 1.0f;
    float width = 0.075f;   // 束宽（激光 T1/T2/T3：0.06/0.09/0.13）
};

struct GameStats {
    int shots = 0;
    int hits = 0;
    int kills = 0;
    int dodges = 0;
    float damageTaken = 0.0f;
    float lastTtk = 0.0f;
    float bestTtk = 0.0f;
    int hitmarkerLatencyFrames = -1;
    float accuracy() const { return shots > 0 ? static_cast<float>(hits) / static_cast<float>(shots) : 0.0f; }
};

// 三选一卡（属性/机制直接引用卡池定义，武器卡按当前槽位状态动态生成）
struct CardChoice {
    CardKind kind = CardKind::Item;
    std::string name;
    std::string desc;
    int rarity = 1;
    const CardDef* def = nullptr;   // 道具 / 机制
    int weaponId = -1;              // 武器卡：目标武器
    int tier = 0;                   // 武器卡带的阶数（V1.5：直接入槽时保持 T2/T3）
    int action = 0;                 // 0 装填空槽 / 1 升阶 / 2 替换最弱
    int targetSlot = -1;            // 升阶/替换时的槽位提示
    int stackCount = 0;             // 道具：当前层数
    int stackMax = 0;               // 道具：层数上限
};

// V1.6 波次阶段（Brotato 节奏）：战斗中 → 波次结算 → 升级属性选择 → 商店 → 下一波
enum class WavePhase { Battle = 0, Settle, LevelUp, Shop };

class Game {
public:
    Game(Room& room, const GameParams& params);

    void reset();
    void update(float dt, const GameInput& input);
    void buildScene(SceneView& out, bool includeViewmodel = true) const;

    const Camera& camera() const { return mCamera; }
    const PlayerState& player() const { return mPlayer; }
    const WeaponState& weapons() const { return mWeapons; }
    const WeaponSlot& activeSlot() const { return mWeapons.slots[mWeapons.selected]; }
    WeaponId activeWeaponId() const;
    WeaponDef activeWeaponDef() const;
    const GameStats& stats() const { return mStats; }
    const std::vector<Enemy>& enemies() const { return mEnemies; }
    const std::vector<DamageNumber>& damageNumbers() const { return mDamageNumbers; }
    const std::vector<ShotRecord>& shots() const { return mShotRecords; }
    const std::vector<ExplosionFx>& explosions() const { return mExplosions; }
    const std::vector<BurstParticle>& burstParticles() const { return mBurstParticles; }
    const std::vector<BurstRing>& burstRings() const { return mBurstRings; }
    const std::vector<Pickup>& pickups() const { return mPickups; }
    int currency() const { return mCurrency; }
    int pickupsAlive() const;
    // 当前磁吸半径（基础值 + 拾取范围属性加成）
    float pickupMagnetRadius() const;
    const std::vector<BeamFx>& beams() const { return mBeams; }
    const std::vector<TracerFx>& tracers() const { return mTracers; }
    const std::vector<EnemyBullet>& enemyBullets() const { return mBullets; }
    const RunMods& mods() const { return mMods; }

    // —— 被动道具（GDD v0.8 §4.4：HUD 图标格 + 层数角标）——
    const std::vector<int>& itemStacks() const { return mItemStacks; }
    int itemStackCount(const char* id) const;
    int itemStackCountAt(int index) const;
    const std::vector<std::string>& mechTaken() const { return mOwnedMech; }

    float hitmarkerTime() const { return mHitmarkerTime; }
    bool hitmarkerKill() const { return mHitmarkerKill; }
    int hitmarkerTick() const { return mHitmarkerTick; }
    int frameIndex() const { return mFrameIndex; }
    float elapsed() const { return mElapsed; }
    void markHitmarkerDrawn(int tick) { mStats.hitmarkerLatencyFrames = tick - mHitmarkerTick; }

    // —— 成长 ——
    int level() const { return mLevel; }
    float xp() const { return mXp; }
    float xpNeed() const { return mXpNeed; }
    int unlockedSlots() const { return mWeapons.unlocked; }
    bool cardOpen() const { return mCardOpen; }
    const std::vector<CardChoice>& cards() const { return mCards; }
    int cardsTaken() const { return mCardsTaken; }
    float cardFlash() const { return mCardFlash; }
    void chooseCard(int index);
    // 升级三选一刷新：比商店便宜、同样递增、每次升级重置
    int cardRerolls() const { return mCardRerolls; }
    int cardRerollPrice() const { return mCardRerollPrice; }
    bool rerollCards();

    // —— 商店 ——（清房后弹出，购买即生效，关闭后进下一节点）
    bool shopOpen() const { return mShopOpen; }
    const ShopItem* shopItems() const { return mShopItems; }
    int shopRerolls() const { return mShopRerolls; }
    int shopRerollPrice() const { return mShopRerollPrice; }
    bool buyShopItem(int index);
    bool rerollShop();
    void continueAfterShop();
    // V1.10.6：货架锁定——锁住的卡片跨回合保留、不被刷新覆盖，买走 / 手动解锁后释放
    bool toggleShopLock(int index);
    int shopLockedCount() const;

    // —— 武器获取（V1.5：暂存区已删除，直接入槽 / 升阶 / 满槽替换）——
    AcquireResult acquireWeapon(WeaponId id, int tier = 0);
    // —— 满槽替换确认框 ——
    bool replaceOpen() const { return mReplaceOpen; }
    int pendingWeaponId() const { return mPendingWeapon.id; }
    int pendingWeaponTier() const { return mPendingWeapon.tier; }
    int pendingTargetSlot() const { return mPendingWeapon.slot; }
    int pendingRefund() const { return mPendingWeapon.refund; }
    int pendingReplacedWeaponId() const { return mPendingWeapon.replacedId; }
    // 0 = 取消 / 1 = 替换并出售被替换武器 / 2 = 直接替换（不出售）
    void chooseReplacement(int choice) { confirmReplace(choice); }
    void cancelReplacement() { confirmReplace(0); }

    // —— 操作提示（V1.4.4：按键买不了 / 货币不足时给可见反馈）——
    const char* noticeText() const { return mNoticeText.c_str(); }
    float noticeTimer() const { return mNoticeTimer; }
    void setNotice(const char* text, float seconds = 1.8f);

    // —— 房间 / 波次（V1.6：一关 10 回合，每波有倒计时）——
    int roomIndex() const { return mRoomIndex; }
    int roomTotal() const { return roomNodeCount(); }
    const char* roomName() const;
    int zone() const { return mZone; }
    bool roomIsElite() const;
    bool roomIsBoss() const;    // 最终首领房（非精英房 + boss）
    bool roomHasBoss() const;   // 本波是否会出现 Boss（含层末 Boss）
    // V1.10.11：本关 BOSS 名称（首领血条 / 登场横幅）与「本波无时间限制」
    const char* bossDisplayName() const;
    bool waveNoTimeLimit() const { return mWaveLimit <= 0.0f; }
    int enemiesAlive() const;
    // 本波刷怪预算（含精英/首领）；spawnRemaining = 还没刷出来的
    int enemiesTotal() const { return mWaveTotal; }
    int spawnRemaining() const { return mSpawnBudget; }
    // 波次倒计时 / 阶段（HUD 与波末流程用）
    float waveTimeLeft() const { return mWaveTimer; }
    float waveTimeLimit() const { return mWaveLimit; }
    bool waveSettling() const { return mPhase == WavePhase::Settle; }
    bool waveOvertime() const { return mOvertime; }
    int wavePhase() const { return static_cast<int>(mPhase); }
    // V1.7：本波精英总数（精英房开场那只 + 随波次递增的编成内精英）
    int waveEliteCount() const { return mWaveElites; }
    // 本波敌人成长倍率（HUD / 自检可见）
    float waveEnemyHpMul() const { return mParams.waveHpMul(mRoomIndex); }
    float waveEnemyDamageMul() const { return mParams.waveDmgMul(mRoomIndex); }
    // 当前准心有效散布（度）：基础散布 ÷ 命中率加成 × 移动惩罚 + 连射扩散
    float crosshairSpreadDeg() const;
    float settleTimer() const { return mSettleTimer; }
    int pendingLevelUps() const { return mPendingCards; }    int waveKills() const { return mNodeKills; }
    int waveGoldEarned() const { return mWaveGold; }
    int waveXpEarned() const { return static_cast<int>(mWaveXp); }
    const char* settleTitle() const { return mSettleTitle.c_str(); }
    // —— V1.8 关卡自选（随时可开，不需要先通关）——
    int levelIndex() const { return mLevelIndex; }
    const char* levelName() const;
    int levelCount() const { return levelDefCount(); }
    bool levelSelectOpen() const { return mLevelSelectOpen; }
    // V1.10.24：ESC 暂停菜单（打开时整帧不推进模拟）
    bool paused() const { return mPaused; }
    void setPaused(bool paused) { mPaused = paused; }
    void togglePause() { mPaused = !mPaused; }
    // V1.10.24：「结束本批次」——清掉本波剩余怪（场上存活 + 未刷出的批次 + 待登场首领），
    // 本波立即判定结束并进入波末结算（结算完照常升级 / 商店 / 下一波）。
    // 最终首领波按同一语义处理：直接判通关结算（不弹商店），与击杀首领一致。
    void endWaveBatch();
    void openLevelSelect() { mLevelSelectOpen = true; }
    void closeLevelSelect() { mLevelSelectOpen = false; }
    // V1.8.1：启动选关（游戏启动后先进选关界面，选完才真正开打）
    void beginStartupSelect() {
        mLevelSelectOpen = true;
        mStartupSelect = true;
    }
    bool startupSelect() const { return mStartupSelect; }
    // 选关 = 立即以该关起点重开本局（等级 / 货币 / 难度倍率 / 场景主题全部重置）
    void chooseLevel(int index);
    // —— V1.8 攻击距离（脚下范围圈）——
    float attackRange() const;                       // 生效范围（基础 + 道具/属性，带上下限）
    bool inAttackRange(const glm::vec3& pos) const;  // 圈内才结算伤害
    // 波末结算面板：Enter/空格继续（也会在 settleAutoSeconds 后自动推进）
    void continueAfterSettle();
    // 同屏上限（V1.4.7）：spawnCap = 总上限（普通 + 精英/首领）；
    // specialSpawnCap = 给精英/首领预留的名额，普通怪最多占 spawnCap - specialSpawnCap
    int spawnCap() const { return mSpawnCap; }
    int specialSpawnCap() const { return mSpecialCap; }
    int normalSpawnCap() const { return std::max(0, mSpawnCap - mSpecialCap); }
    int normalEnemiesAlive() const;
    int specialEnemiesAlive() const;
    int attackersCap() const { return mAttackersCap; }
    int attackersNow() const;
    bool performanceSoft() const { return mParams.softwareRenderer; }
    bool degradeOutline() const;
    bool degradeShadow() const;
    int damageNumberCap() const;
    // V1.4.3：降级状态改为「滞回 + 只在波次边界评估」，这里读的是缓存值（不会逐帧跳变）
    bool outlineOn() const { return mOutlineOn; }
    bool shadowOn() const { return mShadowOn; }
    float frameCostMs() const { return mFrameCostMs; }
    // 外部（App）把「本帧 CPU 成本（不含 vsync 等待）」喂进来，用于动态降级判断
    void noteFrameCost(float ms);
    float roomElapsed() const { return mRoomElapsed; }
    const char* bannerText() const { return mBannerText.c_str(); }
    float bannerTimer() const { return mBannerTimer; }
    bool victory() const { return mVictory; }
    bool runOver() const { return !mPlayer.alive || mVictory; }
    float runTime() const { return mElapsed; }

    void restart() { reset(); }
    void setPoseDummy(bool show) { mShowPoseDummy = show; }
    bool poseDummy() const { return mShowPoseDummy; }
    void setAudio(AudioSystem* audio) { mAudio = audio; }
    // V1.9.0：武器模型/图标资产库（为空时手持武器回退程序化几何）
    void setAssets(AssetLibrary* assets) { mAssets = assets; }
    const AssetLibrary* assets() const { return mAssets; }

    // V1.10.0：当前手动槽的枪口世界坐标（子弹/弹道从这里出，和手持模型对齐）
    glm::vec3 debugMuzzlePosition() const;
    // V1.10.1：某个槽位的悬浮摆位（-1 / 未占用返回 visible=false）
    struct ShowcasePose debugShowcasePose(int slotIndex) const;
    // V1.10.0：正在出生预警（地面红叉）的敌人数
    int debugSpawnWarnCount() const;
    static constexpr float spawnWarnSeconds() { return 0.5f; }

    // —— 验证/测试专用（不影响正式玩法）——
    void debugPlacePlayer(const glm::vec3& pos, float yawDeg);
    void debugSpawnEnemyAt(const glm::vec3& pos);
    void debugSpawnEnemyOfType(EnemyType type, const glm::vec3& pos, bool reinforce = false);
    void debugClearEnemies();
    // V1.10.12：把出生生长动画直接推到满（截图 / 模型尺寸自检用）
    // V1.10.15：尸体统一盒体（按体型分档）与存留时长，渲染与自检共用同一套数值
    // V1.10.28：盒体改成小号木箱（箱体 / 顶板 / 2 条横板 = 4 件），更小更矮
    static glm::vec3 corpseBoxSize(float enemyScale);
    static int corpseCrateParts() { return 4; }
    static float corpseLifetime() { return 4.0f; }
    // V1.10.29：第一关黄昏氛围常量（渲染与自检共用；薄雾从 9 m 起、密度 0.012/m，空气尘 32 颗）
    static float cityFogDensity() { return 0.016f; }
    static float cityFogStart() { return 7.0f; }
    static int cityDustCount() { return 32; }
    // V1.10.31：第一关黄昏半球环境光（比 V1.10.29 回补一档，但保持暖暗、不发白）
    // V1.10.32：再提一档（天空 0.52 / 地面 0.24），目标同机位平均亮度街口 ≈100、店面 ≈75
    static glm::vec3 cityAmbientSky() { return glm::vec3(0.44f, 0.39f, 0.40f); }
    static glm::vec3 cityAmbientGround() { return glm::vec3(0.19f, 0.16f, 0.15f); }

    // V1.10.14：截图用——直接给场上敌人设置受击闪白，验证贴图在闪白时仍正常
    void debugFlashEnemies(float v) {
        for (Enemy& e : mEnemies) e.hitFlash = v;
    }
    // V1.10.15：截图用——直接让场上敌人正面朝向玩家（不等平滑转身跑完）
    // V1.10.16：与 updateEnemies 用同一条公式（模型本地正面 -Z），避免截图与实战朝向不一致
    void debugFaceEnemiesToPlayer() {
        for (Enemy& e : mEnemies) {
            const float dx = mPlayer.pos.x - e.pos.x;
            const float dz = mPlayer.pos.z - e.pos.z;
            if (dx * dx + dz * dz > 1.0e-6f) e.yawDeg = glm::degrees(std::atan2(-dx, -dz));
        }
    }
    // V1.10.42：截图用——场上第 index 只敌人的动画参数（x 走路相位 / y 攻击 / z 受击 / w 体型档），
    // 让「动作序列」截图能等到前倾拉满的那一帧，而不是靠固定步数猜时机
    glm::vec4 debugEnemyAnim(int index) const {
        if (index < 0 || index >= static_cast<int>(mEnemies.size())) return glm::vec4(0.0f);
        return enemyAnimParams(mEnemies[static_cast<size_t>(index)]);
    }
    glm::vec3 debugEnemyPos(int index) const {
        if (index < 0 || index >= static_cast<int>(mEnemies.size())) return glm::vec3(0.0f);
        return mEnemies[static_cast<size_t>(index)].pos;
    }
    // V1.10.42：截图用——把某只敌人挪到指定位置（只动坐标，不动状态机 / 血量）
    void debugPlaceEnemy(int index, const glm::vec3& pos) {
        if (index < 0 || index >= static_cast<int>(mEnemies.size())) return;
        Enemy& e = mEnemies[static_cast<size_t>(index)];
        e.pos = glm::vec3(pos.x, 0.0f, pos.z);
    }
    void debugFinishSpawnAnims() {
        for (Enemy& e : mEnemies) {
            e.spawnAnim = 1.0f;
            e.hitFlash = 0.0f;   // 出生闪白会盖住配色，截图 / 颜色断言前清零
        }
    }
    void debugSwitchWeapon(int index) { selectSlot(index); }
    void debugEquipWeapon(int slot, WeaponId id, int tier);
    void debugClearSlots();
    void debugSetLevel(int level);
    void debugEnableRooms(bool enable) { mRoomsEnabled = enable; }
    void debugAddXp(float amount) { addXp(amount); }
    void debugStartRoom(int index);
    void debugKillAll();
    std::vector<CardChoice> debugRollCardsNow() { return rollCards(); }
    void debugSpawnPickup(const glm::vec3& pos, float xp, int currency);
    void debugCollectPickups();
    void debugAddCurrency(int amount) { mCurrency += amount; }
    // 测试用：自动处理卡牌/商店/替换弹窗，保证房间循环能推进
    void debugAutoResolve();
    void debugOpenShop() { openShop(); }
    void debugClearPickups() { mPickups.clear(); }
    // 测试用：按道具 id 直接施加一层（验证拾取范围 / 叠加等）
    bool debugApplyItem(const char* id);
    // 测试用：改生命值（验证升级补血 / 进节点回满）
    void debugSetHp(float hp) { mPlayer.hp = std::max(0.0f, std::min(mPlayer.maxHp, hp)); }
    // 测试用：换随机种子（商店抽样验证用）
    void debugSetRng(unsigned int seed) { mRng = seed; }
    // 测试用：清空道具层数（对照测试用）
    void debugResetItems() { mItemStacks.assign(passiveItems().size(), 0); mOwnedMech.clear(); }
    RunMods& debugMods() { return mMods; }
    int debugEnemiesAlive() const { return enemiesAlive(); }
    glm::vec3 debugEyePosition() const;
    void clampToRoom();
    // —— V1.4 验证专用 ——
    void debugSetSpawning(bool enabled) { mSpawningEnabled = enabled; }
    void debugForceRoomEnd() { mSpawnBudget = 0; }
    // V1.6 波次验证：直接结束当前波 / 改倒计时
    void debugEndWave() { if (mPhase == WavePhase::Battle) endWave(mWaveTimer <= 0.0f); }
    void debugSetWaveTime(float seconds) { mWaveTimer = seconds; }
    // V1.7 随机出生分布验证：按正式刷怪规则采样一个出生点（不实际生成敌人）
    glm::vec3 debugSampleSpawnPoint() const { return sampleSpawnPoint(EnemyType::Grunt); }
    glm::vec3 debugSampleSpawnPointOf(EnemyType type) const { return sampleSpawnPoint(type); }
    int debugBulletCount() const { return static_cast<int>(mBullets.size()); }
    float debugBulletDamageSum() const;
    int debugVolleyShots() const { return mVolleyShots; }
    // 测试用：精英 / Boss 弹幕冷却清零，下一次蓄力立即开始
    void debugReadyVolley();
    // —— V1.10.11 第一关 BOSS 验证 / 截图 ——
    void debugSpawnBossAt(const glm::vec3& pos, bool windup);
    void debugKillBoss();
    int debugBossCount() const;
    float debugBossHp() const;
    float debugBossMaxHp() const;
    bool debugBossWindingUp() const;
    bool debugBossDashing() const;
    bool debugBossRecovering() const;
    void debugClearBullets() { mBullets.clear(); }
    int debugDamageNumbersAlive() const;
    int debugDamageNumberCap() const { return mDamageNumberMax; }
    int debugRefundValue(int weaponId, int tier) const { return weaponRefundValue(weaponId, tier); }
    int debugShopNodesPassed() const { return shopNodesPassed(); }
    // V1.4.4 测试用：把某个货架格强制放成武器（含阶数），用于验证「买 T2 / 满槽替换」通路
    void debugForceShopWeapon(int index, WeaponId id, int tier);
    void debugSpawnDamage(int enemyIndex, float value, bool crit) { spawnDamageNumber(enemyIndex, value, crit); }
    // —— V1.4.3 性能验证专用 ——
    void debugEvaluatePerformance() { evaluatePerformance(); }
    int debugBatchRemaining() const { return mBatchRemaining; }
    void debugSetFrameCost(float ms) { mFrameCostMs = ms; }

private:
    struct RayHit {
        bool hit = false;
        float t = 1.0e9f;
        glm::vec3 point{0.0f};
        glm::vec3 normal{0.0f};
        int enemyIndex = -1;
    };

    struct AimTarget {
        bool valid = false;
        glm::vec3 point{0.0f};
        int enemyIndex = -1;
        float distance = 0.0f;
    };

    // 更新
    void updateCamera();
    void updatePlayer(float dt, const GameInput& input);
    void updatePoison(float dt);
    void separatePlayerFromEnemies(const GameInput& input);   // V1.10.26
    void updateWeapons(float dt, const GameInput& input);
    void updateBeamSlot(int slotIndex, WeaponSlot& slot, const WeaponDef& def, float dt, bool wantFire);
    void updateEnemies(float dt);
    void updateFx(float dt);
    void updateRoom(float dt);
    // V1.7：敌人弹幕推进 / 发射
    void updateEnemyBullets(float dt);
    void fireVolley(Enemy& enemy);
    void spawnBullet(const glm::vec3& pos, const glm::vec3& vel, float damage, const glm::vec3& color, bool boss,
                     float life);

    // 武器
    void selectSlot(int index);
    void equipWeapon(int slot, WeaponId id, int tier);
    void recomputeEquipped();
    void fireHitscanSlot(int slotIndex, WeaponSlot& slot, const WeaponDef& def, const glm::vec3& dir,
                         bool manual);
    void meleeSlot(int slotIndex, WeaponSlot& slot, const WeaponDef& def, const glm::vec3& dir,
                   bool manual);
    void explodeAt(const glm::vec3& center, const WeaponDef& def, int tier, int excludeIndex);
    RayHit castShot(const glm::vec3& origin, const glm::vec3& dir, float range);
    AimTarget pickTarget(float range, bool requireLos) const;
    glm::vec3 spreadDirection(const glm::vec3& forward, float spreadDeg);
    float damageMultiplier(const WeaponDef& def, const Enemy& enemy) const;
    float rollCrit(float base, float extraChance = 0.0f) const;

    // 战斗结算
    void damageEnemy(int index, float amount, const glm::vec3& dir);
    void damagePlayer(float amount);
    void onEnemyKilled(Enemy& enemy);
    void spawnDeathFx(const Enemy& enemy);
    void spawnHitSpark(const glm::vec3& pos, const glm::vec3& normal, bool onEnemy);   // V1.10.39
    void emitEmergeStep(const Enemy& enemy);
    void resolveAttack(Enemy& enemy);
    void trimCorpses();

    // 房间：预算式连续涌入（GDD v0.9 §1.5）
    void startRoom(int index);
    // V1.10.8：按当前关卡的难度倍率缩放波次（刷怪总数 / 批间隔 / 同时进攻数 / 限时）
    RoomNode scaledNode(int index) const;
    void buildSpawnPlan(const RoomNode& node);
    // wholeBatch = 进节点首帧整批刷出；其余批按 spawnPerFrame 分摊到多帧（V1.4.3）
    void spawnBatch(bool wholeBatch = false);
    void spawnElite();
    void spawnPendingBoss();
    // V1.7：随机出生采样（边缘带 + 内部随机，远离玩家 / 不叠怪；失败回退固定出怪点）
    glm::vec3 sampleSpawnPoint(EnemyType type) const;
    // 波次收尾：清普通怪 → 结算面板（Settle）→ 升级（LevelUp）→ 商店（Shop）
    void endWave(bool timeout);
    void advanceAfterSettle();
    void wipeNormalEnemies();
    float roomSpawnCap() const;
    // 降级评估：只在波次边界（进节点 / 刷完一批）调用一次，带滞回
    void evaluatePerformance();

    // 伤害数字池
    void spawnDamageNumber(int enemyIndex, float value, bool crit);
    void updateDamageNumbers(float dt);

    // 掉落物
    void spawnPickup(const glm::vec3& pos, float xp, float gold);
    void updatePickups(float dt);
    // 货币浮点累计（GDD v0.9：每核心 3.4）→ 取整入账
    void addGold(float amount);

    // 商店 / 武器
    void openShop();
    void finalizePurchase(int index);
    void buildShopItems();
    // V1.10.6：锁定卡是否还买得到 / 跨回合后重算武器的装备动作
    bool shopItemBuyable(const ShopItem& it) const;
    void refreshShopItemAction(ShopItem& it) const;
    void finishCurrentCard();
    int shopNodesPassed() const;
    int weaponRefundValue(int weaponId, int tier) const;
    int weakestSlot() const;
    void confirmReplace(int choice);

    // 成长
    void addXp(float amount);
    void openCards();
    std::vector<CardChoice> rollCards();
    std::vector<CardChoice> buildWeaponCards() const;
    static CardChoice debugMakeCard(const CardDef& def);
    void applyCard(const CardChoice& card);
    bool tryApplyCard(const CardChoice& card);
    void applyItemEffect(const CardDef& def, int totalStacks);
    int itemIndex(const CardDef& def) const;
    void healPlayer(float amount);

    // 杂项
    void setBanner(const char* text, float seconds);
    glm::vec3 enemyEye(const Enemy& enemy) const;
    float randomRange(float lo, float hi) const;
    const LevelDef& currentLevel() const;   // V1.8：当前关卡定义（难度倍率 / 主题）
    void applyLevelScene();                 // V1.8.1：按关卡主题重建房间（实验室 / 庭院）
    void spawnEnemyAt(EnemyType type, const glm::vec3& pos, bool reinforce, bool waveScale = true);
    // V1.10.0：手持武器摆位（统一给 buildScene 与枪口位置用）
    struct ViewmodelPose viewmodelPoseAt(int slotIndex) const;
    // V1.10.1：悬浮武器（未选中的已装备槽）摆位与开火枪口；无悬浮位返回 visible=false
    struct ShowcasePose showcasePoseForSlot(int slotIndex) const;
    int showcaseCount() const;
    int showcaseIndexForSlot(int slotIndex) const;

    Room& mRoom;
    const GameParams& mParams;

    Camera mCamera;
    PlayerState mPlayer;
    WeaponState mWeapons;
    RunMods mMods;
    std::vector<Enemy> mEnemies;
    std::vector<ShotRecord> mShotRecords;
    std::vector<TracerFx> mTracers;
    std::vector<ImpactFx> mImpacts;
    std::vector<ExplosionFx> mExplosions;
    std::vector<BurstParticle> mBurstParticles;
    std::vector<BurstRing> mBurstRings;
    std::vector<BeamFx> mBeams;
    std::vector<EnemyBullet> mBullets;   // V1.7：精英 / Boss 弹幕
    int mVolleyShots = 0;                // 本局已发射的弹幕发数（自检用）
    std::vector<Pickup> mPickups;
    struct DelayedBlast {
        glm::vec3 pos{0.0f};
        float delay = 0.35f;
        WeaponDef def;
        int exclude = -1;
    };
    std::vector<DelayedBlast> mDelayedBlasts;
    GameStats mStats;
    AudioSystem* mAudio = nullptr;
    AssetLibrary* mAssets = nullptr;

    // 成长
    int mLevel = 1;
    float mXp = 0.0f;
    float mXpNeed = 70.0f;
    int mPendingCards = 0;
    bool mCardOpen = false;
    std::vector<CardChoice> mCards;
    int mCardsTaken = 0;
    float mCardFlash = 0.0f;
    int mCardRerolls = 0;        // 本次升级已刷新次数（每次升级重置）
    int mCardRerollPrice = 0;    // 下次刷新价格
    int mCurrency = 0;
    float mGoldCarry = 0.0f;               // 核心货币的浮点余数（每份材料可带小数）
    // —— V1.6 波次（Brotato 节奏）——
    WavePhase mPhase = WavePhase::Battle;
    float mWaveTimer = 30.0f;              // 本波剩余时间（HUD 倒计时）
    float mWaveLimit = 30.0f;              // 本波限时（精英/首领波更长）
    float mSettleTimer = 0.0f;             // 波末结算面板剩余展示时间
    bool mOvertime = false;                // 倒计时到点但精英/首领未死 → 加时清场
    int mNodeKills = 0;                    // 本波击杀数
    int mWaveElites = 0;                   // 本波精英总数（含精英房开场那只）
    int mWaveGold = 0;                     // 本波入账货币（结算面板）
    float mWaveXp = 0.0f;                  // 本波入账经验（结算面板）
    std::string mSettleTitle;
    std::vector<int> mItemStacks;          // 与 passiveItems() 同序的层数
    std::vector<std::string> mOwnedMech;   // 已获得的机制卡（唯一）

    // 商店
    bool mShopOpen = false;
    ShopItem mShopItems[4];
    // V1.10.6：锁定卡快照（mShopLocked[i] = 第 i 格是否锁定；mShopRestore[i] = 锁定时冻结的卡片）
    bool mShopLocked[4] = {false, false, false, false};
    ShopItem mShopRestore[4];
    int mShopRerolls = 0;
    int mShopRerollPrice = 0;
    int mShopFreeRerolls = 0;   // 本次进店剩余免费刷新次数
    int mShopNextRoom = -1;
    bool mShopNextIsBoss = false;

    // 满槽替换确认（V1.5：被替换的武器可选择出售换返还）
    struct PendingWeapon {
        bool active = false;
        int id = -1;            // 新武器
        int tier = 0;
        int slot = -1;          // 被替换的槽
        int replacedId = -1;    // 被替换的武器 id
        int refund = 0;         // 出售返还
        bool fromShop = false;  // 商店购买触发：取消时退款并恢复货架
        int shopIndex = -1;
        int shopPrice = 0;
        bool shopLocked = false;   // V1.10.6：取消替换时把锁定状态一并还原
    } mPendingWeapon;
    bool mReplaceOpen = false;
    std::string mNoticeText;         // V1.4.4：操作提示（货币不足 / 武器槽已满）
    float mNoticeTimer = 0.0f;

    // 房间（预算式连续涌入）
    int mRoomIndex = 0;
    int mZone = 0;
    // V1.8：当前关卡（0 起）+ 关卡选择面板是否打开
    int mLevelIndex = 0;
    bool mLevelSelectOpen = false;
    bool mPaused = false;              // V1.10.24：ESC 暂停

    bool mStartupSelect = false;   // V1.8.1：启动选关（不选不开打，Esc / M 不可关闭）
    int mWaveTotal = 0;          // 本节点总预算（含精英/首领）
    int mSpawnBudget = 0;        // 还没刷出来的预算
    int mSpawnCap = 14;          // 同屏总上限（按区域，见 GameParams::zoneScreenCap）
    int mSpecialCap = 1;         // 精英/首领预留名额（见 GameParams::zoneSpecialCap）
    bool mBossPending = false;   // 层末 Boss 还没刷（与最后一波一起登场）
    bool mWaveBossSpawned = false;   // V1.10.25：本波首领已开场登场（死后立即通关）
    int mAttackersCap = 4;
    int mBatchRemaining = 0;     // 当前批还没刷出来的数量（V1.4.3：批量分摊到多帧）
    float mSpawnTimer = 0.0f;    // 距离下一批的冷却
    int mSpawnPlanIndex = 0;
    int mSpawnSide = 0;
    // V1.10.8：当前波次按关卡难度缩放后的副本（刷怪预算 / 批间隔 / 同时进攻数 / 限时都读它）
    RoomNode mNodeScaled;
    bool mSpawningEnabled = true;
    int mNextEnemyUid = 1;
    std::vector<EnemyType> mSpawnPlan;
    float mRoomElapsed = 0.0f;
    bool mVictory = false;
    std::string mBannerText;
    float mBannerTimer = 0.0f;

    // 反馈层（GDD v0.9 §4）
    std::vector<DamageNumber> mDamageNumbers;
    int mDamageNumberMax = 48;
    bool mEliteWeaponDropped = false;
    float mFrameMsAvg = 16.0f;   // 简易帧时均值，用于伤害数字合并降级
    mutable bool mLastCrit = false;   // rollCrit 的副作用：本次结算是否暴击（伤害数字配色）

    // V1.4.3 性能：帧 CPU 成本 + 降级开关缓存（带滞回，只在波次边界更新）
    float mFrameCostMs = 16.0f;
    bool mOutlineOn = true;
    bool mShadowOn = true;

    float mElapsed = 0.0f;
    int mFrameIndex = 0;
    bool mShowPoseDummy = false;
    bool mRoomsEnabled = true;
    bool mPlayerMoving = false;   // V1.7：本帧是否在移动（散布惩罚 / 准心显示）

    float mHitmarkerTime = 0.0f;
    bool mHitmarkerKill = false;
    int mHitmarkerTick = -1;

    mutable unsigned int mRng = 0x9E3779B9u;
};

} // namespace kese
