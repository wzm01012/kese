#pragma once
#include <glm/glm.hpp>
#include <vector>
#include "core/Params.h"
#include "game/Room.h"
#include "game/Weapon.h"
#include "gfx/Camera.h"
#include "gfx/Scene.h"

namespace kese {

class AudioSystem;

struct GameInput {
    glm::vec2 move{0.0f};   // x = 右, y = 前
    glm::vec2 look{0.0f};   // 度
    bool fire = false;
    bool dash = false;
    bool reload = false;
    bool restart = false;
    bool autoAim = false;   // 稳定性测试的自动驾驶
    int weaponSwitch = -1;  // 数字键 1-4 → 0-3，-1 = 无
    int weaponCycle = 0;    // 滚轮：+1 下一把 / -1 上一把
};

struct PlayerState {
    glm::vec3 pos{0.0f};
    float yawDeg = 0.0f;
    float pitchDeg = 0.0f;
    float hp = 100.0f;
    float maxHp = 100.0f;
    float dashTimer = 0.0f;
    float dashCooldown = 0.0f;
    float invulnTimer = 0.0f;
    glm::vec3 dashDir{0.0f, 0.0f, -1.0f};
    bool alive = true;
    float hurtFlash = 0.0f;
    float dodgeFlash = 0.0f;
};

struct WeaponState {
    // 当前武器（0 步枪 / 1 炮 / 2 刀 / 3 激光枪）
    int index = 0;
    int ammo = 24;                                   // 当前武器弹药；-1 = 不耗弹药
    int ammoSlot[kWeaponCount] = {24, 4, -1, 0};     // 各武器独立弹药，切枪不补弹
    float energy = 0.0f;                             // 激光能量
    float energySlot[kWeaponCount] = {0.0f, 0.0f, 0.0f, 100.0f};

    bool reloading = false;
    float reloadTimer = 0.0f;
    float fireTimer = 0.0f;
    float sinceShot = 99.0f;
    float recoilPitch = 0.0f;
    float recoilYaw = 0.0f;
    float punchPitch = 0.0f;
    float punchYaw = 0.0f;
    float muzzleTimer = 0.0f;

    // 激光过热
    bool overheated = false;
    float overheatTimer = 0.0f;
    bool beamActive = false;
    glm::vec3 beamStart{0.0f};
    glm::vec3 beamEnd{0.0f};

    // 近战挥砍 / 切枪动画计时
    float swingTimer = 0.0f;
    float switchTimer = 0.0f;
};

struct Enemy {
    enum class State { Chase, Windup, Recover, Dead };
    glm::vec3 pos{0.0f};
    float yawDeg = 0.0f;
    float hp = 75.0f;
    float maxHp = 75.0f;
    State state = State::Chase;
    float stateTime = 0.0f;
    float attackCd = 0.0f;
    float hitFlash = 0.0f;
    float spawnAnim = 0.0f;
    float firstHitTime = -1.0f;
    float deathTime = 0.0f;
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

class Game {
public:
    Game(Room& room, const GameParams& params);

    void reset();
    void update(float dt, const GameInput& input);
    void buildScene(SceneView& out, bool includeViewmodel = true) const;

    const Camera& camera() const { return mCamera; }
    const PlayerState& player() const { return mPlayer; }
    const WeaponState& weapon() const { return mWeapon; }
    const GameStats& stats() const { return mStats; }
    const std::vector<Enemy>& enemies() const { return mEnemies; }
    const std::vector<ShotRecord>& shots() const { return mShotRecords; }
    const std::vector<ExplosionFx>& explosions() const { return mExplosions; }
    WeaponId weaponId() const { return static_cast<WeaponId>(mWeapon.index); }
    WeaponDef currentWeaponDef() const { return weaponDef(weaponId(), mParams); }
    float hitmarkerTime() const { return mHitmarkerTime; }
    bool hitmarkerKill() const { return mHitmarkerKill; }
    int hitmarkerTick() const { return mHitmarkerTick; }
    int frameIndex() const { return mFrameIndex; }
    float demoTimer() const { return mDemoTimer; }
    bool demoFinished() const { return mDemoFinished; }
    float elapsed() const { return mElapsed; }
    void markHitmarkerDrawn(int tick) { mStats.hitmarkerLatencyFrames = tick - mHitmarkerTick; }
    void restart() { reset(); }
    void setPoseDummy(bool show) { mShowPoseDummy = show; }
    bool poseDummy() const { return mShowPoseDummy; }
    void setAudio(AudioSystem* audio) { mAudio = audio; }

    // —— 验证/测试专用（不影响正式玩法）——
    void debugPlacePlayer(const glm::vec3& pos, float yawDeg);
    void debugSpawnEnemyAt(const glm::vec3& pos);
    void debugClearEnemies();
    void debugSwitchWeapon(int index) { switchWeapon(index); }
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

    void updateCamera();
    void updatePlayer(float dt, const GameInput& input);
    void updateWeapon(float dt, const GameInput& input);
    void updateEnemies(float dt);
    void updateFx(float dt);
    void resolveAttack(Enemy& enemy);
    void spawnEnemy(int slot);
    void trimCorpses();
    void damageEnemy(int index, float amount, const glm::vec3& dir);
    void damagePlayer(float amount);
    void switchWeapon(int index);
    void startReload();
    void fireHitscan(const WeaponDef& def, bool explosive);
    void knifeSwing();
    void updateLaser(float dt, bool firing);
    void explodeAt(const glm::vec3& center, const WeaponDef& def, int excludeIndex);
    RayHit castShot(const glm::vec3& origin, const glm::vec3& dir, float range);
    glm::vec3 spreadDirection(const glm::vec3& forward, float spreadDeg);
    glm::vec3 enemyEye(const Enemy& enemy) const;
    float randomRange(float lo, float hi);
    float weaponInterval() const;

    Room& mRoom;
    const GameParams& mParams;

    Camera mCamera;
    PlayerState mPlayer;
    WeaponState mWeapon;
    std::vector<Enemy> mEnemies;
    std::vector<ShotRecord> mShotRecords;
    std::vector<TracerFx> mTracers;
    std::vector<ImpactFx> mImpacts;
    std::vector<ExplosionFx> mExplosions;
    GameStats mStats;
    AudioSystem* mAudio = nullptr;

    float mElapsed = 0.0f;
    float mDemoTimer = 60.0f;
    bool mDemoFinished = false;
    float mSpawnTimer = 0.0f;
    int mFrameIndex = 0;
    bool mShowPoseDummy = false;

    float mHitmarkerTime = 0.0f;
    bool mHitmarkerKill = false;
    int mHitmarkerTick = -1;

    unsigned int mRng = 0x9E3779B9u;
};

} // namespace kese
