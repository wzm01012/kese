#pragma once
#include <glm/glm.hpp>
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
    int replaceSlot = -1;   // 槽满替换：0-5 选中要换掉的槽
    bool replaceCancel = false;
};

struct PlayerState {
    glm::vec3 pos{0.0f};
    float yawDeg = 0.0f;
    float pitchDeg = 0.0f;
    float hp = 190.0f;
    float maxHp = 190.0f;
    float shield = 0.0f;
    float dashTimer = 0.0f;
    float dashCooldown = 0.0f;
    float invulnTimer = 0.0f;
    glm::vec3 dashDir{0.0f, 0.0f, -1.0f};
    bool alive = true;
    float hurtFlash = 0.0f;
    float dodgeFlash = 0.0f;
};

// 一个武器槽的运行时状态（弹药/能量/射速计时全部独立）
struct WeaponSlot {
    int weaponId = -1;      // -1 = 空槽
    int tier = 0;           // 0/1/2 → T1/T2/T3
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

    bool occupied() const { return weaponId >= 0; }
};

struct WeaponState {
    WeaponSlot slots[kMaxSlots];
    int unlocked = 2;   // 随等级解锁的槽数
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
    glm::vec3 pos{0.0f};
    float yawDeg = 0.0f;
    float hp = 75.0f;
    float maxHp = 75.0f;
    float damage = 8.0f;
    float speed = 2.9f;
    float radius = 0.34f;
    float attackRange = 1.7f;
    float xp = 24.0f;
    float scale = 1.0f;
    bool ranged = false;
    bool reinforce = false;
    glm::vec3 color{0.78f, 0.36f, 0.30f};
    State state = State::Chase;
    float stateTime = 0.0f;
    float attackCd = 0.0f;
    float hitFlash = 0.0f;
    float spawnAnim = 0.0f;
    float firstHitTime = -1.0f;
    float deathTime = 0.0f;
    float slideTimer = 0.0f;   // 撞到掩体后沿墙滑行的剩余时间
    float slideSign = 1.0f;
    int slot = 0;
    bool alive = true;
};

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

// 击杀掉落的经验/货币拾取物（两者共用资源）
struct Pickup {
    glm::vec3 pos{0.0f};
    float xp = 0.0f;
    int currency = 0;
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
    CardKind kind = CardKind::Attr;
    std::string name;
    std::string desc;
    int rarity = 1;
    const CardDef* def = nullptr;   // 属性 / 机制
    int weaponId = -1;              // 武器卡：目标武器
    int action = 0;                 // 0 装填空槽 / 1 升阶 / 2 替换最弱
    int targetSlot = -1;            // 升阶/替换时的槽位提示
};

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
    const std::vector<ShotRecord>& shots() const { return mShotRecords; }
    const std::vector<ExplosionFx>& explosions() const { return mExplosions; }
    const std::vector<Pickup>& pickups() const { return mPickups; }
    int currency() const { return mCurrency; }
    int pickupsAlive() const;
    // 当前磁吸半径（基础值 + 拾取范围属性加成）
    float pickupMagnetRadius() const;
    const std::vector<BeamFx>& beams() const { return mBeams; }
    const RunMods& mods() const { return mMods; }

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

    // —— 槽满时的武器替换选择 ——
    bool replaceOpen() const { return mReplaceOpen; }
    int pendingWeaponId() const { return mPendingWeapon.id; }
    void chooseReplacement(int slot);
    void cancelReplacement();

    // —— 房间 / 节点 ——
    int roomIndex() const { return mRoomIndex; }
    int roomTotal() const { return roomNodeCount(); }
    const char* roomName() const;
    int zone() const { return mZone; }
    bool roomIsElite() const;
    bool roomIsBoss() const;
    int waveIndex() const { return mWave; }
    int reinforceCount() const { return mReinforce; }
    int enemiesAlive() const;
    int enemiesTotal() const { return mWaveTotal; }
    float roomElapsed() const { return mRoomElapsed; }
    float minTimeRemaining() const;
    float waveGap() const { return mWaveGap; }
    const char* bannerText() const { return mBannerText.c_str(); }
    float bannerTimer() const { return mBannerTimer; }
    bool victory() const { return mVictory; }
    bool runOver() const { return !mPlayer.alive || mVictory; }
    float runTime() const { return mElapsed; }

    void restart() { reset(); }
    void setPoseDummy(bool show) { mShowPoseDummy = show; }
    bool poseDummy() const { return mShowPoseDummy; }
    void setAudio(AudioSystem* audio) { mAudio = audio; }

    // —— 验证/测试专用（不影响正式玩法）——
    void debugPlacePlayer(const glm::vec3& pos, float yawDeg);
    void debugSpawnEnemyAt(const glm::vec3& pos);
    void debugSpawnEnemyOfType(EnemyType type, const glm::vec3& pos, bool reinforce = false);
    void debugClearEnemies();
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
    // 测试用：按卡 id 直接施加一张属性卡（验证拾取范围等新卡）
    bool debugApplyAttrCard(const char* id);
    RunMods& debugMods() { return mMods; }
    int debugEnemiesAlive() const { return enemiesAlive(); }
    glm::vec3 debugEyePosition() const;
    void clampToRoom();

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
    void updateWeapons(float dt, const GameInput& input);
    void updateBeamSlot(int slotIndex, WeaponSlot& slot, const WeaponDef& def, float dt, bool wantFire);
    void updateEnemies(float dt);
    void updateFx(float dt);
    void updateRoom(float dt);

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
    float rollCrit(float base) const;

    // 战斗结算
    void damageEnemy(int index, float amount, const glm::vec3& dir);
    void damagePlayer(float amount);
    void onEnemyKilled(Enemy& enemy);
    void resolveAttack(Enemy& enemy);
    void trimCorpses();

    // 房间
    void startRoom(int index);
    void spawnWave(int wave);
    void spawnReinforce();
    void completeRoom();

    // 掉落物
    void spawnPickup(const glm::vec3& pos, float xp, int currency);
    void updatePickups(float dt);

    // 商店 / 替换
    void openShop();
    void finalizePurchase(int index);
    void buildShopItems();
    void finishCurrentCard();
    void beginWeaponAcquire(int weaponId, int source, int shopIndex);

    // 成长
    void addXp(float amount);
    void openCards();
    std::vector<CardChoice> rollCards();
    std::vector<CardChoice> buildWeaponCards() const;
    static CardChoice debugMakeCard(const CardDef& def);
    void applyCard(const CardChoice& card);
    void healPlayer(float amount);

    // 杂项
    void setBanner(const char* text, float seconds);
    glm::vec3 enemyEye(const Enemy& enemy) const;
    float randomRange(float lo, float hi) const;
    void spawnEnemyAt(EnemyType type, const glm::vec3& pos, bool reinforce);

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
    std::vector<BeamFx> mBeams;
    std::vector<Pickup> mPickups;
    GameStats mStats;
    AudioSystem* mAudio = nullptr;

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

    // 商店
    bool mShopOpen = false;
    ShopItem mShopItems[4];
    int mShopRerolls = 0;
    int mShopRerollPrice = 0;
    int mShopNextRoom = -1;
    bool mShopNextIsBoss = false;

    // 槽满替换
    struct PendingWeapon {
        bool active = false;
        int id = -1;
        int tier = 0;
        int source = 0;    // 0 = 升级卡 / 1 = 商店
        int shopIndex = -1;
    } mPendingWeapon;
    bool mReplaceOpen = false;

    // 房间
    int mRoomIndex = 0;
    int mZone = 0;
    int mWave = 0;
    float mWaveGap = 0.0f;
    int mReinforce = 0;
    int mWaveTotal = 0;
    float mRoomElapsed = 0.0f;
    bool mVictory = false;
    std::string mBannerText;
    float mBannerTimer = 0.0f;

    float mElapsed = 0.0f;
    int mFrameIndex = 0;
    bool mShowPoseDummy = false;
    bool mRoomsEnabled = true;

    float mHitmarkerTime = 0.0f;
    bool mHitmarkerKill = false;
    int mHitmarkerTick = -1;

    mutable unsigned int mRng = 0x9E3779B9u;
};

} // namespace kese
