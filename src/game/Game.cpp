#include "game/Game.h"
#include "core/Audio.h"
#include "core/Profiler.h"
#include "game/AssetLibrary.h"
#include "game/EnemyModel.h"
#include "game/Viewmodel.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/norm.hpp>

namespace kese {
namespace {

constexpr float kPi = 3.14159265358979f;

bool rayCapsule(const glm::vec3& ro, const glm::vec3& rd, const glm::vec3& a, const glm::vec3& b,
                float radius, float& tOut) {
    const glm::vec3 ba = b - a;
    const float baLen2 = glm::dot(ba, ba);
    const glm::vec3 oa = ro - a;
    const float rdDotBa = glm::dot(rd, ba);
    const float oaDotBa = glm::dot(oa, ba);
    const glm::vec3 rdPerp = rd - ba * (rdDotBa / baLen2);
    const glm::vec3 oaPerp = oa - ba * (oaDotBa / baLen2);

    const float A = glm::dot(rdPerp, rdPerp);
    const float B = 2.0f * glm::dot(rdPerp, oaPerp);
    const float C = glm::dot(oaPerp, oaPerp) - radius * radius;

    float best = 1.0e9f;
    if (A > 1.0e-8f) {
        const float disc = B * B - 4.0f * A * C;
        if (disc >= 0.0f) {
            const float sq = std::sqrt(disc);
            const float candidates[2] = {(-B - sq) / (2.0f * A), (-B + sq) / (2.0f * A)};
            for (float t : candidates) {
                if (t < 0.0f) continue;
                const float along = oaDotBa + t * rdDotBa;
                if (along >= 0.0f && along <= baLen2) best = std::min(best, t);
            }
        }
    }

    const glm::vec3 caps[2] = {a, b};
    for (const glm::vec3& c : caps) {
        const glm::vec3 oc = ro - c;
        const float bq = 2.0f * glm::dot(oc, rd);
        const float cq = glm::dot(oc, oc) - radius * radius;
        const float disc = bq * bq - 4.0f * cq;
        if (disc >= 0.0f) {
            const float t = (-bq - std::sqrt(disc)) * 0.5f;
            if (t >= 0.0f) best = std::min(best, t);
        }
    }

    if (best > 1.0e8f) return false;
    tOut = best;
    return true;
}

glm::mat4 boxMatrix(const glm::vec3& center, const glm::vec3& size) {
    glm::mat4 m(1.0f);
    m = glm::translate(m, center);
    m = glm::scale(m, size);
    return m;
}

// V1.10.12：敌人模型部件 → 引擎图元（模型数据本身不依赖 GL，--verify 可直接断言）
const Mesh& enemyPartMesh(EnemyMeshKind kind) {
    switch (kind) {
        case EnemyMeshKind::Cylinder: return prims::cylinder();
        case EnemyMeshKind::Sphere:   return prims::sphere();
        case EnemyMeshKind::Cone:     return prims::cone();
        case EnemyMeshKind::Torus:    return prims::torus();
        case EnemyMeshKind::Cube:     break;
        default:                      break;
    }
    return prims::cube();
}

glm::mat4 segmentMatrix(const glm::vec3& a, const glm::vec3& b, float thickness) {
    const glm::vec3 delta = b - a;
    const float len = glm::length(delta);
    if (len < 1.0e-5f) return glm::mat4(1.0f);
    const glm::vec3 z = delta / len;
    const glm::vec3 up = std::abs(z.y) > 0.99f ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::vec3 x = glm::normalize(glm::cross(up, z));
    const glm::vec3 y = glm::cross(z, x);
    glm::mat4 rot(1.0f);
    rot[0] = glm::vec4(x, 0.0f);
    rot[1] = glm::vec4(y, 0.0f);
    rot[2] = glm::vec4(z, 0.0f);
    glm::mat4 m = glm::translate(glm::mat4(1.0f), (a + b) * 0.5f);
    m = m * rot;
    m = glm::scale(m, glm::vec3(thickness, thickness, len));
    return m;
}

const char* tierLabel(int tier) {
    static const char* kLabels[kMaxTier] = {"T1", "T2", "T3", "T4"};
    return kLabels[std::clamp(tier, 0, kMaxTier - 1)];
}

// 绕 Y 轴旋转（弹幕扇形 / 环形展开用）
glm::vec3 rotateY(const glm::vec3& v, float rad) {
    const float c = std::cos(rad);
    const float s = std::sin(rad);
    return glm::vec3(v.x * c + v.z * s, v.y, -v.x * s + v.z * c);
}

} // namespace

Game::Game(Room& room, const GameParams& params) : mRoom(room), mParams(params) { reset(); }

void Game::reset() {
    mMods = RunMods{};

    mPlayer = PlayerState{};
    mPlayer.pos = mRoom.playerSpawn();
    mPlayer.pos.y = 0.0f;
    mPlayer.yawDeg = 0.0f;
    mPlayer.pitchDeg = 0.0f;
    mPlayer.maxHp = mParams.playerMaxHp;
    mPlayer.hp = mPlayer.maxHp;
    mPlayer.alive = true;

    mWeapons = WeaponState{};
    mWeapons.unlocked = maxSlotsForLevel(1, mParams);   // GDD v0.8：恒 6 槽
    mWeapons.selected = 0;
    equipWeapon(0, WeaponId::Rifle, 0);
    equipWeapon(1, WeaponId::Pistol, 0);

    mEnemies.clear();
    mShotRecords.clear();
    mTracers.clear();
    mImpacts.clear();
    mExplosions.clear();
    mBurstParticles.clear();
    mBurstRings.clear();
    mBeams.clear();
    mBullets.clear();
    mVolleyShots = 0;
    mStats = GameStats{};
    mHitmarkerTime = 0.0f;
    mHitmarkerKill = false;
    mHitmarkerTick = -1;

    mLevel = 1;
    mXp = 0.0f;
    mXpNeed = xpNeedForLevel(1, mParams);
    mPendingCards = 0;
    mCardOpen = false;
    mCards.clear();
    mCardsTaken = 0;
    mCardFlash = 0.0f;

    mElapsed = 0.0f;
    mFrameIndex = 0;
    mRng = 0x9E3779B9u;
    mVictory = false;
    mPickups.clear();
    // V1.8：关卡自选——起始等级 / 额外货币由关卡定义给（第一关 = 1 级 / 无额外货币）
    const LevelDef& level = currentLevel();
    mCurrency = economyTuning().startGold + level.startGoldBonus;
    mLevel = std::max(level.startLevel, 1);
    mXpNeed = xpNeedForLevel(mLevel, mParams);
    mGoldCarry = 0.0f;
    mNodeKills = 0;
    mPhase = WavePhase::Battle;
    mWaveTimer = 30.0f;
    mWaveLimit = 30.0f;
    mSettleTimer = 0.0f;
    mOvertime = false;
    mWaveGold = 0;
    mWaveXp = 0.0f;
    mSettleTitle.clear();
    mItemStacks.assign(passiveItems().size(), 0);
    mOwnedMech.clear();
    mShopOpen = false;
    mShopRerolls = 0;
    mShopRerollPrice = rerollPriceFor(0);
    mShopFreeRerolls = 0;
    mShopNextRoom = -1;
    mShopNextIsBoss = false;
    // V1.10.6：新开一局清空货架锁定
    for (int i = 0; i < 4; ++i) {
        mShopLocked[i] = false;
        mShopRestore[i] = ShopItem{};
    }
    mPendingWeapon = PendingWeapon{};
    mReplaceOpen = false;
    mNoticeText.clear();
    mNoticeTimer = 0.0f;
    mDamageNumbers.clear();
    mDamageNumberMax = mParams.softwareRenderer ? mParams.damageNumSoft : mParams.damageNumHw;
    mEliteWeaponDropped = false;
    mFrameMsAvg = 16.0f;
    mFrameCostMs = 16.0f;
    mOutlineOn = mParams.outlines;
    mShadowOn = mParams.shadows;
    mBatchRemaining = 0;
    mBannerText.clear();
    mBannerTimer = 0.0f;

    startRoom(0);
    updateCamera();
}

float Game::randomRange(float lo, float hi) const {
    mRng = mRng * 1664525u + 1013904223u;
    const float unit = static_cast<float>((mRng >> 8) & 0xFFFFFFu) / static_cast<float>(0xFFFFFFu);
    return lo + (hi - lo) * unit;
}

glm::vec3 Game::debugEyePosition() const { return mCamera.position; }

// ============================================================================
//  V1.8：关卡自选 + 攻击距离
// ============================================================================
const LevelDef& Game::currentLevel() const {
    const auto& levels = levelDefs();
    if (levels.empty()) {
        static const LevelDef kFallback;
        return kFallback;
    }
    const int i = std::clamp(mLevelIndex, 0, static_cast<int>(levels.size()) - 1);
    return levels[static_cast<size_t>(i)];
}

const char* Game::levelName() const { return currentLevel().name; }

// V1.8.1：关卡主题 → 房间场景（炼金实验室 / 阳光庭院），切关时重建房间几何与光照
// V1.10.3：新增第三关雾沼湿地（悬崖围合的沼泽场地）
// V1.10.8：新增第一关城市街区（十字路口 / 砖楼店铺），原三关顺延
void Game::applyLevelScene() {
    const LevelDef& level = currentLevel();
    RoomTheme theme = RoomTheme::LabDark;
    if (level.theme == LevelTheme::City) {
        theme = RoomTheme::CityStreet;
    } else if (level.theme == LevelTheme::Courtyard) {
        theme = RoomTheme::CourtyardSun;
    } else if (level.theme == LevelTheme::Marsh) {
        theme = RoomTheme::MarshWild;
    }
    mRoom.setTheme(theme);
    mRoom.rebuild(mParams);
}

void Game::chooseLevel(int index) {
    mLevelIndex = std::clamp(index, 0, std::max(levelDefCount() - 1, 0));
    mLevelSelectOpen = false;
    mStartupSelect = false;
    applyLevelScene();
    reset();   // 选关立即以该关起点重开本局（不需要先通关）
    char buf[128];
    std::snprintf(buf, sizeof(buf), "进入 %s · %s难度", levelName(), currentLevel().difficulty);
    setBanner(buf, 3.0f);
}

// 生效攻击距离：基础值 + 道具/属性加成，夹在 [attackRangeMin, attackRangeMax]
float Game::attackRange() const {
    return glm::clamp(mParams.attackRange + mMods.attackRangeAdd, mParams.attackRangeMin,
                      mParams.attackRangeMax);
}

// 命中过滤：只有与玩家水平距离在圈内的敌人才结算伤害（圈外完全不掉血）
bool Game::inAttackRange(const glm::vec3& pos) const {
    const float dx = pos.x - mPlayer.pos.x;
    const float dz = pos.z - mPlayer.pos.z;
    const float r = attackRange();
    return dx * dx + dz * dz <= r * r;
}

void Game::debugPlacePlayer(const glm::vec3& pos, float yawDeg) {
    mPlayer.pos = pos;
    mPlayer.pos.y = 0.0f;
    mPlayer.yawDeg = yawDeg;
    mPlayer.pitchDeg = 0.0f;
    mPlayer.alive = true;
    mPlayer.hp = mPlayer.maxHp;
    mWeapons.recoilPitch = 0.0f;
    mWeapons.recoilYaw = 0.0f;
    mWeapons.punchPitch = 0.0f;
    mWeapons.punchYaw = 0.0f;
    updateCamera();
}

void Game::debugSpawnEnemyOfType(EnemyType type, const glm::vec3& pos, bool reinforce) {
    // 测试用假人：只套基础档位与区域倍率，不吃 V1.7 的逐波成长，保证伤害/血量断言稳定
    spawnEnemyAt(type, pos, reinforce, false);
}

void Game::debugClearSlots() {
    for (int i = 0; i < kMaxSlots; ++i) mWeapons.slots[i] = WeaponSlot{};
    mWeapons.selected = 0;
    mWeapons.equipped = 0;
}

void Game::debugSpawnEnemyAt(const glm::vec3& pos) {
    Enemy e;
    e.type = EnemyType::Grunt;
    e.uid = mNextEnemyUid++;
    e.slot = 1;
    e.maxHp = mParams.enemyMaxHp;
    e.hp = mParams.enemyMaxHp;
    e.damage = mParams.enemyDamage;
    e.speed = 0.0f;   // 假人不移动，保持射击/后坐力测试稳定
    e.attackRange = mParams.enemyRange;
    e.xp = 0.0f;
    e.gold = 0.0f;
    e.pos = pos;
    e.pos.y = 0.0f;
    e.spawnAnim = 1.0f;
    mEnemies.push_back(e);
}

void Game::debugClearEnemies() { mEnemies.clear(); }

void Game::debugEquipWeapon(int slot, WeaponId id, int tier) { equipWeapon(slot, id, tier); }

void Game::debugSetLevel(int level) {
    mLevel = std::max(level, 1);
    mXp = 0.0f;
    mXpNeed = xpNeedForLevel(mLevel, mParams);
    mWeapons.unlocked = kMaxSlots;
}

void Game::debugStartRoom(int index) { startRoom(std::clamp(index, 0, roomNodeCount() - 1)); }

void Game::debugKillAll() {
    for (size_t i = 0; i < mEnemies.size(); ++i) {
        if (!mEnemies[i].alive) continue;
        damageEnemy(static_cast<int>(i), mEnemies[i].hp + 1.0f, glm::vec3(0.0f, 0.0f, 1.0f));
    }
}

void Game::clampToRoom() {
    mPlayer.pos.y = 0.0f;
    mRoom.resolveCircle(mPlayer.pos, mParams.playerRadius);
    for (Enemy& e : mEnemies) {
        e.pos.y = 0.0f;
        mRoom.resolveCircle(e.pos, e.radius);
    }
    updateCamera();
}

// ============================================================================
//  武器槽
// ============================================================================
void Game::equipWeapon(int slot, WeaponId id, int tier) {
    if (slot < 0 || slot >= kMaxSlots) return;
    const WeaponDef def = weaponDef(id, mParams);
    WeaponSlot fresh;
    fresh.weaponId = static_cast<int>(id);
    fresh.tier = std::clamp(tier, 0, kMaxTier - 1);
    fresh.ammo = def.magSize;
    fresh.energy = def.energyMax;
    fresh.sinceShot = 99.0f;
    mWeapons.slots[slot] = fresh;
    recomputeEquipped();
}

void Game::recomputeEquipped() {
    int n = 0;
    for (int i = 0; i < kMaxSlots; ++i) {
        if (mWeapons.slots[i].occupied()) n = i + 1;
    }
    mWeapons.equipped = n;
}

WeaponId Game::activeWeaponId() const {
    const WeaponSlot& s = mWeapons.slots[mWeapons.selected];
    if (!s.occupied()) return WeaponId::Rifle;
    return static_cast<WeaponId>(s.weaponId);
}

WeaponDef Game::activeWeaponDef() const {
    return weaponDefAt(activeWeaponId(), mWeapons.slots[mWeapons.selected].tier, mParams);
}

// V1.7：准心有效散布 = 基础散布 ÷ 命中率加成 + 连射扩散，移动时再乘惩罚倍率
float Game::crosshairSpreadDeg() const {
    const WeaponDef def = activeWeaponDef();
    const WeaponSlot& slot = mWeapons.slots[mWeapons.selected];
    const float base = def.spreadDeg / std::max(mMods.accuracyMul(), 0.1f);
    return (base + slot.bloom) * (mPlayerMoving ? mParams.moveSpreadMul : 1.0f);
}

void Game::selectSlot(int index) {
    if (index < 0 || index >= kMaxSlots) return;
    if (index == mWeapons.selected) return;
    if (!mWeapons.slots[index].occupied()) return;
    mWeapons.selected = index;
    mWeapons.switchTimer = 0.18f;
    mWeapons.slots[index].fireTimer = glm::max(mWeapons.slots[index].fireTimer, 0.18f);
    mWeapons.slots[index].sinceShot = 0.0f;
    if (mAudio) mAudio->play(Sfx::Switch, 0.5f);
}

// ============================================================================
//  玩家 / 相机
// ============================================================================
void Game::updateCamera() {
    mCamera.position = mPlayer.pos + glm::vec3(0.0f, mParams.eyeHeight, 0.0f);
    mCamera.yawDeg = mPlayer.yawDeg + mWeapons.recoilYaw + mWeapons.punchYaw;
    mCamera.pitchDeg = clampPitch(mPlayer.pitchDeg + mWeapons.recoilPitch + mWeapons.punchPitch);
    mCamera.fovYDeg = mParams.fovYDeg;
}

void Game::updatePlayer(float dt, const GameInput& input) {
    const float yaw = glm::radians(mPlayer.yawDeg);
    const glm::vec3 forward(std::sin(yaw), 0.0f, -std::cos(yaw));
    const glm::vec3 right(std::cos(yaw), 0.0f, std::sin(yaw));

    glm::vec3 wish = forward * input.move.y + right * input.move.x;
    const float wishLen = glm::length(wish);
    if (wishLen > 1.0f) wish /= wishLen;

    mPlayer.dashCooldown = glm::max(0.0f, mPlayer.dashCooldown - dt);
    mPlayer.invulnTimer = glm::max(0.0f, mPlayer.invulnTimer - dt);
    mPlayer.hurtFlash = glm::max(0.0f, mPlayer.hurtFlash - dt);
    mPlayer.dodgeFlash = glm::max(0.0f, mPlayer.dodgeFlash - dt);

    if (input.dash && mPlayer.dashCooldown <= 0.0f) {
        mPlayer.dashDir = (wishLen > 0.1f) ? glm::normalize(wish) : forward;
        mPlayer.dashTimer = mParams.dashDuration;
        mPlayer.dashCooldown = mParams.dashCooldown;
        mPlayer.invulnTimer = mParams.dashInvuln;
    }

    glm::vec3 velocity(0.0f);
    if (mPlayer.dashTimer > 0.0f) {
        velocity = mPlayer.dashDir * mParams.dashSpeed;
        mPlayer.dashTimer = glm::max(0.0f, mPlayer.dashTimer - dt);
    } else if (wishLen > 1.0e-4f) {
        // 射击不影响移速：这里没有任何开火减速逻辑
        velocity = glm::normalize(wish) * mParams.moveSpeed;
    }

    mPlayer.pos += velocity * dt;
    mPlayer.pos.y = 0.0f;
    mRoom.resolveCircle(mPlayer.pos, mParams.playerRadius);
}

// V1.10.26：玩家 ↔ 敌人分离。首领体宽 4 m、普通怪 0.7–1 m，原来的实现完全没有玩家侧推挤，
// 贴住时既会穿模、又可能被冲撞击退塞进墙角后动不了。这里每帧做一次「推出 + 贴墙滑动」：
//   ① 先沿「敌人 → 玩家」法线推出重叠量，再整体走一次房间圆-盒推出；
//   ② 若法线方向被墙挡住（推出的有效位移不足），改走切线滑动，取两侧里推得开的一侧；
//   ③ 首领按 0.92 半径参与（模型臂展很宽，按全半径推会把玩家顶飞），且不阻挡普通行走。
void Game::separatePlayerFromEnemies(const GameInput& input) {
    const float pr = mParams.playerRadius;
    for (const Enemy& e : mEnemies) {
        if (!e.alive || e.spawnAnim < 0.0f || e.spawnRise > 0.0f) continue;
        glm::vec3 delta = mPlayer.pos - e.pos;
        delta.y = 0.0f;
        const float dist = glm::length(delta);
        const float rSum = pr + e.radius * 0.92f;
        if (dist >= rSum) continue;
        const glm::vec3 n = (dist > 1.0e-4f) ? delta / dist : glm::vec3(1.0f, 0.0f, 0.0f);
        const float pen = rSum - dist + 0.01f;

        // ① 沿法线推出
        glm::vec3 target = mPlayer.pos + n * pen;
        mRoom.resolveCircle(target, pr);
        const float along = glm::dot(target - mPlayer.pos, n);
        if (along >= pen * 0.4f) {
            mPlayer.pos = target;
            continue;
        }

        // ② 法线被墙挡住：沿切线滑动（优先玩家当前输入方向，其次离敌人更远的一侧）
        const glm::vec3 tangent(-n.z, 0.0f, n.x);
        glm::vec3 wish(input.move.x, 0.0f, -input.move.y);
        if (wish.x * wish.x + wish.z * wish.z < 1.0e-6f) wish = tangent;
        const float sign = glm::dot(wish, tangent) < 0.0f ? -1.0f : 1.0f;
        glm::vec3 slide = mPlayer.pos + tangent * (pen * 1.6f) * sign + n * (pen * 0.25f);
        mRoom.resolveCircle(slide, pr);
        const glm::vec3 sd = slide - mPlayer.pos;
        if (sd.x * sd.x + sd.z * sd.z > 1.0e-8f) {
            mPlayer.pos = slide;
        } else {
            // ③ 两侧都不足（被顶死在墙角）：至少沿法线推出一部分，绝不把玩家留在敌人身体里
            mPlayer.pos += n * (pen * 0.5f);
            mRoom.resolveCircle(mPlayer.pos, pr);
        }
    }
}

// ============================================================================
//  瞄准 / 射线
// ============================================================================
Game::AimTarget Game::pickTarget(float range, bool requireLos) const {
    AimTarget best;
    const glm::vec3 eye = mCamera.position;
    float bestDist = 1.0e9f;
    for (size_t i = 0; i < mEnemies.size(); ++i) {
        const Enemy& e = mEnemies[i];
        if (!e.alive || e.spawnRise > 0.0f) continue;
        if (!inAttackRange(e.pos)) continue;   // V1.8：圈外不锁敌
        const glm::vec3 aim = e.pos + glm::vec3(0.0f, 1.05f * e.scale, 0.0f);
        const float dist = glm::length(aim - eye);
        if (dist > range || dist >= bestDist) continue;
        if (requireLos && !mRoom.lineOfSight(eye, aim)) continue;
        bestDist = dist;
        best.valid = true;
        best.point = aim;
        best.enemyIndex = static_cast<int>(i);
        best.distance = dist;
    }
    return best;
}

glm::vec3 Game::spreadDirection(const glm::vec3& forward, float spreadDeg) {
    if (spreadDeg <= 0.0001f) return forward;
    const float radius = std::tan(glm::radians(spreadDeg)) * std::sqrt(randomRange(0.0f, 1.0f));
    const float angle = randomRange(0.0f, 2.0f * kPi);
    const Camera cam = mCamera;
    const glm::vec3 r = cam.right();
    const glm::vec3 u = cam.up();
    const glm::vec3 dir = forward + r * (radius * std::cos(angle)) + u * (radius * std::sin(angle));
    return glm::normalize(dir);
}

Game::RayHit Game::castShot(const glm::vec3& origin, const glm::vec3& dir, float range) {
    RayHit best;
    float t = 0.0f;
    glm::vec3 normal(0.0f);
    if (mRoom.raycast(origin, dir, range, t, normal)) {
        best.hit = true;
        best.t = t;
        best.point = origin + dir * t;
        best.normal = normal;
    }

    for (size_t i = 0; i < mEnemies.size(); ++i) {
        const Enemy& e = mEnemies[i];
        if (!e.alive || e.spawnRise > 0.0f) continue;
        if (!inAttackRange(e.pos)) continue;   // V1.8：攻击范围圈外不结算（射线直接穿过）
        // V1.10.12：命中胶囊按当前类型模型的高度与碰撞半径取值，保证“打得到看到的身体”；
        // V1.10.13：若该类型使用第三方模型，胶囊高度 / 半径改为跟模型包围盒走
        //（半径额外按模型水平宽度收敛，并夹在碰撞半径 1.75 倍以内，避免隔空命中）。
        // V1.10.22：精英按关卡换本体（一二关 Mech / 三四关 Giant），胶囊按当前关卡那只算。
        const EnemyArchetype& arch = enemyArchetype(e.type);
        const int artIdx = enemyArtIndex(static_cast<int>(e.type), currentLevel().theme);
        const ModelData* enemyArt = mAssets ? mAssets->enemyModel(artIdx) : nullptr;
        float bodyHeight = 0.0f;
        float hitRadius = 0.0f;
        if (enemyArt != nullptr) {
            const EnemyAssetDef& def = enemyAssetDefFor(static_cast<int>(e.type), currentLevel().theme);
            bodyHeight = def.height * e.scale;
            const glm::vec3 msize = enemyArt->size();
            const float horizontal = (msize.x + msize.z) * 0.5f * (def.height / std::max(msize.y, 1.0e-3f));
            hitRadius = std::max(std::max(0.44f * e.scale, arch.radius), 0.42f * horizontal * e.scale);
            hitRadius = std::min(hitRadius, arch.radius * 1.75f);
            // V1.10.19：精英换成 Quaternius 巨躯后比旧骑士宽得多（肩宽 ≈3.5 m），胶囊按包围盒重算。
            // V1.10.36：装饰件整体删除后，胶囊只按本体水平半宽算（不再叠加装饰外缘）。
            if (e.type == EnemyType::Elite) {
                const float halfWidth = std::max(std::abs(msize.x), std::abs(msize.z)) * 0.5f *
                                        (def.height / std::max(msize.y, 1.0e-3f)) * e.scale;
                hitRadius = std::max(hitRadius, halfWidth * 0.98f);
                hitRadius = std::min(hitRadius, arch.radius * 2.8f);
            } else if (e.type == EnemyType::Boss) {
                // V1.10.23：首领四关换本体（Mech / Yeti / 重甲骷髅 / 巨骨战锤）后宽度差异很大，
                // 胶囊取「本体水平半宽 ×0.98」，上限碰撞半径 2.2 倍（4.40 m）；
                // 巨骨战锤的锤子与手臂在同一网格里无法单独剔除，靠这个上限避免判定虚胖。
                const float halfWidth = std::max(std::abs(msize.x), std::abs(msize.z)) * 0.5f *
                                        (def.height / std::max(msize.y, 1.0e-3f)) * e.scale;
                hitRadius = std::max(hitRadius, halfWidth * 0.98f);
                hitRadius = std::min(hitRadius, arch.radius * 2.2f);
            }
        } else {
            const EnemyModel& model = enemyModelTemplate(e.type, currentLevel().theme);
            bodyHeight = model.height * e.scale;
            hitRadius = std::max(0.44f * e.scale, arch.radius);
        }
        const glm::vec3 feet = e.pos + glm::vec3(0.0f, 0.18f * e.scale, 0.0f);
        const glm::vec3 head =
            e.pos + glm::vec3(0.0f, std::max(bodyHeight - 0.06f, 1.0f), 0.0f);
        float th = 0.0f;
        if (!rayCapsule(origin, dir, feet, head, hitRadius, th)) continue;
        if (th > range) continue;
        if (th < best.t) {
            best.hit = true;
            best.t = th;
            best.point = origin + dir * th;
            best.normal = -dir;
            best.enemyIndex = static_cast<int>(i);
        }
    }
    return best;
}

glm::vec3 Game::enemyEye(const Enemy& enemy) const {
    return enemy.pos + glm::vec3(0.0f, 1.2f * enemy.scale, 0.0f);
}

// ============================================================================
//  伤害结算
// ============================================================================
float Game::damageMultiplier(const WeaponDef& def, const Enemy& enemy) const {
    float mul = mMods.dmgMul();
    const bool isElite = (enemy.type == EnemyType::Elite || enemy.type == EnemyType::Boss);
    if (isElite) {
        mul *= mMods.eliteMul();
    } else if (def.area) {
        mul *= mMods.areaMul();
    }
    if (mPlayer.hp < mPlayer.maxHp * 0.3f) mul *= mMods.lowHpDmg;
    if (enemy.markTimer > 0.0f) mul *= 1.15f;   // 无人机 T3：标记弱点
    return mul;
}

float Game::rollCrit(float base, float extraChance) const {
    mLastCrit = false;
    const float chance = mMods.critAdd + extraChance;
    if (chance > 0.0f && randomRange(0.0f, 1.0f) < chance) {
        mLastCrit = true;
        return base * mMods.critMul;
    }
    return base;
}

void Game::damageEnemy(int index, float amount, const glm::vec3& dir) {
    if (index < 0 || index >= static_cast<int>(mEnemies.size())) return;
    Enemy& e = mEnemies[static_cast<size_t>(index)];
    if (!e.alive || e.spawnRise > 0.0f) return;

    e.hp -= amount;
    e.hitFlash = 0.12f;
    e.hpBarTimer = 3.0f;   // GDD v0.9 §4.2：受击后显血条 3s
    if (e.firstHitTime < 0.0f) e.firstHitTime = mElapsed;

    if (e.hp <= 0.0f) {
        e.hp = 0.0f;
        e.alive = false;
        e.state = Enemy::State::Dead;
        e.deathTime = mElapsed;
        onEnemyKilled(e);

        const float ttk = mElapsed - e.firstHitTime;
        mStats.lastTtk = ttk;
        if (mStats.bestTtk <= 0.0f || ttk < mStats.bestTtk) mStats.bestTtk = ttk;

        mHitmarkerKill = true;
        mHitmarkerTime = 0.22f;
        if (mAudio) mAudio->play(Sfx::Hit, 0.35f);
        (void)dir;
    } else {
        mHitmarkerKill = false;
        spawnDamageNumber(index, amount, mLastCrit);
    }
}

void Game::onEnemyKilled(Enemy& enemy) {
    mStats.kills += 1;
    ++mNodeKills;
    spawnDeathFx(enemy);

    // V1.6 Brotato 材料逻辑：每只怪必掉 1 份材料（经验 + 货币），拾取后才入账
    if (enemy.xp > 0.0f || enemy.gold > 0.0f) {
        spawnPickup(enemy.pos, enemy.xp, enemy.gold);
    }

    // GDD v0.9 §2.4：精英房必掉 1 把武器（V1.5：直接入槽 / 升阶 / 满槽弹替换确认）
    if (enemy.type == EnemyType::Elite && !mEliteWeaponDropped) {
        mEliteWeaponDropped = true;
        const int id = std::clamp(
            static_cast<int>(randomRange(0.0f, static_cast<float>(kWeaponCount) - 0.001f)), 0, kWeaponCount - 1);
        acquireWeapon(static_cast<WeaponId>(id));
    }
}

void Game::spawnDeathFx(const Enemy& enemy) {
    int sparks = 24, chunks = 14, embers = 8;
    float power = 4.8f, ringEnd = 1.7f, originHeight = 0.65f;
    switch (enemy.type) {
        case EnemyType::Grunt:   break;
        case EnemyType::Shooter: sparks = 36; chunks = 12; embers = 14; power = 6.4f; ringEnd = 2.0f; break;
        case EnemyType::Bomber:  sparks = 40; chunks = 22; embers = 16; power = 7.8f; ringEnd = 3.1f; break;
        case EnemyType::Shield:  sparks = 26; chunks = 26; embers = 14; power = 5.4f; ringEnd = 2.5f; break;
        case EnemyType::Elite:
            sparks = 55; chunks = 34; embers = 22; power = 8.6f; ringEnd = 4.0f; originHeight = 1.15f;
            break;
        case EnemyType::Boss:
            sparks = 90; chunks = 56; embers = 32; power = 11.0f; ringEnd = 6.2f; originHeight = 1.65f;
            break;
        case EnemyType::Count: break;
    }
    const bool isElite = enemy.type == EnemyType::Elite;
    const bool isBoss = enemy.type == EnemyType::Boss;
    const bool heavy = isElite || isBoss;
    const float sizeScale = glm::clamp(enemy.scale, 0.85f, 1.65f);
    const glm::vec3 origin = enemy.pos + glm::vec3(0.0f, originHeight * sizeScale, 0.0f);

    glm::vec3 base = enemy.color;
    const int normalType = static_cast<int>(enemy.type);
    if (mLevelIndex == 0 && normalType >= 0 && normalType < 4) {
        // 第一关参考图新模型：紫红异变 / 蓝灰重甲 / 紫色机械 / 红铜重甲
        const glm::vec3 cityColors[] = {
            {0.70f, 0.18f, 0.48f}, {0.32f, 0.50f, 0.64f},
            {0.48f, 0.18f, 0.68f}, {0.78f, 0.16f, 0.18f}
        };
        base = cityColors[normalType];
    } else if (mLevelIndex == 2 && normalType >= 0 && normalType < 4) {
        // 第三关庭院新模型：砂棕沙兽 / 砂金魔躯 / 琥珀裂核 / 紫金遮蔽者
        const glm::vec3 courtyardColors[] = {
            {0.62f, 0.40f, 0.20f}, {0.78f, 0.56f, 0.24f},
            {0.95f, 0.48f, 0.10f}, {0.58f, 0.36f, 0.50f}
        };
        base = courtyardColors[normalType];
    } else if (mLevelIndex == 3 && normalType >= 0 && normalType < 4) {
        // 第四关雾沼新模型：青绿苔骨 / 深青紫织魂 / 酸绿荧光 / 苔木橙根碑
        const glm::vec3 marshColors[] = {
            {0.20f, 0.65f, 0.52f}, {0.26f, 0.30f, 0.48f},
            {0.62f, 0.95f, 0.16f}, {0.58f, 0.40f, 0.18f}
        };
        base = marshColors[normalType];
    }
    if (enemy.type == EnemyType::Boss) {
        // 与四关实际 Boss 外观一致：红紫魔神 / 蓝金重甲 / 砂金蛛皇 / 荧绿万眼魔躯
        const glm::vec3 bossColors[] = {
            {0.78f, 0.16f, 0.34f}, {0.24f, 0.48f, 0.82f},
            {0.84f, 0.52f, 0.18f}, {0.20f, 0.88f, 0.30f}
        };
        base = bossColors[std::clamp(mLevelIndex, 0, 3)];
    }
    const float peak = glm::max(base.r, glm::max(base.g, base.b));
    base /= glm::max(peak, 0.70f);
    const glm::vec3 bright = glm::mix(base, glm::vec3(1.0f), 0.32f);
    const glm::vec3 dark = base * 0.38f;
    constexpr float kTau = 6.2831853f;
    constexpr size_t kMaxParticles = 2400;
    auto direction = [&](float minUp, float maxUp) {
        const float a = randomRange(0.0f, kTau);
        return glm::normalize(glm::vec3(std::cos(a), randomRange(minUp, maxUp), std::sin(a)));
    };
    auto append = [&](const BurstParticle& p) {
        if (mBurstParticles.size() >= kMaxParticles) mBurstParticles.erase(mBurstParticles.begin());
        mBurstParticles.push_back(p);
    };

    for (int i = 0; i < sparks; ++i) {
        const glm::vec3 dir = direction(0.15f, 1.10f);
        BurstParticle p;
        p.pos = origin + dir * randomRange(0.02f, 0.22f) * sizeScale;
        p.vel = dir * power * randomRange(0.62f, 1.18f);
        p.color = glm::mix(base, bright, randomRange(0.35f, 1.0f));
        p.life = randomRange(0.36f, heavy ? 0.95f : 0.72f);
        p.size = randomRange(0.035f, 0.075f) * (heavy ? 1.35f : 1.0f);
        p.gravity = 10.5f;
        p.drag = 1.1f;
        p.emissive = 1.45f;
        p.shape = 2;
        append(p);
    }
    for (int i = 0; i < chunks; ++i) {
        const glm::vec3 dir = direction(0.28f, 0.95f);
        BurstParticle p;
        p.pos = origin + dir * randomRange(0.05f, 0.30f) * sizeScale;
        p.vel = dir * power * randomRange(0.28f, 0.58f);
        p.color = glm::mix(dark, base, randomRange(0.25f, 0.95f));
        p.life = randomRange(0.90f, heavy ? 1.75f : 1.35f);
        p.size = randomRange(heavy ? 0.12f : 0.09f, heavy ? 0.27f : 0.20f) * sizeScale;
        p.gravity = 12.0f;
        p.drag = 1.55f;
        p.spin = randomRange(-7.0f, 7.0f);
        p.emissive = 0.10f;
        p.shape = 0;
        append(p);
    }
    for (int i = 0; i < embers; ++i) {
        const glm::vec3 dir = direction(0.65f, 1.40f);
        BurstParticle p;
        p.pos = origin + dir * randomRange(0.05f, 0.25f) * sizeScale;
        p.vel = dir * randomRange(0.7f, heavy ? 2.8f : 1.9f);
        p.color = glm::mix(base, bright, randomRange(0.0f, 0.65f));
        p.life = randomRange(1.0f, heavy ? 2.15f : 1.65f);
        p.size = randomRange(0.045f, 0.11f) * sizeScale;
        p.gravity = -0.35f;
        p.drag = 0.75f;
        p.emissive = 0.95f;
        p.shape = 1;
        append(p);
    }

    BurstParticle flash;
    flash.pos = origin;
    flash.color = glm::mix(base, bright, 0.35f);
    flash.life = heavy ? 0.18f : 0.12f;
    flash.size = (heavy ? 0.60f : 0.42f) * sizeScale;
    flash.gravity = 0.0f;
    flash.drag = 0.0f;
    flash.emissive = 1.25f;
    flash.shape = 1;
    append(flash);

    if (isElite || isBoss) {
        const float kick = isBoss ? 1.10f : 0.32f;
        mWeapons.punchPitch = glm::clamp(mWeapons.punchPitch - kick, -3.0f, 3.0f);
        mWeapons.punchYaw = glm::clamp(mWeapons.punchYaw + randomRange(-0.35f, 0.35f) * kick, -1.5f, 1.5f);
    }

    BurstRing ring;
    ring.pos = glm::vec3(enemy.pos.x, 0.10f, enemy.pos.z);
    ring.color = bright;
    ring.life = heavy ? 0.78f : 0.46f;
    ring.endRadius = ringEnd;
    ring.width = heavy ? 0.18f : 0.09f;
    ring.alpha = heavy ? 0.78f : 0.62f;
    if (mBurstRings.size() >= 48) mBurstRings.erase(mBurstRings.begin());
    mBurstRings.push_back(ring);
    if (heavy || enemy.type == EnemyType::Shield) {
        ring.age = -0.12f;
        ring.delay = 0.12f;
        ring.life *= 1.15f;
        ring.endRadius *= 0.72f;
        ring.color = base;
        mBurstRings.push_back(ring);
    }

    if (mAudio && heavy) mAudio->play(Sfx::Cannon, enemy.type == EnemyType::Boss ? 0.72f : 0.48f);
}

// V1.10.39：命中火花——以前只有枪口火光和击杀特效，打中但没打死时几乎没反馈。
// 纯视觉粒子，不参与伤害；每帧数量由 2400 上限兜底。
void Game::spawnHitSpark(const glm::vec3& pos, const glm::vec3& normal, bool onEnemy) {
    const glm::vec3 base = onEnemy ? glm::vec3(1.0f, 0.42f, 0.28f) : glm::vec3(1.0f, 0.84f, 0.46f);
    const int count = onEnemy ? 5 : 3;
    for (int i = 0; i < count; ++i) {
        const float a = randomRange(0.0f, 6.2831853f);
        const glm::vec3 tangent(std::cos(a), std::sin(a) * 0.7f, std::sin(a));
        const glm::vec3 dir = glm::normalize(normal * randomRange(0.5f, 1.1f) + tangent * 0.6f);
        BurstParticle p;
        p.pos = pos + normal * 0.02f;
        p.vel = dir * randomRange(1.6f, 4.6f);
        p.color = glm::mix(base, glm::vec3(1.0f), randomRange(0.0f, 0.45f));
        p.life = randomRange(0.12f, 0.30f);
        p.size = randomRange(0.016f, 0.038f);
        p.gravity = 6.5f;
        p.drag = 2.6f;
        p.emissive = 1.35f;
        p.shape = 2;
        if (mBurstParticles.size() >= 2400) mBurstParticles.erase(mBurstParticles.begin());
        mBurstParticles.push_back(p);
    }
}

void Game::emitEmergeStep(const Enemy& enemy) {
    const glm::vec3 dustColors[] = {
        {0.48f, 0.50f, 0.52f}, {0.48f, 0.34f, 0.24f},
        {0.68f, 0.56f, 0.36f}, {0.28f, 0.52f, 0.20f}
    };
    const glm::vec3 dust = dustColors[std::clamp(mLevelIndex, 0, 3)];
    const float progress = glm::clamp(1.0f - enemy.spawnRise / glm::max(enemy.spawnRiseDuration, 0.01f), 0.0f, 1.0f);
    for (int i = 0; i < 5; ++i) {
        const float a = randomRange(0.0f, 6.2831853f);
        const float r = enemy.radius * randomRange(0.40f, 1.15f);
        const glm::vec3 outward(std::cos(a), 0.0f, std::sin(a));
        BurstParticle p;
        p.pos = enemy.pos + outward * r + glm::vec3(0.0f, 0.12f, 0.0f);
        p.vel = outward * randomRange(0.8f, 2.5f) + glm::vec3(0.0f, randomRange(1.0f, 3.2f), 0.0f);
        p.color = glm::mix(dust, glm::vec3(0.82f, 0.76f, 0.62f), randomRange(0.0f, 0.28f));
        p.life = randomRange(0.55f, 1.15f);
        p.size = randomRange(0.08f, 0.19f);
        p.gravity = 8.5f;
        p.drag = 1.7f;
        p.spin = randomRange(-5.0f, 5.0f);
        p.shape = (i == 0) ? 1 : 0;
        p.emissive = (p.shape == 1) ? 0.35f : 0.03f;
        if (mBurstParticles.size() >= 2400) mBurstParticles.erase(mBurstParticles.begin());
        mBurstParticles.push_back(p);
    }
    if (randomRange(0.0f, 1.0f) < 0.30f) {
        BurstRing ring;
        ring.pos = glm::vec3(enemy.pos.x, 0.11f, enemy.pos.z);
        ring.color = dust;
        ring.life = 0.62f;
        ring.startRadius = enemy.radius * 0.35f;
        ring.endRadius = enemy.radius * (1.05f + 0.55f * progress);
        ring.width = 0.08f;
        ring.alpha = 0.25f;
        if (mBurstRings.size() >= 48) mBurstRings.erase(mBurstRings.begin());
        mBurstRings.push_back(ring);
    }
}

// ============================================================================
//  掉落物：掉落 → 吸附 → 拾取（经验 + 货币同时加）
// ============================================================================
void Game::addGold(float amount) {
    // GDD v0.8：每个核心 2.4 货币 → 浮点累计，满 1 才入账（避免每核四舍五入白涨）
    mGoldCarry += amount * mMods.currencyMul();
    if (mGoldCarry <= 0.0f) {
        mGoldCarry = 0.0f;
        return;
    }
    const int whole = static_cast<int>(std::floor(mGoldCarry + 1.0e-4f));
    if (whole > 0) {
        mCurrency += whole;
        mWaveGold += whole;
        mGoldCarry -= static_cast<float>(whole);
    }
}

void Game::spawnPickup(const glm::vec3& pos, float xp, float gold) {
    const EconomyTuning& t = economyTuning();
    Pickup p;
    p.pos = pos;
    p.pos.x += randomRange(-t.dropJitter, t.dropJitter);
    p.pos.z += randomRange(-t.dropJitter, t.dropJitter);
    p.pos.y = 0.55f;
    mRoom.resolveCircle(p.pos, 0.25f);
    p.xp = xp;
    p.gold = gold;
    p.bob = randomRange(0.0f, 6.28f);
    mPickups.push_back(p);

    // GDD v0.7 §1.3：同屏上限 40，超出时把最早的核心直接收入，避免拖尾糊屏
    while (static_cast<int>(mPickups.size()) > t.maxPickups) {
        const Pickup oldest = mPickups.front();
        mPickups.erase(mPickups.begin());
        addGold(oldest.gold);
        addXp(oldest.xp);
    }
}

int Game::pickupsAlive() const {
    int n = 0;
    for (const Pickup& p : mPickups) {
        if (p.alive) ++n;
    }
    return n;
}

float Game::pickupMagnetRadius() const {
    const EconomyTuning& t = economyTuning();
    return glm::max(t.magnetRadius + mMods.pickupRangeAdd, t.collectRadius);
}

void Game::updatePickups(float dt) {
    const EconomyTuning& t = economyTuning();
    const glm::vec3 playerPos = mPlayer.pos;
    const float magnet = pickupMagnetRadius();

    for (Pickup& p : mPickups) {
        if (!p.alive) continue;
        p.age += dt;
        p.bob += dt * 3.2f;

        // 超时消失（最后 blinkTime 闪烁提示）
        if (p.age >= t.lifetime) {
            p.alive = false;
            continue;
        }

        const glm::vec3 delta = playerPos - p.pos;
        const float dist = glm::length(glm::vec2(delta.x, delta.z));
        // 进入磁吸范围立即被吸住，之后就算玩家后退也不脱钩
        if (!p.attracted && dist <= magnet) p.attracted = true;

        if (p.attracted) {
            p.attractTime += dt;
            if (dist > 1.0e-4f) {
                const float closeness = 1.0f - glm::clamp(dist / glm::max(magnet, 0.01f), 0.0f, 1.0f);
                // 入轨 0.3s 内把速度从 55% 拉到 100%，近距离再额外加速，手感上“越吸越快”
                const float ramp = glm::clamp(p.attractTime / 0.30f, 0.0f, 1.0f);
                const float speed = t.attractSpeed * (1.0f + closeness * 1.8f) * (0.55f + 0.45f * ramp);
                p.pos += glm::vec3(delta.x, 0.0f, delta.z) / dist * (speed * dt);
            }
        }

        const float now = glm::length(glm::vec2(playerPos.x - p.pos.x, playerPos.z - p.pos.z));
        if (now <= t.collectRadius) {
            p.alive = false;
            addGold(p.gold);
            addXp(p.xp);
            if (mAudio) mAudio->play(Sfx::Pickup, 0.32f);

            ImpactFx fx;
            fx.pos = p.pos + glm::vec3(0.0f, 0.35f, 0.0f);
            fx.life = 0.22f;
            fx.onEnemy = false;
            mImpacts.push_back(fx);
        }
    }

    mPickups.erase(std::remove_if(mPickups.begin(), mPickups.end(),
                                  [](const Pickup& p) { return !p.alive; }),
                   mPickups.end());
}

void Game::debugSpawnPickup(const glm::vec3& pos, float xp, int currency) {
    Pickup p;
    p.pos = pos;
    p.xp = xp;
    p.gold = static_cast<float>(currency);
    mPickups.push_back(p);
}

void Game::debugAutoResolve() {
    if (mReplaceOpen) {
        // 测试/稳定性：自动选择「替换并出售」，保证流程能推进
        confirmReplace(1);
        return;
    }
    if (mCardOpen) {
        chooseCard(0);
        return;
    }
    if (mShopOpen) {
        continueAfterShop();
        return;
    }
    // V1.6：波末结算 → 升级 → 商店，自动按顺序推进
    if (mPhase == WavePhase::Settle) continueAfterSettle();
}

bool Game::debugApplyItem(const char* id) {
    if (!id) return false;
    for (const CardDef& def : passiveItems()) {
        if (std::string(def.id) == id) return tryApplyCard(debugMakeCard(def));
    }
    for (const CardDef& def : mechCards()) {
        if (std::string(def.id) == id) return tryApplyCard(debugMakeCard(def));
    }
    for (const CardDef& def : attributeUpgrades()) {
        if (std::string(def.id) == id) return tryApplyCard(debugMakeCard(def));
    }
    return false;
}

int Game::itemIndex(const CardDef& def) const {
    const auto& all = passiveItems();
    for (size_t i = 0; i < all.size(); ++i) {
        if (&all[i] == &def) return static_cast<int>(i);
    }
    return -1;
}

int Game::itemStackCount(const char* id) const {
    if (!id) return 0;
    const auto& all = passiveItems();
    for (size_t i = 0; i < all.size() && i < mItemStacks.size(); ++i) {
        if (std::string(all[i].id) == id) return mItemStacks[i];
    }
    return 0;
}

int Game::itemStackCountAt(int index) const {
    if (index < 0 || index >= static_cast<int>(mItemStacks.size())) return 0;
    return mItemStacks[static_cast<size_t>(index)];
}

void Game::debugCollectPickups() {
    for (Pickup& p : mPickups) {
        if (!p.alive) continue;
        p.alive = false;
        addGold(p.gold);
        addXp(p.xp);
    }
    mPickups.erase(std::remove_if(mPickups.begin(), mPickups.end(),
                                  [](const Pickup& p) { return !p.alive; }),
                   mPickups.end());
}

void Game::damagePlayer(float amount) {
    if (!mPlayer.alive) return;
    float incoming = amount * (1.0f - std::clamp(mMods.dmgReduce, 0.0f, 0.85f));
    if (mPlayer.shield > 0.0f) {
        const float absorbed = glm::min(mPlayer.shield, incoming);
        mPlayer.shield -= absorbed;
        incoming -= absorbed;
    }
    if (incoming <= 0.0f) return;

    mPlayer.hp -= incoming;
    mStats.damageTaken += incoming;
    mPlayer.hurtFlash = 0.45f;
    mWeapons.punchPitch += randomRange(-1.6f, 1.2f);
    mWeapons.punchYaw += randomRange(-1.8f, 1.8f);
    if (mPlayer.hp <= 0.0f) {
        mPlayer.hp = 0.0f;
        mPlayer.alive = false;
    }
}

void Game::healPlayer(float amount) {
    mPlayer.hp = glm::min(mPlayer.maxHp, mPlayer.hp + amount);
}

void Game::updatePoison(float dt) {
    constexpr float kExposureSeconds = 1.0f;
    constexpr float kPoisonSeconds = 10.0f;
    constexpr float kTickSeconds = 1.0f;

    if (mPlayer.poisonRemaining > 0.0f) {
        mPlayer.poisonRemaining = glm::max(0.0f, mPlayer.poisonRemaining - dt);
        mPlayer.poisonTickTimer -= dt;
        if (mPlayer.poisonTickTimer <= 0.0001f && mPlayer.alive) {
            // 毒伤按最大生命 1% 直接扣除：不吃减伤、不消耗护盾，也不踢动瞄准镜头
            const float damage = glm::min(mPlayer.hp, mPlayer.maxHp * 0.01f);
            mPlayer.hp = glm::max(0.0f, mPlayer.hp - damage);
            mStats.damageTaken += damage;
            if (mPlayer.hp <= 0.0f) mPlayer.alive = false;
            mPlayer.poisonTickTimer = kTickSeconds + glm::min(0.0f, mPlayer.poisonTickTimer);
        }
        if (mPlayer.poisonRemaining <= 0.0f) mPlayer.poisonTickTimer = 0.0f;
    }

    if (!mPlayer.alive) {
        mPlayer.toxicExposure = 0.0f;
        return;
    }

    const bool inToxicWater = mRoom.marshScene() && mRoom.marsh().isToxic(mPlayer.pos);
    if (!inToxicWater) {
        // 必须连续停留满一秒；提前离开会重新计时，但不会清除已经存在的中毒
        mPlayer.toxicExposure = 0.0f;
        return;
    }

    if (mPlayer.poisonRemaining <= 0.0f) {
        mPlayer.toxicExposure = glm::min(kExposureSeconds, mPlayer.toxicExposure + dt);
        if (mPlayer.toxicExposure >= kExposureSeconds) {
            mPlayer.poisonRemaining = kPoisonSeconds;
            mPlayer.poisonTickTimer = kTickSeconds;
            mPlayer.toxicExposure = 0.0f;
            setBanner("绿泡感染：持续 10 秒 · 每秒损失 1% 最大生命", 2.2f);
        }
    }
}

// ============================================================================
//  开火
// ============================================================================
void Game::fireHitscanSlot(int slotIndex, WeaponSlot& slot, const WeaponDef& def, const glm::vec3& dirBase,
                           bool manual) {
    if (def.magSize > 0) slot.ammo -= 1;
    mStats.shots += 1;

    const glm::vec3 origin = mCamera.position;
    // V1.10.0：手动槽弹道从手持模型枪口出；V1.10.1：自动槽从它自己的悬浮模型枪口、沿枪口朝向出
    glm::vec3 muzzle = origin;
    glm::vec3 tracerDir = dirBase;
    bool muzzleFromShowcase = false;
    if (manual) {
        muzzle = glm::vec3(viewmodelPoseAt(slotIndex).muzzle);
    } else {
        const ShowcasePose sp = showcasePoseForSlot(slotIndex);
        if (sp.visible) {
            muzzle = sp.muzzle;
            tracerDir = sp.fwd;
            muzzleFromShowcase = true;
        }
    }
    const bool explosive = (def.kind == WeaponKind::Explosive);
    const int pellets = std::max(def.pellets, 1);
    // V1.10.39：枪口硝烟（世界空间粒子，只做观感；不参与任何伤害结算）
    {
        const glm::vec3 fwd = manual ? mCamera.forward() : tracerDir;
        for (int i = 0; i < 2; ++i) {
            BurstParticle p;
            p.pos = muzzle + fwd * randomRange(0.02f, 0.10f);
            p.vel = fwd * randomRange(0.55f, 1.30f) +
                    glm::vec3(randomRange(-0.22f, 0.22f), randomRange(0.25f, 0.75f), randomRange(-0.22f, 0.22f));
            p.color = glm::vec3(0.58f, 0.56f, 0.54f);
            p.life = randomRange(0.22f, 0.42f);
            p.size = randomRange(0.045f, 0.085f);
            p.gravity = -0.35f;
            p.drag = 3.6f;
            p.emissive = 0.04f;
            p.shape = 1;
            if (mBurstParticles.size() >= 2400) mBurstParticles.erase(mBurstParticles.begin());
            mBurstParticles.push_back(p);
        }
    }
    // V1.7 散布：基础散布 ÷ 命中率加成 + 连射扩散（bloom），移动中再乘惩罚倍率
    slot.bloom = glm::min(mParams.bloomMaxDeg, slot.bloom + mParams.bloomPerShotDeg);
    const float spread =
        (def.spreadDeg / std::max(mMods.accuracyMul(), 0.1f) + slot.bloom) * (mPlayerMoving ? mParams.moveSpreadMul : 1.0f);

    bool anyHit = false;
    RayHit first;
    for (int p = 0; p < pellets; ++p) {
        const glm::vec3 dir = spreadDirection(dirBase, spread);
        const RayHit hit = castShot(origin, dir, def.range);
        if (p == 0) first = hit;

        TracerFx tracer;
        // 手动：枪口 → 准心命中点；自动：悬浮枪的枪口 → 沿它自己的枪口朝向（命中仍按索敌逻辑结算）
        tracer.a = muzzle;
        tracer.b = muzzleFromShowcase ? (muzzle + tracerDir * 2.8f)
                                     : (hit.hit ? hit.point : origin + dir * def.range);
        tracer.color = def.tracerColor;
        tracer.thickness = explosive ? 0.05f : (pellets > 1 ? 0.008f : 0.012f);
        tracer.life = explosive ? 0.14f : 0.055f;
        mTracers.push_back(tracer);

        if (hit.enemyIndex >= 0) {
            anyHit = true;
            // 穿透：沿同一条射线继续打后面的目标（步枪 T3 / 激光 T3）
            float travel = hit.t;
            int target = hit.enemyIndex;
            for (int pierced = 0; target >= 0; ++pierced) {
                const Enemy& tgt = mEnemies[static_cast<size_t>(target)];
                const float base = def.damage * damageMultiplier(def, tgt);
                damageEnemy(target, rollCrit(base, def.critAdd), dir);

                Enemy& hitEnemy = mEnemies[static_cast<size_t>(target)];
                if (def.paralyze > 0.0f) hitEnemy.stunTimer = std::max(hitEnemy.stunTimer, def.paralyze);
                if (def.markWeak) hitEnemy.markTimer = 3.0f;
                if (def.knockback > 0.0f && hitEnemy.alive) {
                    hitEnemy.pos += dir * (def.knockback * 0.22f);
                    mRoom.resolveCircle(hitEnemy.pos, hitEnemy.radius);
                }

                ImpactFx fx;
                fx.pos = hit.point;
                fx.normal = hit.normal;
                fx.onEnemy = true;
                mImpacts.push_back(fx);
                spawnHitSpark(hit.point, hit.normal, true);

                if (pierced >= def.pierce || !hitEnemy.alive) break;
                const glm::vec3 from = origin + dir * (travel + 0.05f);
                const float remain = def.range - travel - 0.05f;
                if (remain <= 0.2f) break;
                const RayHit next = castShot(from, dir, remain);
                if (next.enemyIndex < 0 || next.enemyIndex == target) break;
                travel += 0.05f + next.t;
                target = next.enemyIndex;
            }

            // 电磁枪：向命中点附近的敌人连锁
            if (def.chain > 0) {
                int chained = 0;
                std::vector<std::pair<float, int>> neighbors;
                for (size_t i = 0; i < mEnemies.size(); ++i) {
                    if (static_cast<int>(i) == hit.enemyIndex) continue;
                    if (!mEnemies[i].alive) continue;
                    if (!inAttackRange(mEnemies[i].pos)) continue;   // V1.8：连锁也只在圈内跳
                    const float d = glm::distance(mEnemies[i].pos, hit.point);
                    if (d <= 8.0f) neighbors.emplace_back(d, static_cast<int>(i));
                }
                std::sort(neighbors.begin(), neighbors.end());
                for (const auto& n : neighbors) {
                    if (chained >= def.chain) break;
                    ++chained;
                    const Enemy& other = mEnemies[static_cast<size_t>(n.second)];
                    const float falloff = std::pow(def.chainFalloff, static_cast<float>(chained));
                    const float chainBase = def.damage * falloff * damageMultiplier(def, other);
                    damageEnemy(n.second, rollCrit(chainBase, def.critAdd), dir);
                    Enemy& chainedEnemy = mEnemies[static_cast<size_t>(n.second)];
                    if (def.paralyze > 0.0f) chainedEnemy.stunTimer = std::max(chainedEnemy.stunTimer, def.paralyze);
                    if (def.markWeak) chainedEnemy.markTimer = 3.0f;

                    TracerFx arc;
                    arc.a = hit.point;
                    arc.b = mEnemies[static_cast<size_t>(n.second)].pos + glm::vec3(0.0f, 1.0f, 0.0f);
                    arc.color = glm::vec3(0.6f, 0.9f, 1.0f);
                    arc.thickness = 0.02f;
                    arc.life = 0.09f;
                    mTracers.push_back(arc);
                }
            }
        } else if (hit.hit) {
            ImpactFx fx;
            fx.pos = hit.point;
            fx.normal = hit.normal;
            mImpacts.push_back(fx);
            spawnHitSpark(hit.point, hit.normal, false);
        }
    }

    if (anyHit) {
        mStats.hits += 1;
        mHitmarkerTime = glm::max(mHitmarkerTime, 0.16f);
        mHitmarkerTick = mFrameIndex;
    }

    if (explosive) {
        explodeAt(first.hit ? first.point : origin + dirBase * def.range, def, slot.tier, first.enemyIndex);
        slot.muzzleTimer = 0.12f;
        mWeapons.punchPitch += randomRange(-1.6f, 2.4f) * (manual ? 1.0f : 0.3f);
        mWeapons.punchYaw += randomRange(-1.1f, 1.1f) * (manual ? 1.0f : 0.3f);
    } else {
        slot.muzzleTimer = 0.05f;
    }

    // 后坐力：自动槽只有 25%，保证 6 槽齐开时准星不会乱飘
    const float recoilScale = manual ? 1.0f : 0.25f;
    mWeapons.recoilPitch += def.recoilKickDeg * recoilScale;
    mWeapons.recoilYaw += randomRange(-0.07f, 0.07f) * recoilScale;
    slot.sinceShot = 0.0f;
    mWeapons.sinceShot = 0.0f;

    if (manual) {
        ShotRecord rec;
        rec.camPos = mCamera.position;
        rec.yawDeg = mCamera.yawDeg;
        rec.pitchDeg = mCamera.pitchDeg;
        rec.impact = first.hit ? first.point : origin + dirBase * def.range;
        rec.hitEnemy = first.enemyIndex >= 0;
        rec.time = mElapsed;
        mShotRecords.push_back(rec);
        if (mShotRecords.size() > 400) mShotRecords.erase(mShotRecords.begin());
    }

    // 三阶音效分层：每阶音高 +15%（GDD v0.9 §3）
    if (mAudio) mAudio->play(def.sfx, manual ? 0.6f : 0.3f, 1.0f + 0.15f * static_cast<float>(slot.tier));
}

void Game::explodeAt(const glm::vec3& center, const WeaponDef& def, int tier, int excludeIndex) {
    if (def.explosionRadius <= 0.0f) return;
    (void)tier;   // def 已经是该阶的完整数值（GDD v0.9 §3）

    ExplosionFx fx;
    fx.pos = center;
    fx.radius = def.explosionRadius;
    mExplosions.push_back(fx);

    const glm::vec3 c(center.x, 0.0f, center.z);
    for (int i = 0; i < static_cast<int>(mEnemies.size()); ++i) {
        if (i == excludeIndex) continue;
        const Enemy& e = mEnemies[static_cast<size_t>(i)];
        if (!e.alive) continue;
        if (!inAttackRange(e.pos)) continue;   // V1.8：爆炸也只在圈内结算
        glm::vec3 delta = e.pos - c;
        delta.y = 0.0f;
        const float d = glm::length(delta);
        if (d > def.explosionRadius) continue;
        const float falloff = 1.0f - 0.65f * (d / def.explosionRadius);
        const glm::vec3 dir = d > 1.0e-4f ? delta / d : glm::vec3(0.0f, 1.0f, 0.0f);
        const float base = def.splashDamage * damageMultiplier(def, e) * falloff;
        damageEnemy(i, rollCrit(base, def.critAdd), dir);
        if (def.markWeak) mEnemies[static_cast<size_t>(i)].markTimer = 3.0f;
    }

    // 榴弹 T3：二段爆（0.35s 后在同点再炸一次，伤害 55%）
    if (def.secondBurst) {
        DelayedBlast blast;
        blast.pos = center;
        blast.delay = 0.35f;
        blast.def = def;
        blast.exclude = excludeIndex;
        blast.def.splashDamage *= 0.55f;
        blast.def.secondBurst = false;
        blast.def.explosionRadius *= 1.1f;
        mDelayedBlasts.push_back(blast);
    }
}

void Game::meleeSlot(int slotIndex, WeaponSlot& slot, const WeaponDef& def, const glm::vec3& dir,
                     bool manual) {
    (void)slotIndex;
    mStats.shots += 1;
    slot.swingTimer = 0.22f;
    slot.sinceShot = 0.0f;
    mWeapons.sinceShot = 0.0f;
    mWeapons.punchYaw += randomRange(-1.0f, 1.0f) * (manual ? 1.0f : 0.3f);
    mWeapons.punchPitch += randomRange(-0.6f, 0.8f) * (manual ? 1.0f : 0.3f);
    if (mAudio) mAudio->play(Sfx::Knife, manual ? 0.7f : 0.4f, 1.0f + 0.15f * static_cast<float>(slot.tier));

    const glm::vec3 eye = mCamera.position;
    const float len = glm::length(dir);
    const glm::vec3 fwd = len > 1.0e-4f ? dir / len : mCamera.forward();
    const float cosHalfArc = std::cos(glm::radians(def.arcDeg * 0.5f));

    bool anyHit = false;
    for (int i = 0; i < static_cast<int>(mEnemies.size()); ++i) {
        const Enemy& e = mEnemies[static_cast<size_t>(i)];
        if (!e.alive) continue;
        if (!inAttackRange(e.pos)) continue;   // V1.8：圈外挥砍不命中
        const glm::vec3 to = (e.pos + glm::vec3(0.0f, 1.0f * e.scale, 0.0f)) - eye;
        const float dist = glm::length(to);
        if (dist > def.range + 0.45f * e.scale) continue;
        const glm::vec3 d = dist > 1.0e-4f ? to / dist : fwd;
        if (glm::dot(d, fwd) < cosHalfArc) continue;
        if (!mRoom.lineOfSight(eye, enemyEye(e))) continue;
        const float base = def.damage * damageMultiplier(def, e);
        damageEnemy(i, rollCrit(base, def.critAdd), d);
        anyHit = true;
    }

    // 振动刀 T3：挥砍回复激光能量（4 点/次）
    if (def.energyOnSwing > 0.0f) {
        for (int i = 0; i < kMaxSlots; ++i) {
            WeaponSlot& other = mWeapons.slots[i];
            if (!other.occupied()) continue;
            const WeaponDef od = weaponDefAt(static_cast<WeaponId>(other.weaponId), other.tier, mParams);
            if (od.kind == WeaponKind::Beam && od.energyMax > 0.0f) {
                other.energy = glm::min(od.energyMax, other.energy + def.energyOnSwing);
            }
        }
    }

    if (anyHit) {
        mStats.hits += 1;
        mHitmarkerTime = glm::max(mHitmarkerTime, 0.16f);
        mHitmarkerTick = mFrameIndex;
        if (mAudio) mAudio->play(Sfx::Hit, 0.4f);
    }
}

void Game::updateBeamSlot(int slotIndex, WeaponSlot& slot, const WeaponDef& def, float dt, bool wantFire) {
    (void)slotIndex;
    if (slot.overheated) {
        slot.energy = glm::min(def.energyMax, slot.energy + def.energyRecover * dt);
        slot.overheatTimer = glm::max(0.0f, slot.overheatTimer - dt);
        if (slot.overheatTimer <= 0.0f && slot.energy > def.energyMax * 0.25f) slot.overheated = false;
        return;
    }

    if (!wantFire) {
        slot.energy = glm::min(def.energyMax, slot.energy + def.energyRecover * dt);
        return;
    }
    if (slot.energy <= 0.0f) {
        slot.overheated = true;
        slot.overheatTimer = def.overheatLock;
        mWeapons.recoilPitch += 0.8f;
        if (mAudio) mAudio->play(Sfx::Overheat, 0.6f);
        return;
    }

    slot.energy = glm::max(0.0f, slot.energy - def.energyDrain * dt);
    slot.sinceShot = 0.0f;
    mWeapons.sinceShot = 0.0f;

    const glm::vec3 eye = mCamera.position;
    glm::vec3 dir = mCamera.forward();
    bool autoBeam = false;
    ShowcasePose beamPose;
    if (slotIndex != mWeapons.selected) {
        const AimTarget target = pickTarget(def.range, true);
        if (target.valid) dir = glm::normalize(target.point - eye);
        // V1.10.1：自动激光的视觉光束从悬浮枪口沿枪口朝外，伤害仍走上面的索敌射线
        beamPose = showcasePoseForSlot(slotIndex);
        autoBeam = beamPose.visible;
    }

    const RayHit hit = castShot(eye, dir, def.range);
    BeamFx beam;
    if (autoBeam) {
        beam.a = beamPose.muzzle;
        beam.b = beamPose.muzzle + beamPose.fwd * 2.8f;
    } else {
        beam.a = eye + dir * 0.9f + mCamera.right() * 0.10f - mCamera.up() * 0.06f;
        beam.b = hit.hit ? hit.point : eye + dir * def.range;
    }
    beam.color = def.tracerColor;
    beam.width = def.beamWidth;
    beam.power = 1.0f;
    mBeams.push_back(beam);

    // 激光 T3：贯穿 3 体（沿同一条光束继续结算后面的目标）
    float travel = hit.t;
    int target = hit.enemyIndex;
    for (int pierced = 0; target >= 0; ++pierced) {
        const Enemy& e = mEnemies[static_cast<size_t>(target)];
        const float base = def.damage * damageMultiplier(def, e) * dt;
        damageEnemy(target, rollCrit(base, def.critAdd), dir);
        if (def.markWeak) mEnemies[static_cast<size_t>(target)].markTimer = 3.0f;
        if (pierced >= def.pierce) break;
        const glm::vec3 from = eye + dir * (travel + 0.05f);
        const float remain = def.range - travel - 0.05f;
        if (remain <= 0.2f) break;
        const RayHit next = castShot(from, dir, remain);
        if (next.enemyIndex < 0 || next.enemyIndex == target) break;
        travel += 0.05f + next.t;
        target = next.enemyIndex;
    }
    if (hit.enemyIndex >= 0) {
        mHitmarkerTime = glm::max(mHitmarkerTime, 0.10f);
        mHitmarkerTick = mFrameIndex;
    }

    // 统计按 10 Hz 采样：持续光束不会把命中率算成 60 次/秒
    slot.fireTimer -= dt;
    if (slot.fireTimer <= 0.0f) {
        slot.fireTimer += 0.1f;
        mStats.shots += 1;
        if (hit.enemyIndex >= 0) {
            mStats.hits += 1;
            if (mAudio) mAudio->play(Sfx::Hit, 0.2f);
        }
    }

    if (slot.energy <= 0.0f) {
        slot.overheated = true;
        slot.overheatTimer = def.overheatLock;
        mWeapons.recoilPitch += 1.2f;
        if (mAudio) mAudio->play(Sfx::Overheat, 0.8f);
    }
}

void Game::updateWeapons(float dt, const GameInput& input) {
    for (int i = 0; i < kMaxSlots; ++i) {
        WeaponSlot& s = mWeapons.slots[i];
        s.muzzleTimer = glm::max(0.0f, s.muzzleTimer - dt);
        s.swingTimer = glm::max(0.0f, s.swingTimer - dt);
        s.sinceShot += dt;
        s.fireTimer = glm::max(s.fireTimer - dt, -0.25f);
    }
    mWeapons.switchTimer = glm::max(0.0f, mWeapons.switchTimer - dt);
    mWeapons.sinceShot += dt;
    mBeams.clear();

    // 切槽：数字键优先，滚轮只在已装备槽之间循环
    int target = -1;
    if (input.weaponSwitch >= 0 && input.weaponSwitch < kMaxSlots) {
        target = input.weaponSwitch;
    } else if (input.weaponCycle != 0) {
        int step = input.weaponCycle > 0 ? 1 : -1;
        int idx = mWeapons.selected;
        for (int guard = 0; guard < kMaxSlots; ++guard) {
            idx = (idx + step + kMaxSlots) % kMaxSlots;
            if (mWeapons.slots[idx].occupied() && idx < mWeapons.unlocked) {
                target = idx;
                break;
            }
        }
    }
    if (target >= 0 && target != mWeapons.selected && mWeapons.slots[target].occupied()) selectSlot(target);

    bool anyBeam = false;
    mPlayerMoving = glm::length(input.move) > 0.1f;   // V1.7：移动中散布惩罚 / 准心放大
    for (int i = 0; i < kMaxSlots; ++i) {
        WeaponSlot& s = mWeapons.slots[i];
        if (!s.occupied()) continue;
        // V1.7：连射扩散（bloom）停火后回落，准心随之收拢
        s.bloom = glm::max(0.0f, s.bloom - mParams.bloomDecayPerSec * dt);
        const WeaponDef def = weaponDefAt(static_cast<WeaponId>(s.weaponId), s.tier, mParams);
        // 无人机多架：射速按架数累加（每架独立开火，DPS = 单架 DPS × 架数）
        const float droneMul = static_cast<float>(std::max(def.drones, 1));
        const float rate = std::max(def.fireRate * droneMul * mMods.rateMul(), 0.05f);
        const float interval = 1.0f / rate;
        const bool manual = (i == mWeapons.selected);

        if (s.reloading) {
            s.reloadTimer -= dt;
            if (s.reloadTimer <= 0.0f) {
                s.reloading = false;
                s.reloadTimer = 0.0f;
                s.ammo = def.magSize;
                s.fireTimer = glm::max(s.fireTimer, interval);
            }
        }
        if (s.overheated && def.kind != WeaponKind::Beam) {
            s.overheatTimer = glm::max(0.0f, s.overheatTimer - dt);
            if (s.overheatTimer <= 0.0f) s.overheated = false;
        }

        const bool canAct = !s.reloading && (!manual || mWeapons.switchTimer <= 0.0f);

        if (manual && input.reload && def.magSize > 0 && !s.reloading && s.ammo < def.magSize) {
            s.reloading = true;
            s.reloadTimer = def.reloadTime;
        }

        // 自动槽：只打射程内有视线的目标（没目标不开火，省弹药也避免空放）
        glm::vec3 aimDir = mCamera.forward();
        bool hasTarget = false;
        if (!manual) {
            const AimTarget t = pickTarget(def.range, true);
            if (t.valid) {
                hasTarget = true;
                const glm::vec3 d = t.point - mCamera.position;
                if (glm::length2(d) > 1.0e-5f) aimDir = glm::normalize(d);
            }
        }
        const bool wantFire = manual ? input.fire : hasTarget;

        switch (def.kind) {
            case WeaponKind::Beam:
                if (wantFire && canAct) {
                    updateBeamSlot(i, s, def, dt, true);
                    anyBeam = true;
                } else {
                    updateBeamSlot(i, s, def, dt, false);
                }
                break;
            case WeaponKind::Melee: {
                if (wantFire && canAct && s.fireTimer <= 0.0f) {
                    s.fireTimer += interval;
                    if (s.fireTimer < 0.0f) s.fireTimer = 0.0f;
                    meleeSlot(i, s, def, aimDir, manual);
                }
                break;
            }
            case WeaponKind::Hitscan:
            case WeaponKind::Explosive: {
                if (wantFire && canAct && s.fireTimer <= 0.0f) {
                    if (s.ammo > 0) {
                        s.fireTimer += interval;
                        if (s.fireTimer < 0.0f) s.fireTimer = 0.0f;
                        fireHitscanSlot(i, s, def, aimDir, manual);
                    } else if (!s.reloading && def.magSize > 0) {
                        s.reloading = true;
                        s.reloadTimer = def.reloadTime;
                    }
                }
                break;
            }
        }
    }

    if (mAudio) mAudio->setLaser(anyBeam);

    // 后坐力回正
    if (mWeapons.sinceShot > 0.25f) {
        const float k = 1.0f - std::exp(-16.0f * dt);
        mWeapons.recoilPitch += (0.0f - mWeapons.recoilPitch) * k;
        mWeapons.recoilYaw += (0.0f - mWeapons.recoilYaw) * k;
    }
    const float kp = 1.0f - std::exp(-11.0f * dt);
    mWeapons.punchPitch += (0.0f - mWeapons.punchPitch) * kp;
    mWeapons.punchYaw += (0.0f - mWeapons.punchYaw) * kp;
}

// ============================================================================
//  敌人
// ============================================================================
void Game::resolveAttack(Enemy& enemy) {
    const glm::vec3 toPlayer = mPlayer.pos - enemy.pos;
    const float dist = glm::length(glm::vec2(toPlayer.x, toPlayer.z));
    const bool visible = mRoom.lineOfSight(enemyEye(enemy), mCamera.position);
    const bool inRange = dist <= enemy.attackRange + 0.35f;

    enemy.attackCd = mParams.enemyAttackCd;
    if (!inRange || !visible) return;

    if (mPlayer.invulnTimer > 0.0f) {
        mStats.dodges += 1;
        mPlayer.dodgeFlash = 0.65f;
    } else {
        damagePlayer(enemy.damage);
    }

    // 自爆体：贴近后引爆自身，伤害更高但只炸一次
    if (enemy.type == EnemyType::Bomber) {
        if (dist <= 3.0f && mPlayer.invulnTimer <= 0.0f) damagePlayer(enemy.damage * 1.2f);
        enemy.hp = 0.0f;
        enemy.alive = false;
        enemy.state = Enemy::State::Dead;
        enemy.deathTime = mElapsed;
        onEnemyKilled(enemy);
        ExplosionFx fx;
        fx.pos = enemy.pos + glm::vec3(0.0f, 0.8f, 0.0f);
        fx.radius = 2.6f;
        fx.life = 0.35f;
        mExplosions.push_back(fx);
        if (mAudio) mAudio->play(Sfx::Cannon, 0.5f);
    }
}

void Game::updateEnemies(float dt) {
    const glm::vec3 playerEye = mCamera.position;
    const float windup = std::max(0.15f, mParams.enemyWindup + mMods.windowAdd);

    // GDD v0.9 §1.1：同时进攻数受限（4/5/6），密度上去了也不会线性叠伤
    int engaged = 0;
    for (const Enemy& e : mEnemies) {
        if (!e.alive) continue;
        if (e.state == Enemy::State::Windup || e.state == Enemy::State::Recover) ++engaged;
    }

    for (size_t i = 0; i < mEnemies.size(); ++i) {
        Enemy& e = mEnemies[i];
        if (!e.alive) continue;

        e.hitFlash = glm::max(0.0f, e.hitFlash - dt);
        // V1.10.42：走路相位（纯视觉，按自身移速推进；不影响任何逻辑/碰撞/攻击时序）
        e.animPhase += dt * (3.0f + e.speed * 1.5f);
        if (e.spawnRise > 0.0f) {
            e.spawnRise = glm::max(0.0f, e.spawnRise - dt);
            e.spawnAnim = 1.0f;
            e.emergeFxTimer -= dt;
            if (e.emergeFxTimer <= 0.0f) {
                e.emergeFxTimer += 0.10f;
                emitEmergeStep(e);
            }
            continue;
        }
        // V1.10.0 出生预警：spawnAnim < 0 表示还在预警期（地面红叉），此时不移动 / 不攻击 / 不结算碰撞
        if (e.spawnAnim < 0.0f) {
            e.spawnAnim = glm::min(0.0f, e.spawnAnim + dt);
            continue;
        }
        e.spawnAnim = glm::min(1.0f, e.spawnAnim + dt * 4.0f);
        e.hpBarTimer = glm::max(0.0f, e.hpBarTimer - dt);
        e.stunTimer = glm::max(0.0f, e.stunTimer - dt);
        e.markTimer = glm::max(0.0f, e.markTimer - dt);

        glm::vec3 toPlayer = mPlayer.pos - e.pos;
        toPlayer.y = 0.0f;
        const float distXZ = glm::length(toPlayer);
        const glm::vec3 dir = distXZ > 1.0e-4f ? toPlayer / distXZ : glm::vec3(0.0f, 0.0f, -1.0f);
        // V1.10.14：正面始终朝玩家——按转向速度平滑靠拢，死区 4° 避免贴身绕圈时抖动。
        // V1.10.16：修正左右半区镜像——模型本地正面是 -Z，绕 Y 转 θ 后指向 (-sinθ, 0, -cosθ)，
        // 因此 θ = atan2(-dx, -dz)；之前少了一个负号，敌人从左右两侧逼近时会背对玩家。
        const float desiredYaw = glm::degrees(std::atan2(-toPlayer.x, -toPlayer.z));
        float yawDelta = desiredYaw - e.yawDeg;
        while (yawDelta > 180.0f) yawDelta -= 360.0f;
        while (yawDelta < -180.0f) yawDelta += 360.0f;
        if (std::abs(yawDelta) > 4.0f) {
            const float maxStep = e.turnSpeedDeg * dt;
            e.yawDeg += glm::clamp(yawDelta, -maxStep, maxStep);
            if (e.yawDeg > 180.0f) e.yawDeg -= 360.0f;
            if (e.yawDeg < -180.0f) e.yawDeg += 360.0f;
        }

        if (e.attackCd > 0.0f) e.attackCd = glm::max(0.0f, e.attackCd - dt);

        // V1.10.11：第一关 BOSS 的冲撞状态机（前摇 → 冲撞 → 硬直）。
        // 前摇期间原地不动并锁定方向（地面画出危险走廊，玩家可以侧移躲开）；
        // 冲撞有位移与一次性撞击伤害（带击退）；撞完短暂硬直再恢复追击。
        if (e.charger && e.stunTimer <= 0.0f) {
            if (e.slamWind > 0.0f) {
                e.slamWind = glm::max(0.0f, e.slamWind - dt);
                e.pos.y = 0.0f;
                if (e.slamWind <= 0.0f) {
                    e.slamDash = 0.42f;
                    e.slamHit = false;
                    if (mAudio) mAudio->play(Sfx::Cannon, 0.55f);
                }
                continue;
            }
            if (e.slamDash > 0.0f) {
                e.slamDash -= dt;
                const float step = 15.5f * dt;
                const glm::vec3 before = e.pos;
                e.pos += e.slamDir * step;
                mRoom.resolveCircle(e.pos, e.radius);
                if (glm::length(e.pos - before) < step * 0.4f) e.slamDash = 0.0f;   // 撞墙提前结束
                e.pos.y = 0.0f;
                glm::vec3 d2p = mPlayer.pos - e.pos;
                d2p.y = 0.0f;
                if (!e.slamHit && glm::length(d2p) < e.radius + 0.95f) {
                    e.slamHit = true;
                    damagePlayer(e.damage * 2.0f);
                    // V1.10.26：击退改为 8 段扫掠，每段都做一次圆-盒推出——
                    // 原来一次性 +2 m 再推出，撞到墙角时可能被塞进相邻盒体，玩家动不了
                    const glm::vec3 knock = e.slamDir * 2.0f;
                    for (int step = 0; step < 8; ++step) {
                        glm::vec3 next = mPlayer.pos + knock * (1.0f / 8.0f);
                        mRoom.resolveCircle(next, mParams.playerRadius);
                        mPlayer.pos = next;
                    }
                    setNotice("被 BOSS 撞飞！", 1.2f);
                }
                if (e.slamDash <= 0.0f) {
                    e.slamRecover = 0.85f;
                    e.slamCd = 5.2f;
                }
                continue;
            }
            if (e.slamRecover > 0.0f) {
                e.slamRecover = glm::max(0.0f, e.slamRecover - dt);
                e.pos.y = 0.0f;
                if (e.slamRecover <= 0.0f) e.slamCd = glm::max(e.slamCd, 1.6f);
                continue;
            }
            e.slamCd = glm::max(0.0f, e.slamCd - dt);
            // 起手条件：冷却好、不在放弹、距离适中、有视线
            if (e.slamCd <= 0.0f && e.volleyCharge <= 0.0f && distXZ >= 2.2f && distXZ <= 18.0f &&
                mRoom.lineOfSight(enemyEye(e), playerEye)) {
                e.slamWind = 0.95f;
                e.slamWindMax = 0.95f;
                e.slamDir = dir;   // 前摇开始即锁定方向（预警走廊 = 实际冲撞路线）
                continue;
            }
        }

        // V1.7 弹幕反击：精英 / Boss 蓄力后发射（精英瞄准扇形；Boss 瞄准扇形与环形交替）。
        // 蓄力期间停步，配合地面警示环，让玩家能读出来并走位。
        // V1.10.5：黄色普通远程怪（狙击体）也走同一套「蓄力 → 发射可见弹丸」。
        // 旧行为是走 resolveAttack 瞬时结算：玩家在 10–14m 外只看到它抬手，弹丸数量恒为 0 却直接掉血。
        bool charging = false;
        const bool volleyCapable =
            e.type == EnemyType::Elite || e.type == EnemyType::Boss || e.type == EnemyType::Shooter;
        if (volleyCapable) {
            const bool sniper = (e.type == EnemyType::Shooter);
            const float volleyRange = sniper ? e.attackRange : 26.0f;
            if (e.volleyCharge > 0.0f) {
                e.volleyCharge -= dt;
                charging = true;
                if (e.volleyCharge <= 0.0f) {
                    e.volleyCharge = 0.0f;
                    fireVolley(e);
                }
            } else {
                e.volleyCd = glm::max(0.0f, e.volleyCd - dt);
                bool canStart = e.volleyCd <= 0.0f && e.stunTimer <= 0.0f && distXZ <= volleyRange &&
                                mRoom.lineOfSight(enemyEye(e), playerEye);
                // V1.10.5：狙击体同样受「同时进攻数」限制（与近战同一口径 mAttackersCap），
                // 否则一整排黄色怪会同时开火，承伤比旧的瞬时结算版本翻倍。
                if (canStart && sniper) {
                    int chargingSnipers = 0;
                    for (const Enemy& other : mEnemies) {
                        if (other.alive && other.type == EnemyType::Shooter && other.volleyCharge > 0.0f) {
                            ++chargingSnipers;
                        }
                    }
                    canStart = chargingSnipers < mAttackersCap;
                }
                if (canStart && e.charger) {
                    // V1.10.11：冲撞优先——冲撞前摇 / 冲撞 / 硬直中，或 1.2s 内要冲撞时不放远程，
                    // 两种攻击不叠在一起压死玩家
                    canStart = e.slamCd > 1.2f;
                }
                if (canStart) {
                    e.volleyChargeMax = sniper
                                            ? mParams.sniperVolleyCharge
                                            : (e.type == EnemyType::Boss ? mParams.bossVolleyCharge
                                                                         : mParams.eliteVolleyCharge);
                    e.volleyCharge = e.volleyChargeMax;
                    charging = true;
                }
            }
        }

        // 电磁枪麻痹：不能移动、不能起手，但计时照常扣
        if (e.stunTimer > 0.0f) {
            e.state = Enemy::State::Chase;
            e.stateTime = 0.0f;
            e.pos.y = 0.0f;
            continue;
        }

        // 远程敌人保持距离
        const float keepDist = e.ranged ? e.attackRange * 0.55f : e.attackRange * 0.95f;

        switch (e.state) {
            case Enemy::State::Windup: {
                e.stateTime += dt;
                if (e.stateTime >= windup) {
                    resolveAttack(e);
                    if (e.alive) {
                        e.state = Enemy::State::Recover;
                        e.stateTime = 0.0f;
                    } else {
                        --engaged;
                    }
                }
                break;
            }
            case Enemy::State::Recover: {
                e.stateTime += dt;
                if (e.stateTime >= 0.3f) {
                    e.state = Enemy::State::Chase;
                    e.stateTime = 0.0f;
                    --engaged;
                }
                break;
            }
            case Enemy::State::Chase:
                break;
            case Enemy::State::Dead:
                break;
        }
        if (!e.alive) continue;

        const bool advanceWhileFiring = e.type == EnemyType::Shooter;
        if (e.state == Enemy::State::Chase && ((!charging && !e.ranged) || advanceWhileFiring)) {
            const bool visible = mRoom.lineOfSight(enemyEye(e), playerEye);
            if (!e.ranged && distXZ <= e.attackRange && e.attackCd <= 0.0f && visible && engaged < mAttackersCap) {
                e.state = Enemy::State::Windup;
                e.stateTime = 0.0f;
                ++engaged;
            } else if (distXZ > keepDist) {
                const float step = e.speed * dt;
                const glm::vec3 tangent(-dir.z, 0.0f, dir.x);

                if (e.slideTimer > 0.0f) {
                    // 沿掩体滑行：一直滑到能继续接近为止，避免贴着墙原地抖动
                    e.slideTimer -= dt;
                    e.pos += tangent * e.slideSign * step;
                    mRoom.resolveCircle(e.pos, e.radius);
                    e.pos += dir * (step * 0.30f);
                    mRoom.resolveCircle(e.pos, e.radius);
                } else {
                    const glm::vec3 before = e.pos;
                    e.pos += dir * step;
                    mRoom.resolveCircle(e.pos, e.radius);
                    if (glm::length(e.pos - before) < step * 0.5f) {
                        // 被挡住：选离玩家更近的一侧开始滑行
                        glm::vec3 probeA = e.pos + tangent * (step * 4.0f);
                        glm::vec3 probeB = e.pos - tangent * (step * 4.0f);
                        mRoom.resolveCircle(probeA, e.radius);
                        mRoom.resolveCircle(probeB, e.radius);
                        e.slideSign = glm::distance2(probeA, mPlayer.pos) < glm::distance2(probeB, mPlayer.pos)
                                          ? 1.0f
                                          : -1.0f;
                        e.slideTimer = 0.8f;
                    }
                }
            }
        }

        // 相互分离，避免叠在一起
        for (size_t j = 0; j < mEnemies.size(); ++j) {
            if (j == i) continue;
            const Enemy& other = mEnemies[j];
            if (!other.alive) continue;
            glm::vec3 delta = e.pos - other.pos;
            delta.y = 0.0f;
            const float d = glm::length(delta);
            const float minDist = (e.radius + other.radius) * 1.15f;
            if (d > 1.0e-4f && d < minDist) {
                e.pos += (delta / d) * ((minDist - d) * 0.5f);
            }
        }
        e.pos.y = 0.0f;
    }

    updateEnemyBullets(dt);
    trimCorpses();
}

// V1.7：弹幕推进（直线飞行 / 撞墙消失 / 命中玩家结算）
void Game::updateEnemyBullets(float dt) {
    const glm::vec3 body = mPlayer.pos + glm::vec3(0.0f, 0.95f, 0.0f);
    for (EnemyBullet& b : mBullets) {
        if (!b.alive) continue;
        b.age += dt;
        if (b.age >= b.life) {
            b.alive = false;
            continue;
        }
        const float speed = glm::length(b.vel);
        const float step = speed * dt;
        if (step <= 1.0e-5f) continue;
        const glm::vec3 dir = b.vel / speed;

        // 撞掩体 / 墙面即消失（留一个弹着点，方向可读）
        float tHit = 0.0f;
        glm::vec3 normal(0.0f);
        if (mRoom.raycast(b.pos, dir, step, tHit, normal)) {
            ImpactFx fx;
            fx.pos = b.pos + dir * tHit;
            fx.normal = normal;
            mImpacts.push_back(fx);
            b.alive = false;
            continue;
        }
        b.pos += b.vel * dt;

        if (mPlayer.alive && glm::distance(b.pos, body) < 0.55f + b.radius) {
            if (mPlayer.invulnTimer > 0.0f) {
                mStats.dodges += 1;
                mPlayer.dodgeFlash = 0.65f;
            } else {
                damagePlayer(b.damage);
            }
            b.alive = false;
        }
    }
    mBullets.erase(std::remove_if(mBullets.begin(), mBullets.end(), [](const EnemyBullet& b) { return !b.alive; }),
                   mBullets.end());
}

void Game::spawnBullet(const glm::vec3& pos, const glm::vec3& vel, float damage, const glm::vec3& color, bool boss,
                       float life) {
    if (static_cast<int>(mBullets.size()) >= std::max(mParams.bulletCap, 1)) return;
    EnemyBullet b;
    b.pos = pos;
    b.vel = vel;
    b.damage = damage;
    b.color = color;
    b.boss = boss;
    b.life = life;
    mBullets.push_back(b);
    ++mVolleyShots;
}

// 精英：3 发瞄准扇形（远程弹幕）；Boss：瞄准 5 连扇 / 16 发环形（范围弹幕）交替，形态固定可读。
void Game::fireVolley(Enemy& enemy) {
    // 弹幕从「胸口高度」射出：过高会从玩家头顶飞过，过低会被地面吃掉
    const glm::vec3 origin = enemy.pos + glm::vec3(0.0f, 1.05f, 0.0f);
    const glm::vec3 chest = mPlayer.pos + glm::vec3(0.0f, 0.95f, 0.0f);
    glm::vec3 toChest = chest - origin;
    const float len = glm::length(toChest);
    const glm::vec3 aim = len > 1.0e-3f ? toChest / len : glm::vec3(0.0f, 0.0f, -1.0f);
    // V1.10.4：出膛点必须落在自己身体之外。原先直接从身体中心发射，弹丸在头几帧
    // 完全被自己的不透明躯体挡住（Boss 环形 16 发实测整环不可见），玩家只看到“抬手不出弹”。
    const float bodyOut = std::max(0.33f, 0.24f) * std::max(enemy.scale, 1.0f) + 0.55f;
    const int pattern = enemy.volleyPattern++;
    const float speed = mParams.bulletSpeed;

    // V1.10.5：狙击体（黄色普通远程怪）——单发瞄准弹，伤害与原瞬时结算一致，
    // 弹体沿用精英 / Boss 同一套「光晕 + 白热核心 + 拖尾」规格，颜色取本体警戒黄。
    if (enemy.type == EnemyType::Shooter) {
        enemy.volleyCd = mParams.sniperVolleyCd;
        const glm::vec3 muzzle = origin + aim * bodyOut;
        spawnBullet(muzzle + aim * 0.20f, aim * mParams.sniperBulletSpeed, enemy.damage,
                    glm::vec3(1.0f, 0.78f, 0.28f), false, 4.6f);
        if (mAudio) mAudio->play(Sfx::Shotgun, 0.26f);
        return;
    }

    if (enemy.type == EnemyType::Boss) {
        enemy.volleyCd = enemy.charger ? mParams.bossVolleyCd * 3.2f : mParams.bossVolleyCd;
        if (pattern % 3 == 2) {
            // 环形弹幕：等角 16 发，速度较慢，给走位留窗口
            // 环半径至少覆盖自身身体，否则一圈弹丸会卡在躯体里看不见
            const float ringRadius = std::max(1.4f, bodyOut);
            const int n = 16;
            for (int i = 0; i < n; ++i) {
                const float ang = 2.0f * kPi * static_cast<float>(i) / static_cast<float>(n);
                const glm::vec3 d(std::sin(ang), 0.0f, -std::cos(ang));
                spawnBullet(origin + d * ringRadius, d * (speed * 0.72f), enemy.damage * 0.42f,
                            glm::vec3(0.86f, 0.46f, 1.0f), true, 5.5f);
            }
            if (mAudio) mAudio->play(Sfx::Cannon, 0.45f);
        } else {
            // 瞄准扇形：5 发 ±18°（保留朝玩家胸口的下压角，避免从头顶飞过）
            const glm::vec3 muzzle = origin + aim * bodyOut;
            for (int i = -2; i <= 2; ++i) {
                const glm::vec3 d = glm::normalize(rotateY(aim, glm::radians(9.0f * static_cast<float>(i))));
                spawnBullet(muzzle + d * 0.25f, d * speed, enemy.damage * 0.5f, glm::vec3(1.0f, 0.42f, 0.30f), true,
                            4.5f);
            }
            if (mAudio) mAudio->play(Sfx::Cannon, 0.35f);
        }
        return;
    }

    enemy.volleyCd = mParams.eliteVolleyCd;
    const glm::vec3 muzzle = origin + aim * bodyOut;
    for (int i = -1; i <= 1; ++i) {
        const glm::vec3 d = glm::normalize(rotateY(aim, glm::radians(11.0f * static_cast<float>(i))));
        spawnBullet(muzzle + d * 0.15f, d * (speed * 0.92f), enemy.damage * 0.55f,
                    glm::vec3(1.0f, 0.66f, 0.24f), false, 4.2f);
    }
    if (mAudio) mAudio->play(Sfx::Shotgun, 0.32f);
}

// V1.10.4：弹体视觉规格（渲染与自检共用）
BulletVisualSpec bulletVisualSpec(const EnemyBullet& b) {
    BulletVisualSpec s;
    s.coreSize = b.radius * 2.3f;
    s.glowSize = b.radius * 5.0f;
    s.coreColor = glm::mix(b.color, glm::vec3(1.0f), 0.55f);
    s.coreEmissive = 2.1f;
    s.glowAlpha = 0.13f;
    s.tailSegments = 2;
    s.tailStep = 0.34f;
    return s;
}

float Game::debugBulletDamageSum() const {
    float sum = 0.0f;
    for (const EnemyBullet& b : mBullets) sum += b.damage;
    return sum;
}

void Game::debugReadyVolley() {
    for (Enemy& e : mEnemies) {
        if (!e.alive) continue;
        if (e.type == EnemyType::Elite || e.type == EnemyType::Boss || e.type == EnemyType::Shooter) e.volleyCd = 0.0f;
    }
}

glm::vec3 Game::corpseBoxSize(float enemyScale) {
    // V1.10.28：尸体改成小号木箱，体量整体缩一圈并压低（杂兵 ≈0.42×0.20×0.52 m），
    // 倒地的东西不该挡视线；盾卫 / 精英略大，首领封顶 2.6 倍。
    const float k = glm::clamp(enemyScale, 0.7f, 2.6f);
    return glm::vec3(0.42f * k, 0.20f * k, 0.52f * k);
}

void Game::trimCorpses() {
    // V1.10.15：尸体按存留时长移除（4 s），再保留“同屏最多 10 具”的旧上限
    mEnemies.erase(std::remove_if(mEnemies.begin(), mEnemies.end(),
                                  [this](const Enemy& e) {
                                      return !e.alive && mElapsed - e.deathTime > corpseLifetime();
                                  }),
                   mEnemies.end());
    int deadCount = 0;
    for (const Enemy& e : mEnemies) {
        if (!e.alive) ++deadCount;
    }
    while (deadCount > 10) {
        auto it = std::find_if(mEnemies.begin(), mEnemies.end(),
                               [](const Enemy& e) { return !e.alive; });
        if (it == mEnemies.end()) break;
        mEnemies.erase(it);
        --deadCount;
    }
}

void Game::updateFx(float dt) {
    mHitmarkerTime = glm::max(0.0f, mHitmarkerTime - dt);
    if (mHitmarkerTime <= 0.0f) mHitmarkerKill = false;
    mCardFlash = glm::max(0.0f, mCardFlash - dt);
    mBannerTimer = glm::max(0.0f, mBannerTimer - dt);
    mNoticeTimer = glm::max(0.0f, mNoticeTimer - dt);

    for (TracerFx& t : mTracers) t.time += dt;
    mTracers.erase(std::remove_if(mTracers.begin(), mTracers.end(),
                                  [](const TracerFx& t) { return t.time >= t.life; }),
                   mTracers.end());

    for (ImpactFx& f : mImpacts) f.time += dt;
    mImpacts.erase(std::remove_if(mImpacts.begin(), mImpacts.end(),
                                  [](const ImpactFx& f) { return f.time >= f.life; }),
                   mImpacts.end());

    for (ExplosionFx& e : mExplosions) e.time += dt;
    mExplosions.erase(std::remove_if(mExplosions.begin(), mExplosions.end(),
                                     [](const ExplosionFx& e) { return e.time >= e.life; }),
                      mExplosions.end());

    for (BurstParticle& p : mBurstParticles) {
        p.age += dt;
        if (p.age >= p.life) continue;
        const float damp = glm::max(0.0f, 1.0f - p.drag * dt);
        p.vel *= damp;
        p.vel.y -= p.gravity * dt;
        p.pos += p.vel * dt;
        const float floorY = 0.06f + p.size * 0.25f;
        if (p.shape != 1 && p.pos.y < floorY) {
            p.pos.y = floorY;
            if (p.vel.y < 0.0f) p.vel.y = -p.vel.y * 0.26f;
            p.vel.x *= 0.72f;
            p.vel.z *= 0.72f;
            p.spin *= 0.78f;
        }
    }
    mBurstParticles.erase(std::remove_if(mBurstParticles.begin(), mBurstParticles.end(),
                                         [](const BurstParticle& p) { return p.age >= p.life; }),
                          mBurstParticles.end());
    for (BurstRing& r : mBurstRings) r.age += dt;
    mBurstRings.erase(std::remove_if(mBurstRings.begin(), mBurstRings.end(),
                                     [](const BurstRing& r) { return r.age >= r.life; }),
                      mBurstRings.end());

    // 榴弹 T3 的二段爆
    for (DelayedBlast& b : mDelayedBlasts) b.delay -= dt;
    for (size_t i = 0; i < mDelayedBlasts.size();) {
        if (mDelayedBlasts[i].delay <= 0.0f) {
            const DelayedBlast b = mDelayedBlasts[i];
            mDelayedBlasts.erase(mDelayedBlasts.begin() + static_cast<long>(i));
            explodeAt(b.pos, b.def, 0, b.exclude);
        } else {
            ++i;
        }
    }

    updateDamageNumbers(dt);
}

// ============================================================================
//  主循环
// ============================================================================
void Game::update(float dt, const GameInput& input) {
    ++mFrameIndex;
    dt = glm::clamp(dt, 0.0f, 0.05f);
    // V1.10.24：ESC 暂停菜单打开时冻结整帧（不再推进倒计时 / 刷怪 / 弹道 / 伤害）
    if (mPaused) return;
    updateFx(dt);

    if (input.restart) {
        reset();
        return;
    }

    // V1.4.3：改由 App 每帧喂入「真实 CPU 成本」（noteFrameCost）决定伤害数字上限；
    // 旧写法用带 vsync 的 dt（60Hz 下恒 16.7ms）会让真机永久停在降级档。
    if (mParams.softwareRenderer) mDamageNumberMax = mParams.damageNumSoft;

    // V1.8 关卡选择面板：打开时战斗完全暂停，只接受选关 / 取消（不需要先通关）
    // V1.8.1：启动选关不能取消——必须选一关才开打
    if (mLevelSelectOpen) {
        if (input.levelSelectCancel && !mStartupSelect) mLevelSelectOpen = false;
        if (input.levelChoice >= 0) chooseLevel(input.levelChoice);
        updateCamera();
        return;
    }

    // 异名替换确认框优先：0 = 取消 / 1 = 替换并出售 / 2 = 直接替换（不出售）
    if (mReplaceOpen) {
        if (input.replaceCancel || input.replaceSlot == 0) confirmReplace(0);
        else if (input.replaceSlot > 0) confirmReplace(input.replaceSlot);
        updateCamera();
        return;
    }

    // 商店打开时战斗完全暂停，只接受商店输入
    if (mShopOpen) {
        if (input.shopBuy >= 0) buyShopItem(input.shopBuy);
        if (input.shopReroll) rerollShop();
        if (input.shopContinue) continueAfterShop();
        updateCamera();
        return;
    }

    // 三选一打开时战斗完全暂停，只接受选卡 / 刷新输入
    if (mCardOpen) {
        if (input.cardReroll) rerollCards();
        if (input.cardChoice >= 0) chooseCard(input.cardChoice);
        updateCamera();
        return;
    }

    if (!mPlayer.alive || mVictory) {
        updateCamera();
        return;
    }

    // 波末结算面板：Enter/空格继续；无人操作时 settleAutoSeconds 后自动推进
    if (mPhase == WavePhase::Settle) {
        mSettleTimer = std::max(0.0f, mSettleTimer - dt);
        if (input.shopContinue || mSettleTimer <= 0.0f) continueAfterSettle();
        updateCamera();
        return;
    }

    mElapsed += dt;
    mRoomElapsed += dt;

    mPlayer.yawDeg += input.look.x;
    mPlayer.pitchDeg = clampPitch(mPlayer.pitchDeg + input.look.y);

    updatePlayer(dt, input);
    updateCamera();

    if (input.autoAim) {
        // 自动驾驶（稳定性测试）：把准星压到最近的敌人身上
        const Enemy* target = nullptr;
        float bestDist = 1.0e9f;
        for (const Enemy& e : mEnemies) {
            if (!e.alive) continue;
            const float d = glm::distance2(e.pos, mPlayer.pos);
            if (d < bestDist) {
                bestDist = d;
                target = &e;
            }
        }
        if (target) {
            const glm::vec3 eye = mCamera.position;
            const glm::vec3 aim = target->pos + glm::vec3(0.0f, 1.15f * target->scale, 0.0f);
            const glm::vec3 delta = aim - eye;
            const float len = glm::length(delta);
            const float desiredYaw = glm::degrees(std::atan2(delta.x, -delta.z));
            const float desiredPitch =
                glm::degrees(std::asin(glm::clamp(delta.y / glm::max(len, 0.001f), -1.0f, 1.0f)));
            mPlayer.yawDeg = desiredYaw;
            mPlayer.pitchDeg =
                clampPitch(desiredPitch - mWeapons.recoilPitch - mWeapons.punchPitch);
            updateCamera();
        }
    }

    updateWeapons(dt, input);
    {
        ScopedStage stage("ai");
        updateEnemies(dt);
    }
    // V1.10.26：玩家与敌人（尤其 8.64 m 首领）的软碰撞分离——保证贴住也能脱离、能沿边缘滑动
    separatePlayerFromEnemies(input);
    updatePoison(dt);
    updatePickups(dt);
    updateRoom(dt);
}

// ============================================================================
//  房间流程
// ============================================================================
const char* Game::roomName() const {
    const auto& nodes = roomNodes();
    if (mRoomIndex < 0 || mRoomIndex >= static_cast<int>(nodes.size())) return "";
    return nodes[static_cast<size_t>(mRoomIndex)].name;
}

bool Game::roomIsElite() const {
    const auto& nodes = roomNodes();
    if (mRoomIndex < 0 || mRoomIndex >= static_cast<int>(nodes.size())) return false;
    return nodes[static_cast<size_t>(mRoomIndex)].elite;
}

bool Game::roomIsBoss() const {
    const auto& nodes = roomNodes();
    if (mRoomIndex < 0 || mRoomIndex >= static_cast<int>(nodes.size())) return false;
    const RoomNode& node = nodes[static_cast<size_t>(mRoomIndex)];
    // V1.5：层末节点也带 Boss（elite=true），只有最终节点（非精英房）算首领房
    return node.boss && !node.elite;
}

bool Game::roomHasBoss() const {
    const auto& nodes = roomNodes();
    if (mRoomIndex < 0 || mRoomIndex >= static_cast<int>(nodes.size())) return false;
    return nodes[static_cast<size_t>(mRoomIndex)].boss;
}

int Game::enemiesAlive() const {
    int n = 0;
    for (const Enemy& e : mEnemies) {
        if (e.alive) ++n;
    }
    return n;
}

// V1.4.7：同屏上限按普通 / 精英·首领分开统计
int Game::normalEnemiesAlive() const {
    int n = 0;
    for (const Enemy& e : mEnemies) {
        if (!e.alive) continue;
        if (e.type == EnemyType::Elite || e.type == EnemyType::Boss) continue;
        ++n;
    }
    return n;
}

int Game::specialEnemiesAlive() const {
    int n = 0;
    for (const Enemy& e : mEnemies) {
        if (!e.alive) continue;
        if (e.type == EnemyType::Elite || e.type == EnemyType::Boss) ++n;
    }
    return n;
}

int Game::attackersNow() const {
    int n = 0;
    for (const Enemy& e : mEnemies) {
        if (!e.alive) continue;
        if (e.state == Enemy::State::Windup || e.state == Enemy::State::Recover) ++n;
    }
    return n;
}

// V1.4.3：降级状态来自缓存（滞回 + 波次边界评估），不再逐帧按同屏数抖动开关
bool Game::degradeOutline() const { return !mOutlineOn; }
bool Game::degradeShadow() const { return !mShadowOn; }
int Game::damageNumberCap() const { return mDamageNumberMax; }

// 帧 CPU 成本（不含 vsync 等待）由 App 每帧喂入；这里只更新均值与伤害数字上限
void Game::noteFrameCost(float ms) {
    if (ms < 0.0f) return;
    mFrameMsAvg += (ms - mFrameMsAvg) * 0.05f;
    mFrameCostMs = mFrameMsAvg;
    mDamageNumberMax = (mParams.softwareRenderer || mFrameMsAvg > 16.0f) ? mParams.damageNumSoft
                                                                         : mParams.damageNumHw;
}

// 降级评估：只在波次边界（进节点 / 刷完一批）调用
// 关：同屏 > 阈值；回开：同屏 < 阈值 - 滞回（避免边界上下反复开关管线状态）
void Game::evaluatePerformance() {
    const int alive = enemiesAlive();
    const int hyst = std::max(0, mParams.degradeHysteresis);
    const bool costHigh = mFrameCostMs > mParams.degradeCostMs;
    const bool costOk = mFrameCostMs < mParams.recoverCostMs;

    if (mOutlineOn) {
        if (alive > mParams.outlineCutCount) mOutlineOn = false;
    } else if (alive < mParams.outlineCutCount - hyst) {
        mOutlineOn = true;
    }

    if (mShadowOn) {
        if (alive > mParams.shadowCutCount || costHigh) mShadowOn = false;
    } else if (alive < mParams.shadowCutCount - hyst && costOk) {
        mShadowOn = true;
    }
}

int Game::debugDamageNumbersAlive() const {
    int n = 0;
    for (const DamageNumber& d : mDamageNumbers) {
        if (d.alive) ++n;
    }
    return n;
}

void Game::setBanner(const char* text, float seconds) {
    mBannerText = text ? text : "";
    mBannerTimer = seconds;
}

// V1.4.4：操作提示（武器槽已满 / 货币不足等），与 banner 分开计时，UI 在准星下方显示
void Game::setNotice(const char* text, float seconds) {
    mNoticeText = text ? text : "";
    mNoticeTimer = seconds;
}

// V1.10.8：按当前关卡的难度倍率缩放波次数据。第一关（简单）整体压低刷怪总数、
// 放慢批间隔、减少同时进攻数并放宽限时；其余关卡倍率全为 1，行为与旧版完全一致。
RoomNode Game::scaledNode(int index) const {
    const auto& nodes = roomNodes();
    RoomNode node;
    if (nodes.empty()) return node;
    node = nodes[static_cast<size_t>(std::clamp(index, 0, static_cast<int>(nodes.size()) - 1))];
    const LevelDef& level = currentLevel();
    node.budget = std::max(1, static_cast<int>(std::lround(static_cast<float>(node.budget) * level.budgetMul)));
    node.gap = std::max(0.15f, node.gap * level.gapMul);
    node.atk = std::max(1, static_cast<int>(std::lround(static_cast<float>(node.atk) * level.atkMul)));
    node.duration = std::max(5.0f, node.duration * level.timeMul);
    return node;
}

// GDD v0.9 §1.3：按编成权重把 budget 铺成一条"出怪序列"，再按批取用
void Game::buildSpawnPlan(const RoomNode& node) {
    mSpawnPlan.clear();
    mSpawnPlanIndex = 0;
    mSpawnSide = 0;

    int weightSum = 0;
    for (const SpawnEntry& s : node.mix) weightSum += std::max(s.count, 0);
    if (weightSum <= 0 || node.budget <= 0) return;

    // 每种类型按权重分到 count，再按「均匀落点」交错铺开，避免同类扎堆
    struct Filled {
        EnemyType type = EnemyType::Grunt;
        int count = 0;
    };
    std::vector<Filled> filled;
    int assigned = 0;
    for (const SpawnEntry& s : node.mix) {
        Filled f;
        f.type = s.type;
        f.count = (node.budget * std::max(s.count, 0)) / weightSum;
        assigned += f.count;
        if (f.count > 0) filled.push_back(f);
    }
    // 余数按权重从大到小补
    if (assigned < node.budget && !filled.empty()) {
        int cursor = 0;
        while (assigned < node.budget) {
            filled[static_cast<size_t>(cursor) % filled.size()].count += 1;
            ++assigned;
            ++cursor;
        }
    }

    mSpawnPlan.assign(static_cast<size_t>(node.budget), filled.empty() ? EnemyType::Grunt : filled[0].type);
    std::vector<bool> used(static_cast<size_t>(node.budget), false);
    for (const Filled& f : filled) {
        const float step = static_cast<float>(node.budget) / static_cast<float>(std::max(f.count, 1));
        for (int j = 0; j < f.count; ++j) {
            int at = static_cast<int>((static_cast<float>(j) + 0.5f) * step);
            at = std::clamp(at, 0, node.budget - 1);
            while (used[static_cast<size_t>(at)]) at = (at + 1) % node.budget;
            used[static_cast<size_t>(at)] = true;
            mSpawnPlan[static_cast<size_t>(at)] = f.type;
        }
    }
}

void Game::startRoom(int index) {
    const auto& nodes = roomNodes();
    mRoomIndex = std::clamp(index, 0, static_cast<int>(nodes.size()) - 1);
    // V1.10.8：按当前关卡难度缩放后的波次副本（预算 / 批间隔 / 同时进攻数 / 限时）
    const RoomNode node = scaledNode(mRoomIndex);
    mNodeScaled = node;
    const bool zoneChanged = (node.zone != mZone);
    mZone = node.zone;
    (void)zoneChanged;

    mRoomElapsed = 0.0f;
    mSpawnTimer = 0.0f;
    mBatchRemaining = 0;
    // V1.6：每波独立倒计时；精英 / 首领波在数据表里给更长的 duration
    // V1.10.11：第十波（最终 BOSS）取消时间限制——界面不显示剩余时间，击杀 BOSS 即通关
    mPhase = WavePhase::Battle;
    const bool finalBoss = node.boss && !node.elite;
    mWaveLimit = finalBoss ? 0.0f : std::max(node.duration, 1.0f);
    mWaveTimer = mWaveLimit;
    mSettleTimer = 0.0f;
    mOvertime = false;
    mWaveGold = 0;
    mWaveXp = 0.0f;
    mNodeKills = 0;
    mWaveElites = 0;
    mSettleTitle.clear();
    // V1.4.7：同屏上限改为按区域（层）统一配置；只有精英房/首领房才为特殊怪预留名额，
    // 普通房的普通怪可以占满整个区域上限。
    const int zoneIndex = std::clamp(node.zone, 0, 2);
    mSpawnCap = std::max(1, mParams.zoneScreenCap[zoneIndex]);
    // V1.7：精英数量随波次增加（编成内额外精英，不改变本波总预算/总数）；
    // 最终首领波是「单挑 Boss」，不追加精英。
    const bool finalBossWave = node.boss && !node.elite;
    const int extraElites = finalBossWave ? 0 : mParams.waveEliteExtra(mRoomIndex);
    const int specials = (node.elite ? 1 : 0) + (node.boss ? 1 : 0) + extraElites;
    mSpecialCap = specials > 0 ? std::max(specials, mParams.zoneSpecialCap[zoneIndex]) : 0;
    mWaveElites = (node.elite ? 1 : 0) + extraElites;
    mAttackersCap = node.atk;
    if (mParams.softwareRenderer) mSpawnCap = std::min(mSpawnCap, std::max(1, mParams.maxEnemiesSoft));
    if (mSpecialCap > mSpawnCap) mSpecialCap = mSpawnCap;
    // V1.10.25：最终首领房 = 首领（开场即在场，不计预算）+ 预算内普通怪；层末房额外多 1 只 Boss
    mWaveTotal = node.budget + (node.elite ? 1 : 0) + node.boss;
    mSpawnBudget = node.budget;
    // V1.5：层末节点（精英 + Boss）的 Boss 与最后一波一起登场；最终首领房的 Boss 已在编成里
    mBossPending = node.boss && node.elite;
    mEliteWeaponDropped = false;

    mEnemies.clear();
    mBurstParticles.clear();
    mBurstRings.clear();
    mDelayedBlasts.clear();
    // GDD v0.8 §2.2：进入下一个节点生命回满、护盾重置（房内不再有任何自动回血）
    mPlayer.hp = mPlayer.maxHp;
    mPlayer.shield = mMods.shieldMax;
    mPlayer.toxicExposure = 0.0f;
    mPlayer.poisonRemaining = 0.0f;
    mPlayer.poisonTickTimer = 0.0f;

    buildSpawnPlan(node);
    // V1.7：额外精英占用编成最前面的名额（总数 / 预算不变，精英占比随波次上升）
    for (int i = 0; i < extraElites && i < static_cast<int>(mSpawnPlan.size()); ++i) {
        mSpawnPlan[static_cast<size_t>(i)] = EnemyType::Elite;
    }
    // 精英房：精英开场即在场（不计入 budget）
    if (node.elite) spawnElite();
    // V1.10.25：首领波改为「首领开场即在场 + 普通怪照常继续刷」，首领不计入预算
    mWaveBossSpawned = false;
    if (node.boss && !node.elite) {
        spawnEnemyAt(EnemyType::Boss, glm::vec3(0.0f), false);
        mWaveBossSpawned = true;
    }
    mBullets.clear();
    // 进入节点立即整批刷出第一波（进节点本身就是一次加载停顿，不必再分摊）
    spawnBatch(true);
    // 波次边界：按新节点的同屏数评估一次降级（刚进节点通常回开描边/阴影）
    evaluatePerformance();

    char buf[220];
    // V1.10.8：波次横幅带上章名 + 难度，进关第一眼就能看清自己在哪一关、什么难度
    // V1.10.11：第十波 BOSS 战写明「无时间限制 · 击败 BOSS 通关」
    if (finalBoss) {
        std::snprintf(buf, sizeof(buf), "%s · %s难度 · 第 %d/%d 波 · %s · BOSS 战 · 无时间限制", levelName(),
                      currentLevel().difficulty, mRoomIndex + 1, roomNodeCount(), node.name);
    } else {
        std::snprintf(buf, sizeof(buf), "%s · %s难度 · 第 %d/%d 波 · %s · 限时 %d 秒", levelName(),
                      currentLevel().difficulty, mRoomIndex + 1, roomNodeCount(), node.name,
                      static_cast<int>(mWaveLimit));
    }
    setBanner(buf, mParams.spawnBannerTime);
}

// V1.7 随机出生：按「边缘带 55% / 内部随机 45%」采样，要求离玩家足够远、不与现有敌人叠模；
// 采样失败（房间太小 / 位置被占）时回退到固定出怪点，保证刷怪永不中断。
glm::vec3 Game::sampleSpawnPoint(EnemyType type) const {
    const float hw = std::max(mRoom.width() * 0.5f, 6.0f);
    const float hd = std::max(mRoom.depth() * 0.5f, 6.0f);
    const float band = std::clamp(mParams.spawnEdgeBand, 1.0f, std::min(hw, hd) * 0.5f);
    const bool special = (type == EnemyType::Elite || type == EnemyType::Boss);
    const float needDist = mParams.spawnMinPlayerDist * (special ? 1.4f : 1.0f);

    for (int attempt = 0; attempt < 12; ++attempt) {
        glm::vec3 p(0.0f);
        const bool edge = randomRange(0.0f, 1.0f) < mParams.spawnEdgeChance;
        if (edge) {
            // 沿四条边随机取点，再朝场内收 0.8–band 米（贴墙但不卡墙）
            const int side = static_cast<int>(randomRange(0.0f, 4.0f)) % 4;
            const float u = randomRange(-1.0f, 1.0f);
            const float inset = randomRange(0.8f, band);
            switch (side) {
                case 0: p = glm::vec3(u * hw, 0.0f, -hd + inset); break;
                case 1: p = glm::vec3(u * hw, 0.0f, hd - inset); break;
                case 2: p = glm::vec3(-hw + inset, 0.0f, u * hd); break;
                default: p = glm::vec3(hw - inset, 0.0f, u * hd); break;
            }
        } else {
            p = glm::vec3(randomRange(-hw * 0.82f, hw * 0.82f), 0.0f, randomRange(-hd * 0.82f, hd * 0.82f));
        }
        const glm::vec3 raw = p;
        mRoom.resolveCircle(p, 0.45f);
        // V1.10.8：采样点被碰撞体推开说明落到楼体 / 车 / 灯柱里了，换一个点重采（不把怪刷进墙里）
        if (glm::length(p - raw) > 0.05f) continue;
        p.y = 0.0f;

        const float dx = p.x - mPlayer.pos.x;
        const float dz = p.z - mPlayer.pos.z;
        if (dx * dx + dz * dz < needDist * needDist) continue;

        bool crowded = false;
        for (const Enemy& e : mEnemies) {
            if (!e.alive) continue;
            const float ex = e.pos.x - p.x;
            const float ez = e.pos.z - p.z;
            if (ex * ex + ez * ez < 1.44f) {   // 1.2m 内不叠怪
                crowded = true;
                break;
            }
        }
        if (crowded) continue;
        return p;
    }

    // 兜底：固定出怪点（实验室 4 个 / 灰盒 2 个）
    const int spawnPoints = std::max(1, mRoom.enemySpawnCount());
    const glm::vec3 base = mRoom.enemySpawn(mSpawnSide % spawnPoints);
    return base + glm::vec3(0.0f, 0.0f, -1.8f);
}

void Game::spawnElite() {
    const glm::vec3 pos = sampleSpawnPoint(EnemyType::Elite);
    spawnEnemyAt(EnemyType::Elite, pos, false);
}

// V1.6：层末首领登场（预算清空 / 波次最后 1/4 / 时间到时触发）
void Game::spawnPendingBoss() {
    if (!mBossPending) return;
    mBossPending = false;
    const glm::vec3 pos = sampleSpawnPoint(EnemyType::Boss);
    ++mSpawnSide;
    spawnEnemyAt(EnemyType::Boss, pos, false);
    setBanner("层末首领登场", 3.0f);
    if (mAudio) mAudio->play(Sfx::Cannon, 0.7f);
}

// V1.10.11：本关 BOSS 名称（血条 / 横幅），关卡没配就用默认名
const char* Game::bossDisplayName() const {
    const LevelDef& lv = currentLevel();
    if (lv.bossName != nullptr && lv.bossName[0] != '\0') return lv.bossName;
    return "熔炉之核";
}

// V1.10.11：验证 / 截图用——在指定位置刷一只 BOSS（可选立即进入冲撞前摇）
void Game::debugSpawnBossAt(const glm::vec3& pos, bool windup) {
    spawnEnemyAt(EnemyType::Boss, pos, false, false);
    for (Enemy& e : mEnemies) {
        if (!e.alive || e.type != EnemyType::Boss) continue;
        // 调试 / 旧截图入口需要立即可行动的 Boss；正式最终 Boss 仍走 4 秒中心出土
        e.spawnRise = 0.0f;
        e.spawnAnim = 1.0f;
        if (!windup) break;
        glm::vec3 d = mPlayer.pos - e.pos;
        d.y = 0.0f;
        const float len = glm::length(d);
        e.slamDir = (len > 1.0e-4f) ? d / len : glm::vec3(0.0f, 0.0f, -1.0f);
        e.slamWind = 0.45f;   // 直接停在“预警已过半”的可读状态（验证 / 截图用）
        e.slamWindMax = 0.95f;
        break;
    }
}

void Game::debugKillBoss() {
    for (Enemy& e : mEnemies) {
        if (!e.alive || e.type != EnemyType::Boss) continue;
        e.hp = 0.0f;
        e.alive = false;
        e.state = Enemy::State::Dead;
        e.deathTime = mElapsed;
    }
}

int Game::debugBossCount() const {
    int n = 0;
    for (const Enemy& e : mEnemies) {
        if (e.alive && e.type == EnemyType::Boss) ++n;
    }
    return n;
}

float Game::debugBossHp() const {
    for (const Enemy& e : mEnemies) {
        if (e.alive && e.type == EnemyType::Boss) return e.hp;
    }
    return 0.0f;
}

float Game::debugBossMaxHp() const {
    for (const Enemy& e : mEnemies) {
        if (e.alive && e.type == EnemyType::Boss) return e.maxHp;
    }
    return 0.0f;
}

bool Game::debugBossWindingUp() const {
    for (const Enemy& e : mEnemies) {
        if (e.alive && e.type == EnemyType::Boss && e.slamWind > 0.0f) return true;
    }
    return false;
}

bool Game::debugBossDashing() const {
    for (const Enemy& e : mEnemies) {
        if (e.alive && e.type == EnemyType::Boss && e.slamDash > 0.0f) return true;
    }
    return false;
}

bool Game::debugBossRecovering() const {
    for (const Enemy& e : mEnemies) {
        if (e.alive && e.type == EnemyType::Boss && e.slamRecover > 0.0f) return true;
    }
    return false;
}

void Game::spawnBatch(bool wholeBatch) {    if (!mSpawningEnabled) return;
    // V1.10.8：批次 / 间隔 / 预算都读按关卡难度缩放后的副本
    const RoomNode& node = mNodeScaled;
    if (mSpawnBudget <= 0) return;

    // 当前批还没刷完：接着刷（V1.4.3：一批怪分摊到多帧，避免一帧内建一堆敌人/拖慢 AI）
    if (mBatchRemaining <= 0) {
        const int planned = static_cast<int>(mSpawnPlan.size()) - mSpawnPlanIndex;
        int n = std::min({node.batch, mSpawnBudget, std::max(planned, 0)});
        if (n <= 0) {
            // 计划耗尽但预算没走完（理论上不会发生）：按编成第一个类型补齐
            if (planned <= 0 && !node.mix.empty()) {
                mSpawnPlan.push_back(node.mix.front().type);
                mSpawnPlanIndex = static_cast<int>(mSpawnPlan.size()) - 1;
                n = std::min(node.batch, mSpawnBudget);
            }
            if (n <= 0) return;
        }
        mBatchRemaining = n;
    }

    // wholeBatch：进节点首帧整批刷；否则每帧最多 spawnPerFrame 只
    const int perFrame = wholeBatch ? mBatchRemaining : std::max(1, mParams.spawnPerFrame);
    int normalAlive = normalEnemiesAlive();
    int specialAlive = specialEnemiesAlive();
    int spawned = 0;
    for (; spawned < perFrame && spawned < mBatchRemaining; ++spawned) {
        EnemyType type = EnemyType::Grunt;
        if (mSpawnPlanIndex < static_cast<int>(mSpawnPlan.size())) {
            type = mSpawnPlan[static_cast<size_t>(mSpawnPlanIndex)];
        }
        // V1.4.7 同屏上限：普通怪只能占到「总上限 - 精英/首领预留名额」，
        // 特殊怪走预留名额；名额用完就停刷本批，等有怪死亡腾出位置再补。
        if (type == EnemyType::Elite || type == EnemyType::Boss) {
            if (specialAlive >= mSpecialCap || normalAlive + specialAlive >= mSpawnCap) break;
            ++specialAlive;
        } else {
            if (normalAlive >= normalSpawnCap() || normalAlive + specialAlive >= mSpawnCap) break;
            ++normalAlive;
        }
        if (mSpawnPlanIndex < static_cast<int>(mSpawnPlan.size())) ++mSpawnPlanIndex;
        // V1.7 随机出生：每只单独采样（场地边缘带 + 内部随机），固定出怪点只在采样失败时兜底
        ++mSpawnSide;
        const glm::vec3 pos = sampleSpawnPoint(type);
        spawnEnemyAt(type, pos, false);
    }
    if (spawned <= 0) {
        // 已到同屏上限：本批挂起不消耗预算，短冷却后重试（有怪死亡即可继续补）
        mSpawnTimer = 0.25f;
        return;
    }
    mBatchRemaining -= spawned;
    mSpawnBudget -= spawned;
    // 层末 Boss：预算刷完的这一批与 Boss 一起登场（"关卡最后一回合"）
    if (mBossPending && mSpawnBudget <= 0) spawnPendingBoss();
    // 批没刷完：把冷却清零，下一帧继续；刷完才进入正常批间隔
    mSpawnTimer = (mBatchRemaining > 0) ? 0.0f : node.gap;
    // 波次边界：同屏数变化只在这里评估降级（带滞回），不在渲染循环里逐帧跳
    evaluatePerformance();
}

void Game::spawnEnemyAt(EnemyType type, const glm::vec3& pos, bool reinforce, bool waveScale) {
    const EnemyArchetype& a = enemyArchetype(type);
    const ZoneDef& z = zoneDef(mZone);
    const bool boss = (type == EnemyType::Boss);
    const auto& nodes = roomNodes();
    const bool midBoss = boss && mRoomIndex >= 0 && mRoomIndex < static_cast<int>(nodes.size()) &&
                         nodes[static_cast<size_t>(mRoomIndex)].elite;
    const bool finalBoss = boss && mRoomIndex >= 0 && mRoomIndex < static_cast<int>(nodes.size()) &&
                           nodes[static_cast<size_t>(mRoomIndex)].boss &&
                           !nodes[static_cast<size_t>(mRoomIndex)].elite;
    // V1.7 逐波成长：生命 / 伤害 / 移速随波次加码（Boss 血量是固定的纪念碑，不参与生命成长）
    const float waveHp = waveScale ? mParams.waveHpMul(mRoomIndex) : 1.0f;
    const float waveDmg = waveScale ? mParams.waveDmgMul(mRoomIndex) : 1.0f;
    const float waveSpeed = waveScale ? mParams.waveSpeedMul(mRoomIndex) : 1.0f;

    Enemy e;
    e.type = type;
    e.uid = mNextEnemyUid++;
    // V1.8 关卡倍率：第二关（阳光庭院）敌人更硬更疼、掉落更多；第一关全部 ×1
    const LevelDef& level = currentLevel();
    // V1.5：层末 Boss 是「中途首领」，血量按层缩放（最终熔炉之核仍是 30000）
    // V1.10.11：关卡可给最终 BOSS 单独配血（第一关简单档 = 9000，绝对血量，不再叠 hpMul）
    const bool hasCustomBossHp = boss && !midBoss && level.bossHp > 0.0f;
    if (hasCustomBossHp) {
        e.maxHp = level.bossHp;
    } else {
        e.maxHp = midBoss ? a.hp * 0.08f * static_cast<float>(mZone + 1)
                          : (boss ? a.hp : a.hp * z.hpMul * waveHp);
        e.maxHp *= level.hpMul;
    }
    e.hp = e.maxHp;
    e.damage = a.damage * z.dmgMul * waveDmg * level.dmgMul;
    e.speed = a.speed * waveSpeed;
    e.radius = a.radius;
    e.attackRange = a.attackRange;
    e.ranged = a.ranged;
    e.xp = a.xp;
    e.gold = a.gold * level.goldMul;
    e.scale = a.scale;
    e.color = a.color;
    e.reinforce = reinforce;
    e.pos = pos;
    e.pos.y = 0.0f;
    // V1.10.16：出生即正脸朝玩家（此前一律 yaw=0，刷在侧后方时会先看到后脑勺再慢慢转回来）
    {
        const float dx = mPlayer.pos.x - e.pos.x;
        const float dz = mPlayer.pos.z - e.pos.z;
        if (dx * dx + dz * dz > 1.0e-6f) {
            e.yawDeg = glm::degrees(std::atan2(-dx, -dz));
        }
    }
    // V1.10.0：正式刷怪先进预警期；最终 Boss 改用 4 秒地下升起，期间冻结 AI / 不可受伤
    e.spawnAnim = finalBoss ? 1.0f : (waveScale ? -spawnWarnSeconds() : 0.0f);
    if (finalBoss) {
        e.spawnRiseDuration = 4.0f;
        e.spawnRise = e.spawnRiseDuration;
        e.spawnRiseDepth = 3.4f * e.scale;
        e.emergeFxTimer = 0.0f;
    }
    e.slot = static_cast<int>(mEnemies.size());
    // V1.10.11：本关 BOSS 的冲撞行为开关
    e.charger = boss && !midBoss && level.bossCharge;
    e.slamCd = 3.2f;
    // V1.10.14：转身速度按体型分档（越大越慢），配合 update() 里的平滑转向
    switch (type) {
        case EnemyType::Bomber: e.turnSpeedDeg = 620.0f; break;
        case EnemyType::Grunt: e.turnSpeedDeg = 460.0f; break;
        case EnemyType::Shooter: e.turnSpeedDeg = 300.0f; break;
        case EnemyType::Shield: e.turnSpeedDeg = 200.0f; break;
        case EnemyType::Elite: e.turnSpeedDeg = 170.0f; break;
        case EnemyType::Boss: e.turnSpeedDeg = 110.0f; break;
        default: e.turnSpeedDeg = 400.0f; break;
    }
    mRoom.resolveCircle(e.pos, e.radius);
    if (finalBoss) {
        e.pos.x = 0.0f;
        e.pos.z = 0.0f;
    }
    mEnemies.push_back(e);

    if (finalBoss) {
        const glm::vec3 dustColors[] = {
            {0.48f, 0.50f, 0.52f}, {0.48f, 0.34f, 0.24f},
            {0.68f, 0.56f, 0.36f}, {0.28f, 0.52f, 0.20f}
        };
        BurstRing ring;
        ring.pos = glm::vec3(0.0f, 0.10f, 0.0f);
        ring.color = dustColors[std::clamp(mLevelIndex, 0, 3)];
        ring.life = e.spawnRiseDuration;
        ring.startRadius = 0.25f;
        ring.endRadius = e.radius * 1.9f;
        ring.width = 0.12f;
        ring.alpha = 0.30f;
        mBurstRings.push_back(ring);
    }

    // V1.10.11：BOSS 登场提醒（横幅 + 音效），第十波进场第一眼就能看到
    if (boss && !midBoss) {
        char bossBuf[160];
        std::snprintf(bossBuf, sizeof(bossBuf), "BOSS 登场：%s · 击败即通关", bossDisplayName());
        setBanner(bossBuf, 4.5f);
        setNotice("BOSS 战：不定期冲撞（看地面预警）· 偶尔远程", 4.0f);
        if (mAudio) mAudio->play(Sfx::Cannon, 0.9f);
    }
}

// V1.6 波次收尾（Brotato 节奏）：
// 战斗结束（倒计时到点 / 提前清场）→ 自动收取地上材料 → 结算面板 →
// 有升级就先弹人物属性三选一 → 最后进商店 → 商店继续后才开下一波。
void Game::wipeNormalEnemies() {
    for (Enemy& e : mEnemies) {
        if (!e.alive) continue;
        if (e.type == EnemyType::Elite || e.type == EnemyType::Boss) continue;
        e.alive = false;
        e.state = Enemy::State::Dead;
        e.deathTime = mElapsed;
    }
}

void Game::endWave(bool timeout) {
    if (mPhase != WavePhase::Battle) return;
    if (mVictory || !mPlayer.alive) return;

    // 到点先清掉普通怪（精英/首领留作加时目标，见 updateRoom）
    if (timeout) wipeNormalEnemies();

    mPhase = WavePhase::Settle;
    mSettleTimer = economyTuning().settleAutoSeconds;
    mBullets.clear();   // V1.7：波末清掉残留弹幕，避免结算期间还在挨打

    // Brotato：波末地上材料自动回收，避免玩家被倒计时“没收”收益
    for (Pickup& p : mPickups) {
        if (!p.alive) continue;
        p.alive = false;
        addGold(p.gold);
        addXp(p.xp);
    }
    mPickups.clear();

    char buf[160];
    std::snprintf(buf, sizeof(buf), "第 %d/%d 波 结束 · 击杀 %d · 经验 +%d · 货币 +%d%s", mRoomIndex + 1, roomNodeCount(),
                  mNodeKills, static_cast<int>(mWaveXp), mWaveGold, timeout ? " · 时间到" : " · 提前清场");
    mSettleTitle = buf;
    mOvertime = false;   // 波已结束：HUD 不再显示「加时」
    setBanner("波次结算", 1.6f);
    if (mAudio) mAudio->play(Sfx::LevelUp, 0.4f);
}

// V1.10.24：「结束本批次」——ESC 暂停菜单里的按钮
// 语义：本波剩余内容全部放弃（不给击杀 / 经验 / 材料），立即进入波末结算。
//   · 普通波 / 精英波：清场上存活怪 + 未刷出的批次 + 待登场首领 → endWave(false)（结算文案「提前清场」）
//   · 最终首领波：与击杀首领一致 → 直接判通关（mVictory，不弹商店）
void Game::endWaveBatch() {
    if (mPhase != WavePhase::Battle || mVictory || !mPlayer.alive) return;
    mPaused = false;

    // ① 场上存活怪（含精英 / 首领）：直接移除，不结算击杀与掉落
    for (Enemy& e : mEnemies) e.alive = false;
    // ② 尚未刷出的批次 + 待登场首领
    mSpawnBudget = 0;
    mBatchRemaining = 0;
    mSpawnTimer = 0.0f;
    mBossPending = false;

    const auto& nodes = roomNodes();
    if (mRoomIndex >= 0 && mRoomIndex < static_cast<int>(nodes.size())) {
        const RoomNode& node = nodes[static_cast<size_t>(mRoomIndex)];
        if (node.boss && !node.elite) {
            // 最终首领波：跳过首领后与「击杀首领」同一条通关路径
            mVictory = true;
            mPhase = WavePhase::Settle;
            mSettleTimer = economyTuning().settleAutoSeconds;
            mBullets.clear();
            mSettleTitle = "通关：熔炉之核已被摧毁（本批次提前结束）";
            setBanner("通关！熔炉之核已被摧毁", 8.0f);
            if (mAudio) mAudio->play(Sfx::LevelUp, 0.5f);
            return;
        }
    }
    endWave(false);
}

void Game::advanceAfterSettle() {
    if (mPhase != WavePhase::Settle) return;
    if (mVictory) return;
    mSettleTimer = 0.0f;
    if (mPendingCards > 0) {
        // 升级排队在这里兑现：只给人物属性三选一
        mPhase = WavePhase::LevelUp;
        openCards();
        return;
    }
    openShop();
}

void Game::continueAfterSettle() {
    if (mPhase == WavePhase::Settle) advanceAfterSettle();
}

// ============================================================================
//  商店（GDD v0.8 §3：价格随节点成长、品质随层提升、刷新提品质）
// ============================================================================
int Game::shopNodesPassed() const {
    return mShopNextRoom >= 0 ? mShopNextRoom : mRoomIndex + 1;
}

void Game::openShop() {
    // V1.6：商店在「波末准备阶段」弹出（结算 → 升级 → 商店），关闭后才开下一波
    mPhase = WavePhase::Shop;
    const int next = mRoomIndex + 1;
    if (next < roomNodeCount()) {
        mShopNextRoom = next;
        mShopNextIsBoss = roomNodes()[static_cast<size_t>(next)].boss;
    } else {
        mShopNextRoom = -1;
        mShopNextIsBoss = false;
    }
    mShopOpen = true;
    mShopRerolls = 0;
    mShopFreeRerolls = mMods.freeShopRerolls;
    mShopRerollPrice = mShopFreeRerolls > 0 ? 0 : rerollPriceFor(0, mMods.rerollDiscount);

    // 利息芯片：每次进店结算余额利息（每层 8%，最多 3 层）
    int interestGain = 0;
    if (mMods.interest > 0.0f) {
        interestGain = static_cast<int>(std::floor(static_cast<float>(mCurrency) * mMods.interest));
        mCurrency += std::max(0, interestGain);
    }

    buildShopItems();
    if (interestGain > 0) {
        char buf[96];
        std::snprintf(buf, sizeof(buf), "补给站开张 · 利息 +%d 货币", interestGain);
        setBanner(buf, 2.0f);
    } else {
        setBanner("波次结束 · 补给站开张", 2.0f);
    }
    if (mAudio) mAudio->play(Sfx::LevelUp, 0.35f);
}

void Game::buildShopItems() {
    const EconomyTuning& t = economyTuning();
    const int passed = shopNodesPassed();
    const QualityWeights w = shopQualityWeights(mZone, mShopRerolls, mMods.shopLuck);

    for (int i = 0; i < 4; ++i) mShopItems[i] = ShopItem{};

    // V1.10.6：锁定卡先还原（价格冻结在锁定那一刻），锁着的格子不参与本次抽取
    std::vector<int> lockedWeaponIds;
    std::vector<const CardDef*> lockedDefs;
    for (int i = 0; i < 4; ++i) {
        if (!mShopLocked[i]) continue;
        ShopItem& held = mShopRestore[i];
        // 已不可能再买（武器满阶 / 道具满层 / 机制已拥有）→ 自动解锁，这一格重新上货
        if (!shopItemBuyable(held)) {
            mShopLocked[i] = false;
            held = ShopItem{};
            continue;
        }
        refreshShopItemAction(held);
        held.sold = false;
        held.locked = true;
        mShopItems[i] = held;
        if (held.kind == ShopItemKind::Weapon) lockedWeaponIds.push_back(held.weaponId);
        else if (held.def) lockedDefs.push_back(held.def);
    }

    std::vector<CardChoice> weaponPool = buildWeaponCards();
    // 锁定卡已占住货源：同一种武器 / 同一张道具不再重复上架（避免同屏两张同名卡）
    weaponPool.erase(std::remove_if(weaponPool.begin(), weaponPool.end(),
                                    [&](const CardChoice& c) {
                                        return std::find(lockedWeaponIds.begin(), lockedWeaponIds.end(),
                                                         c.weaponId) != lockedWeaponIds.end();
                                    }),
                     weaponPool.end());
    auto isLockedDef = [&](const CardDef* d) {
        return std::find(lockedDefs.begin(), lockedDefs.end(), d) != lockedDefs.end();
    };
    // 道具池：层数未满的可叠加道具（V1.10.4 四档品质）
    std::vector<const CardDef*> itemPool[kQualityCount];
    for (const CardDef& d : passiveItems()) {
        const int idx = itemIndex(d);
        const int stack = (idx >= 0 && idx < static_cast<int>(mItemStacks.size())) ? mItemStacks[static_cast<size_t>(idx)] : 0;
        if (stack >= d.stackMax) continue;   // 满层不再进池（GDD v0.8 §4.3）
        if (isLockedDef(&d)) continue;
        itemPool[clampQuality(d.rarity) - 1].push_back(&d);
    }
    // 机制卡：唯一，已获得的不再出现
    std::vector<const CardDef*> mechPool;
    for (const CardDef& d : mechCards()) {
        const bool owned = std::any_of(mOwnedMech.begin(), mOwnedMech.end(),
                                       [&](const std::string& id) { return id == d.id; });
        if (!owned && !isLockedDef(&d)) mechPool.push_back(&d);
    }

    auto takeIndex = [&](std::vector<const CardDef*>& pool) -> const CardDef* {
        if (pool.empty()) return nullptr;
        const int at = std::clamp(static_cast<int>(randomRange(0.0f, static_cast<float>(pool.size()) - 0.001f)), 0,
                                  static_cast<int>(pool.size()) - 1);
        const CardDef* def = pool[static_cast<size_t>(at)];
        pool.erase(pool.begin() + at);
        return def;
    };
    auto takeWeapon = [&](CardChoice& out) -> bool {
        if (weaponPool.empty()) return false;
        const int at = std::clamp(static_cast<int>(randomRange(0.0f, static_cast<float>(weaponPool.size()) - 0.001f)), 0,
                                  static_cast<int>(weaponPool.size()) - 1);
        out = weaponPool[static_cast<size_t>(at)];
        weaponPool.erase(weaponPool.begin() + at);
        return true;
    };
    auto rollRarity = [&]() {
        const float total = std::max(w.normal + w.rare + w.epic + w.legendary, 0.001f);
        const float r = randomRange(0.0f, total);
        if (r < w.normal) return 1;
        if (r < w.normal + w.rare) return 2;
        if (r < w.normal + w.rare + w.epic) return 3;
        return 4;
    };
    auto takeItem = [&]() -> const CardDef* {
        int rarity = rollRarity();
        for (int guard = 0; guard < kQualityCount; ++guard) {
            std::vector<const CardDef*>& pool = itemPool[clampQuality(rarity) - 1];
            if (!pool.empty()) return takeIndex(pool);
            rarity = rarity >= kQualityCount ? 1 : rarity + 1;   // 该品质没货 → 顺延
        }
        for (int r = 0; r < kQualityCount; ++r) {
            if (!itemPool[r].empty()) return takeIndex(itemPool[r]);
        }
        return nullptr;
    };

    for (int i = 0; i < t.shopItemCount; ++i) {
        if (mShopLocked[i]) continue;   // V1.10.6：锁定格保留原货，不重新抽取
        ShopItem& it = mShopItems[i];

        // 货架构成（GDD v0.8 §4.5）：道具 50 / 武器 24 / 机制 8 / 消耗 18
        float kindRoll = randomRange(0.0f, 100.0f);
        auto fillWeapon = [&]() -> bool {
            CardChoice c;
            if (!takeWeapon(c)) return false;
            const WeaponDef def = weaponDef(static_cast<WeaponId>(c.weaponId), mParams);
            it.kind = ShopItemKind::Weapon;
            it.weaponId = c.weaponId;
            it.tier = c.tier;
            it.name = c.name;
            it.rarity = c.rarity;
            it.action = c.action;
            it.targetSlot = c.targetSlot;
            it.price = priceOfWeapon(passed, mMods.shopDiscount, c.tier);
            char buf[224];
            std::snprintf(buf, sizeof(buf), "购买后直接生效：同名槽升阶 / 空槽装备 T%d / 满槽替换（基础 DPS %.0f · %s）",
                          c.tier + 1, def.baseDps, def.area ? "群战" : "单体");
            it.desc = buf;
            return true;
        };
        auto fillMech = [&]() -> bool {
            const CardDef* def = takeIndex(mechPool);
            if (!def) return false;
            it.kind = ShopItemKind::Mech;
            it.def = def;
            it.name = def->name;
            it.desc = def->desc;
            it.rarity = def->rarity;
            it.price = priceOfRarity(def->rarity, passed, mMods.shopDiscount);
            return true;
        };
        auto fillItem = [&]() -> bool {
            const CardDef* def = takeItem();
            if (!def) return false;
            const int idx = itemIndex(*def);
            const int stack = (idx >= 0 && idx < static_cast<int>(mItemStacks.size()))
                                  ? mItemStacks[static_cast<size_t>(idx)]
                                  : 0;
            it.kind = ShopItemKind::Item;
            it.def = def;
            it.name = def->name;
            it.rarity = def->rarity;
            it.price = priceOfRarity(def->rarity, passed, mMods.shopDiscount);
            char buf[192];
            std::snprintf(buf, sizeof(buf), "%s（%s · %d/%d 层）", def->desc, itemCategoryName(def->cat), stack,
                          def->stackMax);
            it.desc = buf;
            return true;
        };
        auto fillSupply = [&]() {
            it.kind = ShopItemKind::Supply;
            it.name = "应急修复";
            char buf[160];
            std::snprintf(buf, sizeof(buf), "立刻回复 %d 生命（每次进节点已回满，房内急救用）", t.supplyHeal);
            it.desc = buf;
            it.price = costOfSupply(passed, mMods.shopDiscount);
            it.rarity = 1;
        };

        bool filled = false;
        if (kindRoll < t.shopMixItem) filled = fillItem();
        else if (kindRoll < t.shopMixItem + t.shopMixWeapon) filled = fillWeapon();
        else if (kindRoll < t.shopMixItem + t.shopMixWeapon + t.shopMixMech) filled = fillMech();
        // 兜底：品类池抽空时依次尝试其它品类，最后落到消耗品
        if (!filled) filled = fillItem();
        if (!filled) filled = fillWeapon();
        if (!filled) filled = fillMech();
        if (!filled) fillSupply();
    }
}

bool Game::buyShopItem(int index) {
    if (!mShopOpen || index < 0 || index >= 4) return false;
    ShopItem& it = mShopItems[index];
    if (it.sold) return false;
    if (mCurrency < it.price) {
        setNotice("货币不足：先清理场上的核心再买");
        return false;
    }

    if (it.kind == ShopItemKind::Weapon) {
        // V1.5：武器不再进暂存区，直接装备 / 同名升阶 / 满槽替换（替换时可选出售旧枪）
        const bool wasLocked = it.locked;   // finalizePurchase 会清锁，先记下来给「取消替换」还原
        const AcquireResult r = acquireWeapon(static_cast<WeaponId>(it.weaponId), it.tier);
        if (r == AcquireResult::Invalid || r == AcquireResult::MaxTier) {
            setNotice(r == AcquireResult::MaxTier ? "该武器已满级（T4 传说），无法再升阶" : "该武器不可用");
            return false;
        }
        finalizePurchase(index);
        if (r == AcquireResult::NeedsReplace) {
            // 记录来源，取消替换时退款并恢复货架（含锁定状态）
            mPendingWeapon.fromShop = true;
            mPendingWeapon.shopIndex = index;
            mPendingWeapon.shopPrice = it.price;
            mPendingWeapon.shopLocked = wasLocked;
            it.sold = true;   // 货架已售出（取消时 confirmReplace 会恢复）
            setNotice("武器槽已满：确认替换（1 出售旧枪 / 2 不出售 / 0 取消）", 3.0f);
        }
        return true;
    }

    if (it.kind == ShopItemKind::Supply) {
        healPlayer(static_cast<float>(economyTuning().supplyHeal));
    } else {
        CardChoice c;
        c.kind = (it.kind == ShopItemKind::Mech) ? CardKind::Mech : CardKind::Item;
        c.def = it.def;
        c.name = it.name;
        c.desc = it.desc;
        c.rarity = it.rarity;
        applyCard(c);
    }
    finalizePurchase(index);
    return true;
}

void Game::finalizePurchase(int index) {
    if (index < 0 || index >= 4) return;
    ShopItem& it = mShopItems[index];
    mCurrency = std::max(0, mCurrency - it.price);
    it.sold = true;
    // V1.10.6：买走即解锁——本店显示「已售罄」，下次进店这一格重新上货（不会留下空槽）
    it.locked = false;
    mShopLocked[index] = false;
    mShopRestore[index] = ShopItem{};
    if (mAudio) mAudio->play(Sfx::Switch, 0.6f);
}

// —— V1.10.6：货架锁定 ——
// 规则：锁住的卡片跨回合留在原格（价格冻结在锁定那一刻），不进刷新池；
// 玩家继续点同一格的锁图标 → 解锁；买走 → 自动解锁；货架只有 4 格，所以上限就是 4 件。
bool Game::toggleShopLock(int index) {
    if (!mShopOpen || index < 0 || index >= 4) return false;
    ShopItem& it = mShopItems[index];
    if (it.sold) {
        setNotice("已售罄的卡片不能锁定");
        return false;
    }
    char buf[192];
    if (it.locked) {
        it.locked = false;
        mShopLocked[index] = false;
        mShopRestore[index] = ShopItem{};
        std::snprintf(buf, sizeof(buf), "已解锁：%s（下次刷新 / 进店会被换掉）", it.name.c_str());
        setNotice(buf);
    } else {
        if (shopLockedCount() >= 4) {
            setNotice("货架最多同时锁定 4 件");
            return false;
        }
        it.locked = true;
        mShopLocked[index] = true;
        mShopRestore[index] = it;
        mShopRestore[index].sold = false;
        std::snprintf(buf, sizeof(buf), "已锁定：%s（%d 货币）· 之后每回合都留在货架，价格不变", it.name.c_str(),
                      it.price);
        setNotice(buf, 2.6f);
    }
    if (mAudio) mAudio->play(Sfx::Switch, 0.55f);
    return true;
}

int Game::shopLockedCount() const {
    int n = 0;
    for (int i = 0; i < 4; ++i) {
        if (mShopLocked[i]) ++n;
    }
    return n;
}

// 锁定卡是否还值得留（买不到就别锁着占格）
bool Game::shopItemBuyable(const ShopItem& it) const {
    switch (it.kind) {
        case ShopItemKind::Weapon: {
            for (int s = 0; s < kMaxSlots; ++s) {
                const WeaponSlot& slot = mWeapons.slots[s];
                if (!slot.occupied() || slot.weaponId != it.weaponId) continue;
                return slot.tier < kMaxTier - 1;   // 同名武器已满阶：再买也升不动
            }
            return true;
        }
        case ShopItemKind::Item: {
            if (!it.def) return false;
            const int idx = itemIndex(*it.def);
            if (idx < 0 || idx >= static_cast<int>(mItemStacks.size())) return false;
            return mItemStacks[static_cast<size_t>(idx)] < it.def->stackMax;
        }
        case ShopItemKind::Mech: {
            if (!it.def) return false;
            return std::none_of(mOwnedMech.begin(), mOwnedMech.end(),
                                [&](const std::string& id) { return id == it.def->id; });
        }
        case ShopItemKind::Supply:
            return true;
    }
    return true;
}

// 跨回合后玩家的槽位 / 阶数会变，锁定武器的「升阶 / 装空槽」提示要重算
void Game::refreshShopItemAction(ShopItem& it) const {
    if (it.kind != ShopItemKind::Weapon) return;
    int ownedSlot = -1;
    for (int s = 0; s < kMaxSlots; ++s) {
        if (mWeapons.slots[s].occupied() && mWeapons.slots[s].weaponId == it.weaponId) {
            ownedSlot = s;
            break;
        }
    }
    it.action = ownedSlot >= 0 ? 1 : 0;
    it.targetSlot = ownedSlot;
}

bool Game::rerollShop() {
    if (!mShopOpen) return false;
    // V1.10.6：4 格全锁时刷新没有任何可换的格子，直接拒绝且不扣钱
    if (shopLockedCount() >= 4) {
        setNotice("4 格全部锁定：先解锁再刷新（本次不扣钱）");
        return false;
    }
    if (mShopFreeRerolls > 0) {
        --mShopFreeRerolls;   // 免费刷新：不扣钱
    } else {
        if (mCurrency < mShopRerollPrice) {
            setNotice("货币不足：无法刷新货架");
            return false;
        }
        mCurrency -= mShopRerollPrice;
    }
    ++mShopRerolls;
    mShopRerollPrice = mShopFreeRerolls > 0 ? 0 : rerollPriceFor(mShopRerolls, mMods.rerollDiscount);
    buildShopItems();
    if (mAudio) mAudio->play(Sfx::Switch, 0.6f);
    return true;
}

void Game::continueAfterShop() {
    if (!mShopOpen) return;
    mShopOpen = false;
    const int next = mShopNextRoom;
    const bool boss = mShopNextIsBoss;
    mShopNextRoom = -1;
    mShopNextIsBoss = false;
    if (next < 0 || next >= roomNodeCount()) return;
    startRoom(next);
    const RoomNode& node = roomNodes()[static_cast<size_t>(next)];
    if (boss) {
        setBanner(node.elite ? "层末首领战" : "首领房 · 熔炉之核", 4.0f);
    }
}

// ============================================================================
//  武器获取（V1.5：暂存区已删除）—— 空槽直接装备 / 同名升阶 / 满槽替换
// ============================================================================
int Game::weaponRefundValue(int weaponId, int tier) const {
    (void)weaponId;
    const float price = static_cast<float>(priceOfWeapon(shopNodesPassed(), 0.0f));
    const float tierMul = static_cast<float>(std::clamp(tier, 0, kMaxTier - 1) + 1);
    return std::max(1, static_cast<int>(std::floor(price * economyTuning().refundFrac * tierMul)));
}

int Game::weakestSlot() const {
    int weakest = -1;
    float lowest = 1.0e9f;
    for (int s = 0; s < kMaxSlots; ++s) {
        if (!mWeapons.slots[s].occupied()) continue;
        const WeaponDef d = weaponDefAt(static_cast<WeaponId>(mWeapons.slots[s].weaponId),
                                        mWeapons.slots[s].tier, mParams);
        const float dps = d.burstDps();
        if (dps < lowest) {
            lowest = dps;
            weakest = s;
        }
    }
    return weakest;
}

AcquireResult Game::acquireWeapon(WeaponId id, int tier) {
    const int wid = static_cast<int>(id);
    if (wid < 0 || wid >= kWeaponCount) return AcquireResult::Invalid;
    const int t = std::clamp(tier, 0, kMaxTier - 1);

    // 1) 同名且未满阶 → 升阶（阶数取「现有 +1」与「来货阶数」的较大者）
    for (int s = 0; s < kMaxSlots; ++s) {
        WeaponSlot& slot = mWeapons.slots[s];
        if (!slot.occupied() || slot.weaponId != wid) continue;
        if (slot.tier >= kMaxTier - 1) return AcquireResult::MaxTier;
        slot.tier = std::min(kMaxTier - 1, std::max(slot.tier + 1, t));
        const WeaponDef d = weaponDefAt(id, slot.tier, mParams);
        slot.ammo = d.magSize;
        slot.energy = d.energyMax;
        slot.reloading = false;
        if (mAudio) mAudio->play(Sfx::LevelUp, 0.5f);
        return AcquireResult::Upgraded;
    }

    // 2) 空槽 → 直接装备
    for (int s = 0; s < kMaxSlots; ++s) {
        if (mWeapons.slots[s].occupied()) continue;
        equipWeapon(s, id, t);
        if (mAudio) mAudio->play(Sfx::Switch, 0.65f);
        return AcquireResult::Equipped;
    }

    // 3) 满槽 → 替换最弱的一把，并弹确认框选择是否出售被替换的武器
    const int weak = weakestSlot();
    if (weak < 0) return AcquireResult::Invalid;
    mPendingWeapon.active = true;
    mPendingWeapon.id = wid;
    mPendingWeapon.tier = t;
    mPendingWeapon.slot = weak;
    mPendingWeapon.replacedId = mWeapons.slots[weak].weaponId;
    mPendingWeapon.refund = weaponRefundValue(mWeapons.slots[weak].weaponId, mWeapons.slots[weak].tier);
    mReplaceOpen = true;
    return AcquireResult::NeedsReplace;
}

void Game::confirmReplace(int choice) {
    if (!mReplaceOpen || !mPendingWeapon.active) return;
    const PendingWeapon pending = mPendingWeapon;
    mReplaceOpen = false;
    mPendingWeapon = PendingWeapon{};

    // 0 = 取消：商店购买触发的把货款退回并恢复货架
    if (choice <= 0) {
        if (pending.fromShop && pending.shopIndex >= 0 && pending.shopIndex < 4) {
            ShopItem& it = mShopItems[pending.shopIndex];
            it.sold = false;
            mCurrency += pending.shopPrice;
            // V1.10.6：购买时清了锁，取消替换要把锁定状态一并还原
            it.locked = pending.shopLocked;
            mShopLocked[pending.shopIndex] = pending.shopLocked;
            mShopRestore[pending.shopIndex] = pending.shopLocked ? it : ShopItem{};
            if (pending.shopLocked) mShopRestore[pending.shopIndex].sold = false;
            setNotice("已取消替换：购买取消，货币已退回");
        }
        return;
    }

    if (pending.slot < 0 || pending.slot >= kMaxSlots) return;
    equipWeapon(pending.slot, static_cast<WeaponId>(pending.id), pending.tier);
    if (choice == 1) {
        // 出售被替换掉的武器（按阶数累进返还）
        mCurrency += std::max(0, pending.refund);
        char buf[96];
        std::snprintf(buf, sizeof(buf), "已出售被替换武器：+%d 货币", pending.refund);
        setNotice(buf);
    } else {
        setNotice("已替换武器（被替换的武器未出售）");
    }
    if (mAudio) mAudio->play(Sfx::Switch, 0.6f);
}

void Game::debugForceShopWeapon(int index, WeaponId id, int tier) {
    if (index < 0 || index >= 4) return;
    const int t = std::clamp(tier, 0, kMaxTier - 1);
    ShopItem& it = mShopItems[index];
    it = ShopItem{};
    // 强制改货：这一格的锁定一并解除（否则下次刷新会把测试用卡还原回去）
    mShopLocked[index] = false;
    mShopRestore[index] = ShopItem{};
    it.kind = ShopItemKind::Weapon;
    it.weaponId = static_cast<int>(id);
    it.tier = t;
    it.rarity = 1;
    it.price = priceOfWeapon(shopNodesPassed(), 0.0f);
    it.name = weaponDef(id, mParams).name;
    it.desc = "测试用货架武器";
}

// ============================================================================
//  伤害数字（GDD v0.9 §4.3）：池化 + 同目标 100ms 合并 + 上限 48 / 软渲 24
// ============================================================================
void Game::spawnDamageNumber(int enemyIndex, float value, bool crit) {
    if (enemyIndex < 0 || enemyIndex >= static_cast<int>(mEnemies.size())) return;
    const Enemy& e = mEnemies[static_cast<size_t>(enemyIndex)];
    if (value <= 0.0f) return;

    // 同目标 100ms 内合并成一个数字
    for (DamageNumber& d : mDamageNumbers) {
        if (!d.alive || d.targetId != e.uid) continue;
        if (d.mergeTimer > 0.0f) {
            d.value += value;
            d.crit = d.crit || crit;
            d.age = 0.0f;
            d.mergeTimer = 0.1f;
            d.pos = e.pos + glm::vec3(0.0f, 1.95f * e.scale, 0.0f);
            return;
        }
    }

    DamageNumber* slot = nullptr;
    for (DamageNumber& d : mDamageNumbers) {
        if (!d.alive) {
            slot = &d;
            break;
        }
    }
    if (!slot) {
        if (static_cast<int>(mDamageNumbers.size()) < mDamageNumberMax) {
            mDamageNumbers.push_back(DamageNumber{});
            slot = &mDamageNumbers.back();
        } else if (!mDamageNumbers.empty()) {
            // 超出上限：丢弃最旧的
            slot = &mDamageNumbers.front();
            for (DamageNumber& d : mDamageNumbers) {
                if (d.age > slot->age) slot = &d;
            }
        }
    }
    if (!slot) return;

    *slot = DamageNumber{};
    slot->alive = true;
    slot->value = value;
    slot->crit = crit;
    slot->targetId = e.uid;
    slot->age = 0.0f;
    slot->life = 0.62f;
    slot->mergeTimer = 0.1f;
    slot->pos = e.pos + glm::vec3(randomRange(-0.18f, 0.18f), 1.95f * e.scale, randomRange(-0.18f, 0.18f));
}

void Game::updateDamageNumbers(float dt) {
    for (DamageNumber& d : mDamageNumbers) {
        if (!d.alive) continue;
        d.age += dt;
        d.mergeTimer = glm::max(0.0f, d.mergeTimer - dt);
        if (d.age >= d.life) d.alive = false;
    }
}

void Game::updateRoom(float dt) {
    if (!mRoomsEnabled) return;
    if (mPhase != WavePhase::Battle) return;
    if (mVictory || !mPlayer.alive) return;

    // V1.10.25：首领一死立即通关（首领波里小怪可能还在刷，不等它们清完）
    if (mWaveBossSpawned) {
        bool bossAlive = false;
        for (const Enemy& e : mEnemies) {
            if (e.alive && e.type == EnemyType::Boss) {
                bossAlive = true;
                break;
            }
        }
        if (!bossAlive) {
            mVictory = true;
            mPhase = WavePhase::Settle;
            mSettleTitle = "通关：熔炉之核已被摧毁";
            setBanner("通关！熔炉之核已被摧毁", 8.0f);
            return;
        }
    }

    // V1.6：层末首领不再等预算彻底刷完（有倒计时可能来不及），
    // 预算清空或波次进入最后 1/4 时登场，保证「有 Boss 的波次」名副其实
    if (mBossPending && (mSpawnBudget <= 0 || mWaveTimer <= mWaveLimit * 0.25f)) {
        spawnPendingBoss();
    }

    // V1.6：波次倒计时。到点先清普通怪；精英/首领没死就进入加时（HUD 显示“加时”）
    // V1.10.11 / V1.10.25：第 5 波（层末首领）没有时间限制（mWaveLimit<=0），这里整段跳过，不会判负/清怪
    if (mWaveLimit > 0.0f) {
        mWaveTimer = std::max(0.0f, mWaveTimer - dt);
        if (mWaveTimer <= 0.0f && !mOvertime) {
            mOvertime = true;
            if (mBossPending) spawnPendingBoss();
            mSpawnBudget = 0;
            mBatchRemaining = 0;
            wipeNormalEnemies();
            if (specialEnemiesAlive() > 0) {
                setNotice("时间到：击败精英/首领后结算", 2.6f);
                if (mAudio) mAudio->play(Sfx::Cannon, 0.5f);
            }
        }
    }

    // GDD v0.9 §1.5：预算没刷完就持续补批；同屏上限由 spawnBatch 按普通/特殊名额判定
    if (mSpawnBudget > 0) {
        mSpawnTimer -= dt;
        if (mSpawnTimer <= 0.0f) {
            ScopedStage stage("spawn");
            spawnBatch();
        }
        return;
    }

    if (enemiesAlive() > 0) return;

    // 最终首领被击杀 → 通关（不弹商店）
    const auto& nodes = roomNodes();
    const RoomNode& node = nodes[static_cast<size_t>(mRoomIndex)];
    if (node.boss && !node.elite) {
        mVictory = true;
        mPhase = WavePhase::Settle;
        mSettleTitle = "通关：熔炉之核已被摧毁";
        setBanner("通关！熔炉之核已被摧毁", 8.0f);
        return;
    }

    endWave(mWaveLimit > 0.0f && mWaveTimer <= 0.0f);
}

// ============================================================================
//  经验 / 升级 / 三选一
// ============================================================================
void Game::addXp(float amount) {
    if (amount <= 0.0f) return;
    const float gained = amount * mMods.xpMul();
    mXp += gained;
    mWaveXp += gained;

    while (mXp >= mXpNeed && mLevel < 99) {
        mXp -= mXpNeed;
        ++mLevel;
        mXpNeed = xpNeedForLevel(mLevel, mParams);
        ++mPendingCards;
        // GDD v0.8 §2.1：升级上限 +4，直接补满这 4 点，再额外回复「已损失生命」的 15%
        const float lost = std::max(0.0f, mPlayer.maxHp - mPlayer.hp);
        mPlayer.maxHp += mParams.hpPerLevel;
        mPlayer.hp = std::min(mPlayer.maxHp, mPlayer.hp + mParams.hpPerLevel);
        mPlayer.hp = std::min(mPlayer.maxHp, mPlayer.hp + lost * mParams.levelHealFrac);
        mWeapons.unlocked = kMaxSlots;
        if (mAudio) mAudio->play(Sfx::LevelUp, 0.7f);
    }

    // V1.6 Brotato 时序：战斗中升级只排队，不打断战斗；波末结算后再弹人物属性三选一
    if (mPendingCards > 0 && !mCardOpen && mPhase == WavePhase::LevelUp) openCards();
}

void Game::openCards() {
    if (mPendingCards <= 0) return;
    mCards = rollCards();
    // 每次升级重置刷新次数与价格（GDD v0.7 占位：4 起，逐次递增）
    mCardRerolls = 0;
    mCardRerollPrice = cardRerollPriceFor(0);
    mCardOpen = true;
}

bool Game::rerollCards() {
    if (!mCardOpen) return false;
    // GDD v0.7 §3.1：每次升级最多刷 2 次，防无限刷
    if (mCardRerolls >= economyTuning().cardRerollMaxPerLevel) return false;
    if (mCurrency < mCardRerollPrice) return false;
    mCurrency -= mCardRerollPrice;
    ++mCardRerolls;
    mCardRerollPrice = cardRerollPriceFor(mCardRerolls);
    mCards = rollCards();
    if (mAudio) mAudio->play(Sfx::Switch, 0.6f);
    return true;
}

CardChoice Game::debugMakeCard(const CardDef& def) {
    CardChoice c;
    c.kind = def.kind;
    c.name = def.name;
    c.desc = def.desc;
    c.rarity = def.rarity;
    c.def = &def;
    return c;
}

std::vector<CardChoice> Game::buildWeaponCards() const {
    std::vector<CardChoice> out;
    for (int i = 0; i < kWeaponCount; ++i) {
        const WeaponId id = static_cast<WeaponId>(i);
        const WeaponDef def = weaponDef(id, mParams);

        int ownedSlot = -1;
        for (int s = 0; s < kMaxSlots; ++s) {
            if (mWeapons.slots[s].weaponId == i) {
                ownedSlot = s;
                break;
            }
        }
        // 满阶不再出（GDD v0.5 §4）
        if (ownedSlot >= 0 && mWeapons.slots[ownedSlot].tier >= kMaxTier - 1) continue;

        CardChoice c;
        c.kind = CardKind::Weapon;
        c.weaponId = i;
        c.name = def.name;
        c.targetSlot = ownedSlot;

        if (ownedSlot >= 0) {
            const int nextTier = mWeapons.slots[ownedSlot].tier + 1;
            c.action = 1;
            c.tier = nextTier;   // V1.5：购买即升阶，阶数随卡带到目标槽
            c.rarity = qualityOfTier(nextTier);   // V1.10.4：武器品质 = 目标阶数（T1 白 / T4 红）
            c.name += std::string(" ") + tierLabel(nextTier);
            char buf[200];
            std::snprintf(buf, sizeof(buf), "购买即升阶 %s → %s（DPS ×%.2f）",
                          tierLabel(nextTier - 1), tierLabel(nextTier), kTierMul[nextTier] / kTierMul[nextTier - 1]);
            c.desc = buf;
        } else {
            c.action = 0;
            c.rarity = 1;
            char buf[200];
            std::snprintf(buf, sizeof(buf), "购买即装备到空槽 T1（基础 DPS %.0f · %s）", def.baseDps,
                          def.area ? "群战" : "单体");
            c.desc = buf;
        }
        out.push_back(c);
    }
    return out;
}

std::vector<CardChoice> Game::rollCards() {
    // V1.5：升级三选一 = 人物属性池（不含武器 / 道具 / 机制；商店独立负责道具与武器）
    std::vector<CardChoice> pool;
    for (const CardDef& d : attributeUpgrades()) {
        CardChoice c = debugMakeCard(d);
        c.kind = CardKind::Attr;
        pool.push_back(c);
    }

    auto drawFrom = [this](std::vector<CardChoice>& cards) -> CardChoice {
        const int idx = std::clamp(static_cast<int>(randomRange(0.0f, static_cast<float>(cards.size()) - 0.001f)), 0,
                                   static_cast<int>(cards.size()) - 1);
        CardChoice c = cards[static_cast<size_t>(idx)];
        cards.erase(cards.begin() + idx);
        return c;
    };

    // V1.10.4：四档品质按权重抽（白 55 / 紫 30 / 金 12 / 红 3），红档只是偶尔出现
    static const float kCardQualityWeights[kQualityCount] = {55.0f, 30.0f, 12.0f, 3.0f};
    std::vector<CardChoice> buckets[kQualityCount];
    for (const CardChoice& c : pool) {
        buckets[clampQuality(c.rarity) - 1].push_back(c);
    }

    std::vector<CardChoice> out;
    for (int i = 0; i < 3; ++i) {
        int pick = -1;
        for (int guard = 0; guard < kQualityCount && pick < 0; ++guard) {
            float total = 0.0f;
            for (int q = 0; q < kQualityCount; ++q) {
                if (!buckets[q].empty()) total += kCardQualityWeights[q];
            }
            if (total <= 0.0f) break;
            float r = randomRange(0.0f, total);
            for (int q = 0; q < kQualityCount; ++q) {
                if (buckets[q].empty()) continue;
                if (r < kCardQualityWeights[q]) {
                    pick = q;
                    break;
                }
                r -= kCardQualityWeights[q];
            }
        }
        if (pick < 0) {
            for (int q = 0; q < kQualityCount; ++q) {
                if (!buckets[q].empty()) {
                    pick = q;
                    break;
                }
            }
        }
        if (pick < 0) break;
        out.push_back(drawFrom(buckets[pick]));
    }
    return out;
}

bool Game::tryApplyCard(const CardChoice& card) {
    if (card.kind == CardKind::Weapon) return false;   // 武器不再从升级里出
    if (!card.def) return false;

    if (card.kind == CardKind::Attr) {
        // 人物属性：直接叠加到本局数值，不计入道具层数（商店道具仍走下面的层数逻辑）
        applyItemEffect(*card.def, 1);
        return true;
    }

    if (card.kind == CardKind::Mech) {
        const bool owned = std::any_of(mOwnedMech.begin(), mOwnedMech.end(),
                                       [&](const std::string& id) { return id == card.def->id; });
        if (owned) return false;   // 机制卡唯一
        mOwnedMech.push_back(card.def->id);
        applyItemEffect(*card.def, 1);
        return true;
    }

    const int idx = itemIndex(*card.def);
    if (idx < 0) return false;
    if (idx >= static_cast<int>(mItemStacks.size())) mItemStacks.resize(passiveItems().size(), 0);
    if (mItemStacks[static_cast<size_t>(idx)] >= card.def->stackMax) return false;
    ++mItemStacks[static_cast<size_t>(idx)];
    applyItemEffect(*card.def, mItemStacks[static_cast<size_t>(idx)]);
    return true;
}

void Game::applyCard(const CardChoice& card) { (void)tryApplyCard(card); }

void Game::applyItemEffect(const CardDef& def, int totalStacks) {
    (void)totalStacks;   // 每层加的增量都相同，直接按层累加（GDD v0.8 §4.3）
    const CardEffect& e = def.effect;
    mMods.dmgAdd += e.dmgAdd;
    mMods.rateAdd += e.rateAdd;
    mMods.critAdd += e.critAdd;
    mMods.critMul += e.critMulAdd;
    mMods.accuracyAdd += e.accuracyAdd;
    if (e.maxHp > 0.0f) mPlayer.maxHp += e.maxHp;
    if (e.healNow > 0.0f) healPlayer(e.healNow);
    mMods.shieldMax += e.shieldMax;
    mMods.dmgReduce = std::min(0.50f, mMods.dmgReduce + e.dmgReduce);
    mMods.windowAdd += e.windowAdd;
    mMods.xpAdd += e.xpAdd;
    mMods.currencyAdd += e.currencyAdd;
    mMods.areaAdd += e.areaAdd;
    mMods.eliteAdd += e.eliteAdd;
    mMods.pickupRangeAdd += e.pickupRange;
    mMods.attackRangeAdd += e.attackRange;
    mMods.shopDiscount = std::min(0.32f, mMods.shopDiscount + e.shopDiscount);
    mMods.rerollDiscount = std::min(0.45f, mMods.rerollDiscount + e.rerollDiscount);
    mMods.shopLuck += e.shopLuck;
    mMods.interest += e.interest;
    mMods.freeShopRerolls += e.freeReroll;
    if (e.goldNow > 0) mCurrency += e.goldNow;
    if (e.lowHpDmg > 1.0f) mMods.lowHpDmg = std::max(mMods.lowHpDmg, e.lowHpDmg);
}

void Game::finishCurrentCard() {
    ++mCardsTaken;
    mCardFlash = 0.6f;
    mCards.clear();
    mCardOpen = false;
    if (mPendingCards > 0) --mPendingCards;
    if (mPendingCards > 0) {
        openCards();
    } else if (mPhase == WavePhase::LevelUp) {
        // 升级选完 → 波末准备阶段的商店（V1.6 Brotato 顺序）
        openShop();
    }
}

void Game::chooseCard(int index) {
    if (!mCardOpen) return;
    if (mCards.empty()) {   // 兜底：没有任何可选卡时直接关闭，避免面板卡死
        finishCurrentCard();
        return;
    }
    if (index < 0 || index >= static_cast<int>(mCards.size())) return;

    const CardChoice card = mCards[static_cast<size_t>(index)];

    // 防御：卡片池已不含武器，这里只兜底处理历史数据
    if (card.kind == CardKind::Weapon) {
        acquireWeapon(static_cast<WeaponId>(card.weaponId), card.tier);
        finishCurrentCard();
        return;
    }

    applyCard(card);
    finishCurrentCard();
}

// ============================================================================
//  场景
// ============================================================================
// V1.10.0：任意槽位的手持摆位（buildScene 与开火枪口共用同一套参数，保证枪口位置一致）
ViewmodelPose Game::viewmodelPoseAt(int slotIndex) const {
    const int idx = std::clamp(slotIndex, 0, kMaxSlots - 1);
    const WeaponSlot& slot = mWeapons.slots[idx];
    const WeaponId wid = slot.occupied() ? static_cast<WeaponId>(slot.weaponId) : WeaponId::Rifle;
    const WeaponDef def = weaponDef(wid, mParams);
    const WeaponAssetDef& adef = weaponAssetDef(static_cast<int>(wid));
    const float raise = 1.0f - glm::clamp(mWeapons.switchTimer / 0.18f, 0.0f, 1.0f);
    const Mesh* modelMesh = mAssets ? mAssets->weaponMesh(static_cast<int>(wid)) : nullptr;
    return planViewmodel(slot, def, mCamera, mElapsed, raise, modelMesh != nullptr, adef.yawDeg, adef.displayLength,
                         adef.tint, adef.model);
}

glm::vec3 Game::debugMuzzlePosition() const { return viewmodelPoseAt(mWeapons.selected).muzzle; }

// V1.10.1：悬浮展示只算“已装备且不是当前手动槽”的武器，顺序与 buildScene 一致
int Game::showcaseCount() const {
    int n = 0;
    for (int i = 0; i < kMaxSlots; ++i) {
        if (i != mWeapons.selected && mWeapons.slots[i].occupied()) ++n;
    }
    return n;
}

int Game::showcaseIndexForSlot(int slotIndex) const {
    if (slotIndex < 0 || slotIndex >= kMaxSlots || slotIndex == mWeapons.selected) return -1;
    if (!mWeapons.slots[slotIndex].occupied()) return -1;
    int idx = 0;
    for (int i = 0; i < slotIndex; ++i) {
        if (i != mWeapons.selected && mWeapons.slots[i].occupied()) ++idx;
    }
    return idx;
}

ShowcasePose Game::showcasePoseForSlot(int slotIndex) const {
    const int idx = showcaseIndexForSlot(slotIndex);
    if (idx < 0) return ShowcasePose{};
    const int wid = mWeapons.slots[slotIndex].weaponId;
    const WeaponAssetDef& adef = weaponAssetDef(wid);
    return planShowcase(idx, showcaseCount(), mCamera, mElapsed, adef.displayLength, adef.yawDeg);
}

ShowcasePose Game::debugShowcasePose(int slotIndex) const { return showcasePoseForSlot(slotIndex); }

int Game::debugSpawnWarnCount() const {
    int n = 0;
    for (const Enemy& e : mEnemies) {
        if (e.alive && e.spawnAnim < 0.0f) ++n;
    }
    return n;
}

void Game::buildScene(SceneView& out, bool includeViewmodel) const {
    out.opaque.clear();
    out.transparent.clear();
    out.viewmodel.clear();

    out.camera = mCamera;
    out.worldExtent = mRoom.worldExtent();
    // 场景光照（V1.5：炼金实验室 = 暖橙主光 + 暗紫环境；灰盒房保持中性白）
    out.lightDir = mRoom.lightDir();
    out.lightColor = mRoom.lightColor();
    out.lightIntensity = mRoom.lightIntensity();
    out.clearColor = mRoom.clearColor();
    // V1.10.39：室外三关加程序化天空（顶部→地平线渐变 + 主光光晕）；实验室是室内，保持纯色背景。
    if (mParams.ambientFx) {
        switch (mRoom.theme()) {
            case RoomTheme::CityStreet:
                out.skyGradient = true;
                out.skyTop = glm::vec3(0.20f, 0.18f, 0.30f);
                out.skyHorizon = glm::vec3(0.76f, 0.52f, 0.44f);
                out.sunColor = glm::vec3(1.00f, 0.66f, 0.36f);
                break;
            case RoomTheme::CourtyardSun:
                out.skyGradient = true;
                out.skyTop = glm::vec3(0.22f, 0.42f, 0.74f);
                out.skyHorizon = glm::vec3(0.82f, 0.76f, 0.60f);
                out.sunColor = glm::vec3(1.00f, 0.88f, 0.62f);
                break;
            case RoomTheme::MarshWild:
                out.skyGradient = true;
                out.skyTop = glm::vec3(0.08f, 0.14f, 0.15f);
                out.skyHorizon = glm::vec3(0.30f, 0.40f, 0.31f);
                out.sunColor = glm::vec3(0.72f, 0.86f, 0.62f);
                break;
            default:
                break;
        }
    }

    // V1.10.29：第一关（街区）黄昏氛围——压暗并偏暖的半球环境光 + 距离薄雾（远处淡、近处轻）。
    // 只动颜色与少量透明件，不加雨 / bloom / 战斗粒子；其它关卡雾密度保持 0，参数回到 GameParams。
    const bool cityDusk = mRoom.theme() == RoomTheme::CityStreet && mParams.cityAtmosphere;
    if (cityDusk) {
        out.ambientSky = cityAmbientSky();
        out.ambientGround = cityAmbientGround();
        out.fogColor = glm::vec3(0.68f, 0.55f, 0.53f);   // V1.10.32：随提亮同步，避免远处发黑
        out.fogDensity = cityFogDensity();
        out.fogStart = cityFogStart();
    } else {
        out.ambientSky = mParams.ambientSky;
        out.ambientGround = mParams.ambientGround;
        // V1.10.39：其余三关补一层轻雾，拉开纵深（密度远低于城市黄昏；--lowfx 时完全关闭）
        if (mParams.ambientFx) {
            switch (mRoom.theme()) {
                case RoomTheme::LabDark:
                    out.fogColor = glm::vec3(0.30f, 0.34f, 0.44f);
                    out.fogDensity = 0.011f;
                    out.fogStart = 6.0f;
                    break;
                case RoomTheme::CourtyardSun:
                    out.fogColor = glm::vec3(0.76f, 0.68f, 0.52f);
                    out.fogDensity = 0.0075f;
                    out.fogStart = 9.0f;
                    break;
                case RoomTheme::MarshWild:
                    out.fogColor = glm::vec3(0.26f, 0.40f, 0.32f);
                    out.fogDensity = 0.022f;
                    out.fogStart = 4.0f;
                    break;
                default:
                    break;
            }
        }
    }

    mRoom.buildRenderObjects(out.opaque, out.transparent, mElapsed, mCamera.position);

    // V1.10.29：空气里缓慢飘动的灰尘 / 纸屑（28 颗尘 + 4 片纸屑，围绕镜头轻轻漂浮）。
    // V1.10.39：同样给另外三关补环境浮尘（实验室余烬 / 庭院花粉 / 雾沼萤火），
    // 全部是“围绕镜头轻轻漂浮”的透明小方块，不进阴影、不参与碰撞，--lowfx 时整段关闭。
    if (mParams.ambientFx) {
        auto hash01 = [](int i, int salt) {
            const float v = std::sin(static_cast<float>(i) * 12.9898f + static_cast<float>(salt) * 78.233f) * 43758.5453f;
            return v - std::floor(v);
        };
        int count = cityDustCount();
        glm::vec4 moteColor(0.88f, 0.81f, 0.68f, 0.38f);
        glm::vec4 accentColor(0.90f, 0.84f, 0.70f, 0.50f);
        float size = 0.055f;
        float accentSize = 0.17f;
        float emissive = 0.35f;
        float accentEmissive = 0.55f;
        float spread = 21.0f;
        float yBase = 0.35f;
        float yRange = 3.1f;
        float riseSpeed = 0.0f;
        switch (mRoom.theme()) {
            case RoomTheme::LabDark:
                count = 28;
                moteColor = glm::vec4(0.98f, 0.60f, 0.30f, 0.32f);
                accentColor = glm::vec4(1.0f, 0.72f, 0.38f, 0.42f);
                size = 0.040f;
                accentSize = 0.075f;
                emissive = 0.85f;
                accentEmissive = 0.75f;
                riseSpeed = 0.20f;
                break;
            case RoomTheme::CourtyardSun:
                count = 30;
                moteColor = glm::vec4(1.0f, 0.94f, 0.72f, 0.30f);
                accentColor = glm::vec4(1.0f, 0.98f, 0.84f, 0.40f);
                size = 0.045f;
                accentSize = 0.080f;
                emissive = 0.45f;
                accentEmissive = 0.55f;
                riseSpeed = 0.05f;
                break;
            case RoomTheme::MarshWild:
                count = 34;
                moteColor = glm::vec4(0.56f, 1.0f, 0.62f, 0.40f);
                accentColor = glm::vec4(0.72f, 1.0f, 0.78f, 0.52f);
                size = 0.040f;
                accentSize = 0.065f;
                emissive = 1.05f;
                accentEmissive = 0.9f;
                riseSpeed = 0.10f;
                break;
            default:
                break;
        }
        const int accentCount = (mRoom.theme() == RoomTheme::CityStreet) ? 4 : 5;
        RenderObject mote;
        mote.castShadow = false;
        mote.specular = 0.0f;
        for (int i = 0; i < count; ++i) {
            const bool accent = i >= count - accentCount;   // 末尾几颗更大更亮（纸屑 / 火种 / 萤火）
            const float phase = hash01(i, 11) * 6.2831853f;
            const float driftX = std::sin(mElapsed * 0.23f + phase) * 0.85f;
            const float driftZ = std::cos(mElapsed * 0.19f + phase * 1.3f) * 0.75f;
            const float driftY = std::sin(mElapsed * 0.31f + phase * 0.7f) * 0.28f +
                                 std::fmod(mElapsed * riseSpeed + hash01(i, 13), 1.0f) * 0.5f;
            const glm::vec3 pos{mCamera.position.x + (hash01(i, 3) - 0.5f) * spread + driftX,
                                yBase + hash01(i, 5) * yRange + driftY,
                                mCamera.position.z + (hash01(i, 7) - 0.5f) * spread + driftZ};
            mote.model = boxMatrix(pos, accent ? glm::vec3(accentSize, 0.014f, accentSize * 0.65f)
                                               : glm::vec3(size));
            mote.color = accent ? accentColor : moteColor;
            mote.alpha = mote.color.a;
            mote.emissive = accent ? accentEmissive : emissive;
            out.transparent.push_back(mote);
        }
    }

    // 出生点 / 出怪点标记（透明）
    {
        RenderObject marker;
        marker.mesh = &prims::cylinder();
        marker.color = glm::vec4(0.24f, 0.62f, 0.95f, 0.30f);
        marker.alpha = 0.30f;
        marker.emissive = 0.4f;
        for (int i = 0; i < mRoom.enemySpawnCount(); ++i) {
            const glm::vec3 p = mRoom.enemySpawn(i);
            marker.model = boxMatrix(glm::vec3(p.x, 0.015f, p.z), glm::vec3(2.4f, 0.03f, 2.4f));
            out.transparent.push_back(marker);
        }
        marker.color = glm::vec4(0.35f, 0.85f, 0.55f, 0.28f);
        marker.alpha = 0.28f;
        const glm::vec3 p = mRoom.playerSpawn();
        marker.model = boxMatrix(glm::vec3(p.x, 0.015f, p.z), glm::vec3(2.0f, 0.03f, 2.0f));
        out.transparent.push_back(marker);
    }

    // V1.8 攻击范围圈（脚下）：半透明圆盘标出「只有圈内敌人才打得到」，半径随道具/属性实时变化
    {
        const float r = attackRange();
        RenderObject area;
        area.mesh = &prims::cylinder();
        area.color = glm::vec4(0.32f, 0.88f, 1.0f, 0.05f);
        area.alpha = 0.05f;
        area.emissive = 0.35f;
        area.castShadow = false;
        area.model = boxMatrix(glm::vec3(mPlayer.pos.x, 0.016f, mPlayer.pos.z),
                               glm::vec3(r * 2.0f, 0.012f, r * 2.0f));
        out.transparent.push_back(area);
    }

    // 敌人与尸体
    for (const Enemy& e : mEnemies) {
        if (e.alive) {
            // V1.10.0 出生预警：地面红色叉叉（刷出后消失），此时敌人本体不绘制
            if (e.spawnAnim < 0.0f) {
                const float progress = glm::clamp(1.0f + e.spawnAnim / spawnWarnSeconds(), 0.0f, 1.0f);
                const float pulse = 0.55f + 0.45f * std::sin(mElapsed * 18.0f);
                const float markScale = std::max(e.scale, 0.6f);
                const float len = 1.15f * markScale;
                RenderObject mark;
                mark.mesh = &prims::cube();
                mark.color = glm::vec4(1.0f, 0.16f, 0.12f, 0.32f + 0.48f * progress * pulse);
                mark.alpha = mark.color.a;
                mark.emissive = 1.2f;
                mark.castShadow = false;
                for (int bar = 0; bar < 2; ++bar) {
                    glm::mat4 mm = glm::translate(glm::mat4(1.0f), glm::vec3(e.pos.x, 0.035f, e.pos.z));
                    mm = glm::rotate(mm, glm::radians(bar == 0 ? 45.0f : -45.0f), glm::vec3(0.0f, 1.0f, 0.0f));
                    mm = glm::scale(mm, glm::vec3(len, 0.02f, 0.15f * markScale));
                    mark.model = mm;
                    out.transparent.push_back(mark);
                }
                continue;
            }
            // V1.10.11：冲撞前摇预警——脚下光圈 + 前方危险走廊，越接近起冲越亮
            if (e.charger && e.slamWind > 0.0f) {
                const float prog = 1.0f - e.slamWind / glm::max(e.slamWindMax, 0.01f);
                const float pulse = 0.65f + 0.35f * std::sin(mElapsed * 22.0f);
                RenderObject zone;
                zone.mesh = &prims::cylinder();
                zone.color = glm::vec4(1.0f, 0.30f, 0.14f, 0.18f + 0.14f * prog);
                zone.alpha = zone.color.a;
                zone.emissive = 1.0f;
                zone.castShadow = false;
                const float r = 2.2f + 1.2f * prog;
                zone.model =
                    boxMatrix(glm::vec3(e.pos.x, 0.26f, e.pos.z), glm::vec3(r * 2.0f, 0.02f, r * 2.0f));
                out.transparent.push_back(zone);

                RenderObject lane;
                lane.mesh = &prims::cube();
                lane.color = glm::vec4(1.0f, 0.42f, 0.12f, 0.16f + 0.22f * prog * pulse);
                lane.alpha = lane.color.a;
                lane.emissive = 1.1f;
                lane.castShadow = false;
                const float len = 9.0f;
                glm::mat4 lm = glm::translate(glm::mat4(1.0f),
                                              e.pos + e.slamDir * (len * 0.5f) + glm::vec3(0.0f, 0.26f, 0.0f));
                lm = glm::rotate(lm, std::atan2(e.slamDir.x, e.slamDir.z), glm::vec3(0.0f, 1.0f, 0.0f));
                lm = glm::scale(lm, glm::vec3(2.6f, 0.02f, len));
                lane.model = lm;
                out.transparent.push_back(lane);

                // 前摇边缘：BOSS 脚下亮环（一眼看出“它要冲了”）
                RenderObject ring;
                ring.mesh = &prims::torus();
                ring.color = glm::vec4(1.0f, 0.52f, 0.16f, 0.55f + 0.30f * prog * pulse);
                ring.alpha = ring.color.a;
                ring.emissive = 1.4f;
                ring.castShadow = false;
                ring.model = boxMatrix(glm::vec3(e.pos.x, 0.27f, e.pos.z), glm::vec3(r * 2.0f, 1.6f, r * 2.0f));
                out.transparent.push_back(ring);
            }
            const float windupT = (e.state == Enemy::State::Windup)
                                      ? glm::clamp(e.stateTime / glm::max(mParams.enemyWindup, 0.01f), 0.0f, 1.0f)
                                      : 0.0f;
            // V1.10.12：按敌人类型 + 关卡主题拼装低多边形模型。
            // V1.10.13：优先用资产库的第三方 CC0 敌人模型（docs/ASSETS.md），
            // 缺失时回退到引擎内拼装；受击闪白 / 前摇变红两套染色对两种来源一致。
            const int typeIdx = static_cast<int>(e.type);
            // V1.10.16：六类统一「导入模型优先」——突袭体现在是下载的 Quaternius 僵尸（自带贴图），
            // 资产缺失时自动回退到 V1.10.15 的引擎复刻（src/game/EnemyModel.cpp::buildGrunt）。
            // V1.10.22：精英按关卡换本体（第一/二关 Mech、第三/四关 Giant），
            // 走同一条导入 / 缩放 / 装饰叠加路径，区别只在资产槽与装饰件的贴合坐标。
            const int artIdx = enemyArtIndex(typeIdx, currentLevel().theme);
            const Mesh* importedMesh = mAssets ? mAssets->enemyMesh(artIdx) : nullptr;
            const ModelData* importedData = importedMesh ? mAssets->enemyModel(artIdx) : nullptr;
            const EnemyPalette pal = enemyPalette(e.type, currentLevel().theme);
            const glm::mat4 rot =
                glm::rotate(glm::mat4(1.0f), glm::radians(e.yawDeg), glm::vec3(0.0f, 1.0f, 0.0f));
            const glm::vec3 renderPos = e.pos + glm::vec3(0.0f, enemySpawnYOffset(e), 0.0f);
            if (importedMesh != nullptr && importedData != nullptr) {
                const EnemyAssetDef& def = enemyAssetDefFor(typeIdx, currentLevel().theme);
                const glm::vec3 msize = importedData->size();
                const float targetH = def.height * e.scale * (0.35f + 0.65f * e.spawnAnim);
                const float ms = targetH / std::max(msize.y, 1.0e-3f);
                const glm::vec3 mc = (importedData->boundsMin + importedData->boundsMax) * 0.5f;
                const Texture* importedTex = mAssets->enemyTexture(artIdx);
                // V1.10.14：有调色板贴图时颜色以贴图为准（基色接近白），只混 12% 关卡强调色；
                // 贴图缺失时退回按关卡调色板平涂。
                glm::vec3 bodyColor = importedTex != nullptr
                                          ? glm::mix(glm::vec3(1.0f), glm::vec3(pal.accent), 0.12f)
                                          : glm::mix(glm::vec3(pal.armor), glm::vec3(pal.accent), 0.12f);
                // V1.10.22：精英本体保持素材原貌（贴图不再整体染色），关卡主题色只由装饰件承担，
                // 与「小面积强调」的要求一致；受击闪白 / 前摇变红仍对本体与装饰件一致生效。
                bodyColor = glm::mix(bodyColor, glm::vec3(0.98f, 0.20f, 0.12f), windupT * 0.8f);
                if (e.hitFlash > 0.0f) bodyColor = glm::mix(bodyColor, glm::vec3(1.0f), 0.65f);

                RenderObject body;
                body.mesh = importedMesh;
                body.albedo = importedTex;
                body.color = glm::vec4(bodyColor, 1.0f);
                body.specular = 0.08f;
                body.castShadow = true;
                glm::mat4 m = glm::translate(glm::mat4(1.0f), renderPos);
                m = m * rot;
                if (def.yawDeg != 0.0f) m = glm::rotate(m, glm::radians(def.yawDeg), glm::vec3(0.0f, 1.0f, 0.0f));
                m = glm::scale(m, glm::vec3(ms));
                m = glm::translate(m, glm::vec3(-mc.x, -importedData->boundsMin.y, -mc.z));
                body.model = m;
                // V1.10.42：分段变形参数（走 / 攻击 / 受击）；--lowfx 关闭后回到纯静态模型
                if (mParams.enemyAnim) {
                    body.anim = enemyAnimParams(e);
                    body.animSeg = glm::vec4(importedData->boundsMin.y, msize.y, 0.52f, 0.0f);
                }
                out.opaque.push_back(body);

                // V1.10.36：精英 / 首领的引擎低模装饰件按要求整体删除——只渲染导入模型本体，
                // 受击闪白 / 前摇变红只作用在本体颜色上（视觉其余部分不变）。
            } else {
                const EnemyModel& model = enemyModelTemplate(e.type, currentLevel().theme);
                const float scale = e.scale * (0.35f + 0.65f * e.spawnAnim);

                for (int pi = 0; pi < model.count; ++pi) {
                    const EnemyModelPart& part = model.parts[pi];
                    glm::vec3 partColor = part.color;
                    partColor = glm::mix(partColor, glm::vec3(0.98f, 0.20f, 0.12f), windupT * 0.8f);
                    if (e.hitFlash > 0.0f) partColor = glm::mix(partColor, glm::vec3(1.0f), 0.65f);

                    RenderObject piece;
                    piece.mesh = &enemyPartMesh(part.mesh);
                    piece.color = glm::vec4(partColor, 1.0f);
                    piece.emissive = part.emissive;
                    piece.specular = 0.08f;   // 敌人用哑光装甲：避免高光把配色洗白
                    // 只让体积较大的装甲件投影，护目镜 / 发光件 / 刀刃不进阴影 pass（软渲省一半以上开销）
                    const float volume = part.size.x * part.size.y * part.size.z;
                    piece.castShadow = (part.emissive <= 0.0f && volume >= 0.02f);
                    glm::mat4 m = glm::translate(glm::mat4(1.0f), renderPos);
                    m = m * rot;
                    m = glm::scale(m, glm::vec3(scale));
                    m = glm::translate(m, part.center);
                    if (part.yawDeg != 0.0f) {
                        m = glm::rotate(m, glm::radians(part.yawDeg), glm::vec3(0.0f, 1.0f, 0.0f));
                    }
                    m = glm::scale(m, part.size);
                    piece.model = m;
                    out.opaque.push_back(piece);
                }
            }

            // 第一关悬浮自爆体：透明发光环抬离街面，避免模型薄片光圈被地面深度遮挡。
            if (e.type == EnemyType::Bomber && currentLevel().theme == LevelTheme::City) {
                const float pulse = 0.90f + 0.10f * std::sin(mElapsed * 5.0f + static_cast<float>(e.uid));
                RenderObject halo;
                halo.mesh = &prims::torus();
                halo.color = glm::vec4(0.95f, 0.24f, 0.78f, 0.68f * pulse);
                halo.alpha = halo.color.a;
                halo.emissive = 1.65f;
                halo.castShadow = false;
                const float radius = 0.56f * pulse;
                halo.model = boxMatrix(renderPos + glm::vec3(0.0f, 0.12f, 0.0f),
                                       glm::vec3(radius * 2.0f, 0.40f, radius * 2.0f));
                out.transparent.push_back(halo);

                RenderObject glow;
                glow.mesh = &prims::cylinder();
                glow.color = glm::vec4(1.0f, 0.62f, 0.94f, 0.28f * pulse);
                glow.alpha = glow.color.a;
                glow.emissive = 1.40f;
                glow.castShadow = false;
                glow.model = boxMatrix(renderPos + glm::vec3(0.0f, 0.095f, 0.0f),
                                       glm::vec3(0.38f, 0.018f, 0.38f));
                out.transparent.push_back(glow);
            }

            if (windupT > 0.0f) {
                RenderObject ring;
                ring.mesh = &prims::cylinder();
                ring.color = glm::vec4(1.0f, 0.34f, 0.16f, 0.16f + 0.42f * windupT);
                ring.alpha = 0.16f + 0.42f * windupT;
                ring.emissive = 0.6f;
                const float radius = (1.4f + 2.2f * windupT) * std::max(e.scale, 0.8f);
                ring.model = boxMatrix(glm::vec3(e.pos.x, 0.02f, e.pos.z), glm::vec3(radius, 0.024f, radius));
                out.transparent.push_back(ring);
            }

            // V1.7 弹幕蓄力警示：精英橙环 / Boss 瞄准橙环、环形弹幕紫环（半径按形态区分，可读）
            if (e.volleyCharge > 0.0f && e.volleyChargeMax > 0.0f) {
                const float t = glm::clamp(1.0f - e.volleyCharge / e.volleyChargeMax, 0.0f, 1.0f);
                const bool bossCharge = (e.type == EnemyType::Boss);
                const bool ringPattern = bossCharge && ((e.volleyPattern % 3) == 2);
                RenderObject warn;
                warn.mesh = &prims::cylinder();
                const glm::vec3 col = ringPattern ? glm::vec3(0.78f, 0.46f, 1.0f) : glm::vec3(1.0f, 0.56f, 0.24f);
                warn.color = glm::vec4(col, 0.14f + 0.34f * t);
                warn.alpha = 0.14f + 0.34f * t;
                warn.emissive = 0.9f;
                const float radius =
                    (ringPattern ? 6.2f : 2.4f) * std::max(e.scale, 0.8f) * (0.72f + 0.28f * t);
                warn.model = boxMatrix(glm::vec3(e.pos.x, 0.02f, e.pos.z), glm::vec3(radius, 0.026f, radius));
                out.transparent.push_back(warn);

                // V1.10.5：狙击体蓄力时在脚下朝玩家画一条「瞄准地线」（外发光 + 亮芯，随蓄力变亮）。
                // 地线贴地绘制而不是从胸口拉一条束：从第一人称看，指向镜头的光束会被透视压成一个点，
                // 贴地光带则始终贯穿画面、14m 外也能一眼读出「这只黄色怪正在瞄我」。
                if (e.type == EnemyType::Shooter) {
                    const glm::vec3 a(e.pos.x, 0.035f, e.pos.z);
                    const glm::vec3 b(mPlayer.pos.x, 0.035f, mPlayer.pos.z);
                    const float pulse = 0.72f + 0.28f * std::sin(mElapsed * 26.0f);

                    RenderObject lineGlow;
                    lineGlow.mesh = &prims::cube();
                    lineGlow.color = glm::vec4(1.0f, 0.72f, 0.22f, (0.10f + 0.18f * t) * pulse);
                    lineGlow.alpha = lineGlow.color.a;
                    lineGlow.emissive = 1.2f;
                    lineGlow.castShadow = false;
                    lineGlow.model = segmentMatrix(a, b, 0.14f);
                    out.transparent.push_back(lineGlow);

                    RenderObject lineCore;
                    lineCore.mesh = &prims::cube();
                    lineCore.color = glm::vec4(1.0f, 0.92f, 0.62f, (0.34f + 0.44f * t) * pulse);
                    lineCore.alpha = lineCore.color.a;
                    lineCore.emissive = 1.6f;
                    lineCore.castShadow = false;
                    lineCore.model = segmentMatrix(a, b, 0.04f);
                    out.transparent.push_back(lineCore);
                }
            }
        } else {
            // V1.10.15：尸体统一成一个盒体（按体型分档），不再复用原模型；
            // 存留 4 s，最后 0.8 s 收缩并下沉，随后由 trimCorpses() 移除。
            // V1.10.28：盒体改成小号木箱——木色箱体 + 亮色顶板 + 两条深色横板（共 4 件），
            // 体量比旧盒体小一圈、明显更矮，倒地后不挡视线；存留 / 收缩下沉 / 同屏上限都不变。
            const float age = mElapsed - e.deathTime;
            const float fade = glm::clamp((corpseLifetime() - age) / 0.8f, 0.0f, 1.0f);
            if (age < corpseLifetime()) {
                const glm::vec3 size = corpseBoxSize(e.scale) * (0.62f + 0.38f * fade);
                const glm::vec3 center = e.pos + glm::vec3(0.0f, size.y * 0.5f - 0.16f * (1.0f - fade), 0.0f);
                glm::mat4 base = glm::translate(glm::mat4(1.0f), center);
                base = base * glm::rotate(glm::mat4(1.0f), glm::radians(e.yawDeg), glm::vec3(0.0f, 1.0f, 0.0f));
                auto pushCrate = [&](const glm::vec3& offset, const glm::vec3& dim, const glm::vec4& color,
                                     float specular) {
                    RenderObject piece;
                    piece.mesh = &prims::cube();
                    piece.color = color;
                    piece.specular = specular;
                    piece.castShadow = false;
                    piece.model =
                        base * glm::translate(glm::mat4(1.0f), offset) * glm::scale(glm::mat4(1.0f), dim);
                    out.opaque.push_back(piece);
                };
                const glm::vec4 wood{0.44f, 0.30f, 0.17f, 1.0f};       // 箱体木色
                const glm::vec4 woodTop{0.60f, 0.44f, 0.25f, 1.0f};    // 顶板亮一档（木纹高光面）
                const glm::vec4 woodBand{0.26f, 0.17f, 0.10f, 1.0f};   // 深色横板（箱箍）
                pushCrate(glm::vec3(0.0f), size, wood, 0.10f);
                const float plank = std::max(size.y * 0.26f, 0.015f);
                pushCrate(glm::vec3(0.0f, size.y * 0.5f + plank * 0.30f, 0.0f),
                          glm::vec3(size.x * 1.04f, plank * 0.7f, size.z * 1.04f), woodTop, 0.18f);
                const float band = std::max(size.y * 0.16f, 0.010f);
                for (int b = -1; b <= 1; b += 2) {
                    pushCrate(glm::vec3(0.0f, size.y * 0.30f * static_cast<float>(b), 0.0f),
                              glm::vec3(size.x * 1.03f, band, size.z * 1.03f), woodBand, 0.08f);
                }
            }
        }
    }

    // 经验 / 货币拾取物：发光小方块 + 细光柱（最后 blinkTime 闪烁）
    {
        const EconomyTuning& tune = economyTuning();
        for (const Pickup& p : mPickups) {
            if (!p.alive) continue;
            const float remaining = tune.lifetime - p.age;
            float alpha = 1.0f;
            if (remaining <= tune.blinkTime) {
                alpha = 0.30f + 0.70f * (0.5f + 0.5f * std::sin(p.age * 24.0f));
            }
            const float bobY = p.pos.y + 0.10f * std::sin(p.bob);
            // 已被吸附：球体更亮更大 + 朝玩家方向拖尾，明确“正在被拉过去”
            const float pull = p.attracted ? glm::clamp(p.attractTime / 0.30f, 0.0f, 1.0f) : 0.0f;
            const float orbSize = 0.20f + 0.06f * pull;

            RenderObject orb;
            orb.mesh = &prims::cube();
            orb.color = glm::vec4(0.35f + 0.25f * pull, 0.95f, 0.72f, alpha);
            orb.alpha = alpha;
            orb.emissive = 1.3f + 0.9f * pull;
            orb.castShadow = false;
            orb.model = boxMatrix(glm::vec3(p.pos.x, bobY, p.pos.z), glm::vec3(orbSize));
            out.transparent.push_back(orb);

            if (p.attracted) {
                glm::vec3 toPlayer = mPlayer.pos - p.pos;
                toPlayer.y = 0.0f;
                const float len = glm::length(toPlayer);
                if (len > 1.0e-3f) {
                    const glm::vec3 dir = toPlayer / len;   // 拖尾朝玩家反方向飘
                    for (int i = 1; i <= 3; ++i) {
                        const float t = static_cast<float>(i) * 0.22f * pull;
                        RenderObject trail;
                        trail.mesh = &prims::cube();
                        const float fade = 0.45f / static_cast<float>(i);
                        trail.color = glm::vec4(0.35f, 0.95f, 0.72f, fade * alpha);
                        trail.alpha = fade * alpha;
                        trail.emissive = 1.1f;
                        trail.castShadow = false;
                        trail.model = boxMatrix(p.pos - dir * t + glm::vec3(0.0f, 0.10f, 0.0f),
                                                glm::vec3(orbSize * (1.0f - 0.22f * static_cast<float>(i))));
                        out.transparent.push_back(trail);
                    }
                }
            }

            RenderObject pillar;
            pillar.mesh = &prims::cube();
            pillar.color = glm::vec4(0.30f, 0.85f, 0.65f, 0.10f * alpha);
            pillar.alpha = 0.10f * alpha;
            pillar.emissive = 0.8f;
            pillar.castShadow = false;
            pillar.model = boxMatrix(glm::vec3(p.pos.x, 0.45f, p.pos.z), glm::vec3(0.055f, 0.9f, 0.055f));
            out.transparent.push_back(pillar);
        }
    }

    // —— 第一人称手持武器（V1.9.0）——
    // 优先用资产库加载的 OBJ 模型；模型缺失时回退到程序化灰盒（不崩、不空手）。
    // 统一进 SceneView::viewmodel 独立队列，Pipeline 清深度后单独画一遍，永不被场景遮挡。
    if (includeViewmodel) {
        const WeaponSlot& slot = mWeapons.slots[mWeapons.selected];
        const WeaponId wid = slot.occupied() ? static_cast<WeaponId>(slot.weaponId) : WeaponId::Rifle;
        const WeaponDef def = weaponDef(wid, mParams);
        const ViewmodelPose pose = viewmodelPoseAt(mWeapons.selected);
        const glm::vec3 fwd = pose.fwd;
        const glm::vec3 right = pose.right;
        const glm::vec3 up = pose.up;
        const glm::vec3 base = pose.base;

        glm::mat4 basis(1.0f);
        basis[0] = glm::vec4(right, 0.0f);
        basis[1] = glm::vec4(up, 0.0f);
        basis[2] = glm::vec4(fwd, 0.0f);

        auto pushBox = [&](const glm::vec3& pos, const glm::vec3& size, const glm::vec4& color, float specular,
                           bool transparent, float emissive) {
            (void)transparent;   // 手持队列统一排序，透明件靠 alpha 混合
            RenderObject obj;
            obj.mesh = &prims::cube();
            obj.color = color;
            obj.alpha = color.a;
            obj.emissive = emissive;
            obj.specular = specular;
            obj.castShadow = false;
            glm::mat4 m = glm::translate(glm::mat4(1.0f), pos);
            m = m * basis;
            m = glm::scale(m, size);
            obj.model = m;
            out.viewmodel.push_back(obj);
        };

        // V1.10.7：枪口火光用「圆球 + 低自发光」而不是方块——
        // 手持队列是关混合的不透明绘制，方块会变成实心色块、emissive 一高就被压成白方块。
        auto pushGlow = [&](const glm::vec3& pos, float diameter, const glm::vec4& color, float emissive) {
            RenderObject glow;
            glow.mesh = &prims::sphere();
            glow.color = color;
            glow.alpha = color.a;
            glow.emissive = emissive;
            glow.specular = 0.0f;
            glow.castShadow = false;
            glm::mat4 m = glm::translate(glm::mat4(1.0f), pos);
            m = m * basis;
            m = glm::scale(m, glm::vec3(diameter));
            glow.model = m;
            out.viewmodel.push_back(glow);
        };

        if (pose.useModel) {
            RenderObject gun;
            gun.mesh = mAssets ? mAssets->weaponMesh(static_cast<int>(wid)) : nullptr;
            gun.color = glm::vec4(pose.tint, 1.0f);
            gun.specular = def.kind == WeaponKind::Melee ? 0.85f : 0.55f;
            gun.castShadow = false;
            gun.emissive = def.kind == WeaponKind::Beam ? 0.35f
                           : (def.kind == WeaponKind::Melee ? 0.12f
                                                            : (wid == WeaponId::Tesla ? 0.15f : 0.0f));
            gun.model = pose.transform;
            // V1.10.39：8 把武器共用一张 1024² PBR 图集（albedo/normal/spec/emissive）。
            // 只改材质，不动摆位 / 枪口 / 弹道：model 仍来自 viewmodelPoseAt()。
            if (mAssets && mAssets->weaponAtlasReady()) {
                gun.albedo = mAssets->weaponAtlasAlbedo();
                gun.normalMap = mAssets->weaponAtlasNormal();
                gun.specMap = mAssets->weaponAtlasSpec();
                gun.emissiveMap = mAssets->weaponAtlasEmissive();
                gun.pbr = true;
                gun.roughness = 1.0f;
                gun.metallic = def.kind == WeaponKind::Melee ? 1.0f : 0.62f;
                gun.normalStrength = def.kind == WeaponKind::Melee ? 0.55f : 0.85f;
            }
            out.viewmodel.push_back(gun);

            // V1.10.2：近战恢复 V1.9.0 前灰盒的手部块 + 3 道挥砍残影，
            // 位置/角度/衰减公式与旧实现一致，只是刀身换成现在的模型。
            if (def.kind == WeaponKind::Melee) {
                pushBox(pose.base, glm::vec3(0.05f, 0.06f, 0.18f), glm::vec4(0.17f, 0.15f, 0.13f, 1.0f), 0.2f,
                        false, 0.0f);
                if (pose.swing > 0.0f) {
                    const float len = std::max(pose.displayLength, 0.05f);
                    glm::mat4 rb(1.0f);
                    rb[0] = glm::vec4(pose.right, 0.0f);
                    rb[1] = glm::vec4(pose.up, 0.0f);
                    rb[2] = glm::vec4(pose.fwd, 0.0f);
                    for (int k = 0; k < 3; ++k) {
                        const float a = pose.swingYawDeg + 18.0f * static_cast<float>(k + 1);
                        const float fade = (1.0f - pose.swing) * (0.28f - 0.06f * static_cast<float>(k));
                        RenderObject trail;
                        trail.mesh = &prims::cube();
                        trail.color = glm::vec4(0.80f, 0.92f, 1.0f, fade);
                        trail.alpha = fade;
                        trail.emissive = 0.9f;
                        trail.castShadow = false;
                        glm::mat4 tm = glm::translate(glm::mat4(1.0f), pose.base);
                        tm = tm * rb;
                        tm = glm::rotate(tm, glm::radians(a), glm::vec3(0.0f, 1.0f, 0.0f));
                        tm = glm::translate(tm, glm::vec3(0.0f, 0.0f, 0.56f * len));
                        tm = glm::scale(tm, glm::vec3(0.024f * len, 0.15f * len, 0.96f * len));
                        trail.model = tm;
                        out.viewmodel.push_back(trail);
                    }
                }
            }
        } else {
        const float kick = pose.kick;
        switch (wid) {
            case WeaponId::Rifle:
                pushBox(base, glm::vec3(0.075f, 0.09f, 0.50f), glm::vec4(0.20f, 0.21f, 0.24f, 1.0f), 0.5f, false,
                        0.0f);
                pushBox(base + up * 0.06f - fwd * 0.05f, glm::vec3(0.05f, 0.045f, 0.36f),
                        glm::vec4(0.33f, 0.34f, 0.37f, 1.0f), 0.7f, false, 0.0f);
                if (slot.muzzleTimer > 0.0f) {
                    pushGlow(base + fwd * 0.34f, 0.072f, glm::vec4(1.0f, 0.76f, 0.34f, 1.0f), 0.55f);
                }
                break;
            case WeaponId::Pistol:
                pushBox(base + up * 0.02f, glm::vec3(0.055f, 0.075f, 0.22f),
                        glm::vec4(0.26f, 0.26f, 0.29f, 1.0f), 0.6f, false, 0.0f);
                pushBox(base - up * 0.07f, glm::vec3(0.045f, 0.10f, 0.06f), glm::vec4(0.18f, 0.18f, 0.20f, 1.0f),
                        0.3f, false, 0.0f);
                if (slot.muzzleTimer > 0.0f) {
                    pushGlow(base + fwd * 0.16f, 0.06f, glm::vec4(1.0f, 0.84f, 0.44f, 1.0f), 0.5f);
                }
                break;
            case WeaponId::Shotgun:
                pushBox(base, glm::vec3(0.11f, 0.10f, 0.52f), glm::vec4(0.30f, 0.22f, 0.17f, 1.0f), 0.4f, false,
                        0.0f);
                pushBox(base + fwd * 0.12f - up * 0.02f, glm::vec3(0.075f, 0.055f, 0.30f),
                        glm::vec4(0.20f, 0.15f, 0.12f, 1.0f), 0.5f, false, 0.0f);
                if (slot.muzzleTimer > 0.0f) {
                    pushGlow(base + fwd * 0.38f, 0.14f, glm::vec4(1.0f, 0.68f, 0.32f, 1.0f), 0.6f);
                }
                break;
            case WeaponId::Laser:
                pushBox(base + up * 0.03f, glm::vec3(0.055f, 0.075f, 0.62f),
                        glm::vec4(0.22f, 0.30f, 0.42f, 1.0f), 0.5f, false, 0.0f);
                pushBox(base + fwd * 0.33f + up * 0.03f, glm::vec3(0.05f, 0.05f, 0.14f),
                        glm::vec4(0.35f, 0.92f, 1.0f, 1.0f), 0.2f, false, 1.2f);
                break;
            case WeaponId::Blade: {
                const float swing = glm::clamp(slot.swingTimer / 0.22f, 0.0f, 1.0f);
                const float sweep = 1.0f - swing;
                const glm::vec3 hand = mCamera.position + fwd * 0.45f + right * (0.18f - 0.12f * sweep) -
                                       up * (0.19f + 0.10f * pose.raise);
                pushBox(hand, glm::vec3(0.05f, 0.06f, 0.18f), glm::vec4(0.17f, 0.15f, 0.13f, 1.0f), 0.2f, false,
                        0.0f);
                const float yawRad = glm::radians(52.0f - 104.0f * sweep);
                RenderObject blade;
                blade.mesh = &prims::cube();
                blade.color = glm::vec4(0.68f, 0.74f, 0.82f, 1.0f);
                blade.specular = 0.9f;
                blade.emissive = 0.12f;
                blade.castShadow = false;
                glm::mat4 bm = glm::translate(glm::mat4(1.0f), hand);
                bm = bm * basis;
                bm = glm::rotate(bm, yawRad, glm::vec3(0.0f, 1.0f, 0.0f));
                bm = glm::translate(bm, glm::vec3(0.0f, 0.0f, 0.28f));
                bm = glm::scale(bm, glm::vec3(0.022f, 0.085f, 0.50f));
                blade.model = bm;
                out.viewmodel.push_back(blade);

                if (swing > 0.0f) {
                    for (int k = 0; k < 3; ++k) {
                        const float a = yawRad + glm::radians(18.0f * static_cast<float>(k + 1));
                        RenderObject trail;
                        trail.mesh = &prims::cube();
                        const float fade = (1.0f - swing) * (0.28f - 0.06f * static_cast<float>(k));
                        trail.color = glm::vec4(0.80f, 0.92f, 1.0f, fade);
                        trail.alpha = fade;
                        trail.emissive = 0.9f;
                        trail.castShadow = false;
                        glm::mat4 tm = glm::translate(glm::mat4(1.0f), hand);
                        tm = tm * basis;
                        tm = glm::rotate(tm, a, glm::vec3(0.0f, 1.0f, 0.0f));
                        tm = glm::translate(tm, glm::vec3(0.0f, 0.0f, 0.28f));
                        tm = glm::scale(tm, glm::vec3(0.012f, 0.075f, 0.48f));
                        trail.model = tm;
                        out.viewmodel.push_back(trail);
                    }
                }
                break;
            }
            case WeaponId::Tesla:
                pushBox(base, glm::vec3(0.06f, 0.07f, 0.40f), glm::vec4(0.20f, 0.24f, 0.34f, 1.0f), 0.5f, false,
                        0.0f);
                for (int k = 0; k < 3; ++k) {
                    pushBox(base + fwd * (0.10f + 0.07f * static_cast<float>(k)),
                            glm::vec3(0.10f, 0.10f, 0.02f), glm::vec4(0.55f, 0.85f, 1.0f, 0.75f), 0.0f, true, 1.0f);
                }
                break;
            case WeaponId::Grenade:
                pushBox(base - up * 0.02f, glm::vec3(0.15f, 0.17f, 0.46f),
                        glm::vec4(0.21f, 0.27f, 0.23f, 1.0f), 0.35f, false, 0.0f);
                pushBox(base + fwd * 0.26f, glm::vec3(0.12f, 0.13f, 0.20f),
                        glm::vec4(0.34f, 0.38f, 0.33f, 1.0f), 0.5f, false, 0.0f);
                if (slot.muzzleTimer > 0.0f) {
                    pushGlow(base + fwd * 0.46f, 0.16f, glm::vec4(1.0f, 0.64f, 0.26f, 1.0f), 0.6f);
                }
                break;
            case WeaponId::Drone: {
                // 无人机悬浮在右前方，机体随开火轻微后坐
                const glm::vec3 pos = base + right * 0.10f + up * 0.12f + fwd * (0.10f - 0.07f * kick);
                pushBox(pos, glm::vec3(0.14f, 0.09f, 0.14f), glm::vec4(0.28f, 0.34f, 0.30f, 1.0f), 0.6f, false,
                        0.0f);
                pushBox(pos + fwd * 0.09f, glm::vec3(0.06f, 0.05f, 0.06f),
                        glm::vec4(0.62f, 1.0f, 0.78f, 1.0f), 0.2f, false, 1.2f);
                break;
            }
            case WeaponId::Count:
                break;
        }
        }

        // 用加载模型时：统一在模型枪口位置补一层火光（回退分支各自有火光）
        // V1.10.39：枪口火光改为三层——内核小球 + 外圈柔光 + 三向星芒，开火瞬间更“有火气”。
        // 颜色保持暖色、自发光 ≤0.75（--shot-fire 断言：不得出现会被压成纯白的高自发光暖色块）。
        if (pose.useModel && slot.muzzleTimer > 0.0f) {
            const float flick = 0.85f + 0.15f * std::sin(mElapsed * 55.0f);
            pushGlow(pose.muzzle, 0.10f, glm::vec4(1.0f, 0.80f, 0.42f, 1.0f), 0.60f);
            pushGlow(pose.muzzle + fwd * 0.015f, 0.215f * flick, glm::vec4(1.0f, 0.60f, 0.26f, 1.0f), 0.30f);
            auto pushSpike = [&](float rollDeg, float len) {
                RenderObject spike;
                spike.mesh = &prims::cube();
                spike.color = glm::vec4(1.0f, 0.74f, 0.36f, 1.0f);
                spike.alpha = 1.0f;
                spike.emissive = 0.66f;
                spike.specular = 0.0f;
                spike.castShadow = false;
                glm::mat4 m = glm::translate(glm::mat4(1.0f), pose.muzzle + fwd * 0.02f);
                m = m * basis;
                m = glm::rotate(m, glm::radians(rollDeg), glm::vec3(0.0f, 0.0f, 1.0f));
                m = glm::scale(m, glm::vec3(0.009f, len * flick, 0.009f));
                spike.model = m;
                out.viewmodel.push_back(spike);
            };
            pushSpike(90.0f, 0.20f);
            pushSpike(210.0f, 0.15f);
            pushSpike(330.0f, 0.15f);
        }

        // —— 三阶视觉分层（GDD v0.9 §3）——
        {
            const int vtier = glm::clamp(slot.tier, 0, kMaxTier - 1);
            if (vtier >= 1) {
                // T2：发光条纹 + 枪口变大 20%
                const float flick = 0.55f + 0.45f * std::sin(mElapsed * 9.0f);
                const glm::vec4 strip(0.55f, 0.92f, 1.0f, 0.50f + 0.30f * flick);
                pushBox(base + right * 0.045f + fwd * 0.02f - up * 0.01f, glm::vec3(0.006f, 0.014f, 0.26f),
                        strip, 0.0f, true, 1.1f);
                pushBox(base - right * 0.045f + fwd * 0.02f - up * 0.01f, glm::vec3(0.006f, 0.014f, 0.26f),
                        strip, 0.0f, true, 1.1f);
                if (slot.muzzleTimer > 0.0f) {
                    pushGlow(base + fwd * 0.36f, 0.11f, glm::vec4(1.0f, 0.78f, 0.40f, 1.0f), 0.6f);
                }
            }
            if (vtier >= 2) {
                // T3：金色描边 + 持续能量粒子
                const glm::vec4 gold(1.0f, 0.82f, 0.32f, 0.85f);
                pushBox(base + up * 0.050f, glm::vec3(0.052f, 0.006f, 0.50f), gold, 0.0f, true, 1.2f);
                pushBox(base - up * 0.050f, glm::vec3(0.052f, 0.006f, 0.50f), gold, 0.0f, true, 1.2f);
                for (int k = 0; k < 3; ++k) {
                    const float phase = mElapsed * 2.4f + static_cast<float>(k) * 1.7f;
                    const float off = 0.06f * std::sin(phase * 3.1f);
                    const float along = 0.10f + 0.22f * static_cast<float>(k);
                    pushBox(base + fwd * along + up * (0.04f + off) + right * off,
                            glm::vec3(0.014f, 0.014f, 0.014f), glm::vec4(1.0f, 0.88f, 0.45f, 0.75f), 0.0f, true, 1.5f);
                }
            }
            if (vtier >= 3) {
                // V1.10.4 T4（传说）：红色描边 + 外圈能量粒子，和品质色一致
                const glm::vec3 qc = qualityColor(4);
                const glm::vec4 red(qc.r, qc.g, qc.b, 0.9f);
                pushBox(base + up * 0.064f, glm::vec3(0.056f, 0.006f, 0.54f), red, 0.0f, true, 1.4f);
                pushBox(base - up * 0.064f, glm::vec3(0.056f, 0.006f, 0.54f), red, 0.0f, true, 1.4f);
                for (int k = 0; k < 4; ++k) {
                    const float phase = mElapsed * 3.1f + static_cast<float>(k) * 1.3f;
                    const float off = 0.075f * std::sin(phase * 2.7f);
                    const float along = 0.06f + 0.20f * static_cast<float>(k);
                    pushBox(base + fwd * along + up * (0.075f + off) + right * off,
                            glm::vec3(0.012f, 0.012f, 0.012f), glm::vec4(qc, 0.8f), 0.0f, true, 1.8f);
                }
            }
        }
    }

    // —— 未使用武器：弧线悬浮在屏幕前方（V1.10.0，参考图的多武器陈列）——
    if (includeViewmodel) {
        int unused[kMaxSlots] = {0};
        int unusedCount = 0;
        for (int i = 0; i < kMaxSlots; ++i) {
            if (i == mWeapons.selected) continue;
            if (!mWeapons.slots[i].occupied()) continue;
            unused[unusedCount++] = i;
        }
        for (int k = 0; k < unusedCount; ++k) {
            const int slotIndex = unused[k];
            const WeaponSlot& s = mWeapons.slots[slotIndex];
            const WeaponId swid = static_cast<WeaponId>(s.weaponId);
            const Mesh* mesh = mAssets ? mAssets->weaponMesh(static_cast<int>(swid)) : nullptr;
            if (!mesh) continue;   // 没模型就不展示（不拿灰盒凑数，也不崩）
            const WeaponAssetDef& sadef = weaponAssetDef(static_cast<int>(swid));
            // V1.10.1：与开火枪口共用同一份摆位，弹道才能和画面里的枪严丝合缝
            const ShowcasePose sp = showcasePoseForSlot(slotIndex);
            if (!sp.visible) continue;
            RenderObject show;
            show.mesh = mesh;
            show.color = glm::vec4(sadef.tint, 1.0f);
            show.specular = 0.55f;
            show.emissive = (swid == WeaponId::Laser) ? 0.30f : (swid == WeaponId::Tesla ? 0.15f : 0.0f);
            show.castShadow = false;
            show.model = sp.transform;
            // V1.10.39：悬浮陈列与手持共用同一套 PBR 图集
            if (mAssets && mAssets->weaponAtlasReady()) {
                show.albedo = mAssets->weaponAtlasAlbedo();
                show.normalMap = mAssets->weaponAtlasNormal();
                show.specMap = mAssets->weaponAtlasSpec();
                show.emissiveMap = mAssets->weaponAtlasEmissive();
                show.pbr = true;
                show.roughness = 1.0f;
                show.metallic = 0.62f;
                show.normalStrength = 0.85f;
            }
            out.viewmodel.push_back(show);
        }
    }

    // 对比场景用的静态展示假人
    if (mShowPoseDummy) {
        const glm::vec3 p = mRoom.compareSubject();
        const float yaw = 28.0f;
        glm::mat4 rot = glm::rotate(glm::mat4(1.0f), glm::radians(yaw), glm::vec3(0.0f, 1.0f, 0.0f));

        RenderObject body;
        body.mesh = &prims::cube();
        body.color = glm::vec4(0.80f, 0.38f, 0.31f, 1.0f);
        glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(p.x, 0.82f, p.z));
        m = m * rot;
        m = glm::scale(m, glm::vec3(0.66f, 1.5f, 0.48f));
        body.model = m;
        out.opaque.push_back(body);

        RenderObject head;
        head.mesh = &prims::cube();
        head.color = glm::vec4(0.88f, 0.45f, 0.37f, 1.0f);
        glm::mat4 hm = glm::translate(glm::mat4(1.0f), glm::vec3(p.x, 1.74f, p.z));
        hm = hm * rot;
        hm = glm::scale(hm, glm::vec3(0.38f, 0.36f, 0.38f));
        head.model = hm;
        out.opaque.push_back(head);

        RenderObject base;
        base.mesh = &prims::cylinder();
        base.color = glm::vec4(0.30f, 0.32f, 0.35f, 1.0f);
        base.specular = 0.15f;
        base.model = boxMatrix(glm::vec3(p.x, 0.03f, p.z), glm::vec3(1.5f, 0.06f, 1.5f));
        out.opaque.push_back(base);
    }

    // 弹道拖尾
    for (const TracerFx& t : mTracers) {
        const float alpha = glm::clamp(1.0f - t.time / t.life, 0.0f, 1.0f);
        RenderObject tracer;
        tracer.mesh = &prims::cube();
        tracer.color = glm::vec4(t.color, 0.45f * alpha);
        tracer.alpha = 0.45f * alpha;
        tracer.emissive = 1.0f;
        tracer.castShadow = false;
        tracer.model = segmentMatrix(t.a, t.b, t.thickness);
        out.transparent.push_back(tracer);
    }

    // V1.10.7：删掉 V1.7 的「准心枪口闪光」——那是一个贴在相机前方 0.30m 的 0.06m 立方体，
    // 投射到屏幕上就是准心里一块十几厘米见方的实心方块（emissive 1.5 还会被压成纯白），
    // 玩家反馈的「每次发射出现白色方块」就是它。枪口火光已经由手持武器队列里的 pushGlow 负责。

    // V1.7：敌人弹幕（高亮弹丸 + 拖尾，颜色区分精英 / Boss / 环形）
    // V1.10.4：统一弹体——「外发光球 + 白热核心 + 双段拖尾」，不再用单个小方块；
    // 外圈用大一点的淡光晕保证远距离（20m+）也能看到，核心保证近距离能读出方向。
    for (const EnemyBullet& b : mBullets) {
        if (!b.alive) continue;
        const BulletVisualSpec spec = bulletVisualSpec(b);

        RenderObject glow;
        glow.mesh = &prims::sphere();
        glow.color = glm::vec4(b.color, spec.glowAlpha);
        glow.alpha = spec.glowAlpha;
        glow.emissive = 1.5f;
        glow.castShadow = false;
        glow.model = boxMatrix(b.pos, glm::vec3(spec.glowSize));
        out.transparent.push_back(glow);

        RenderObject orb;
        orb.mesh = &prims::sphere();
        orb.color = glm::vec4(spec.coreColor, 1.0f);
        orb.alpha = 1.0f;
        orb.emissive = spec.coreEmissive;
        orb.castShadow = false;
        orb.model = boxMatrix(b.pos, glm::vec3(spec.coreSize));
        out.transparent.push_back(orb);

        const float speed = glm::length(b.vel);
        if (speed > 1.0e-3f) {
            const glm::vec3 back = b.vel / speed;
            for (int k = 1; k <= spec.tailSegments; ++k) {
                RenderObject tail;
                tail.mesh = &prims::sphere();
                const float fade = 0.34f / static_cast<float>(k);
                tail.color = glm::vec4(b.color, fade);
                tail.alpha = fade;
                tail.emissive = 1.3f;
                tail.castShadow = false;
                tail.model = boxMatrix(b.pos - back * (spec.tailStep * static_cast<float>(k)),
                                       glm::vec3(spec.coreSize * (1.0f - 0.24f * static_cast<float>(k))));
                out.transparent.push_back(tail);
            }
        }
    }

    // 光束：外发光 + 高亮核心（束宽随阶数变粗：0.06 / 0.09 / 0.13）
    for (const BeamFx& beam : mBeams) {
        const float pulse = 0.85f + 0.15f * std::sin(mElapsed * 46.0f);
        const float width = std::max(beam.width, 0.02f);
        RenderObject glow;
        glow.mesh = &prims::cube();
        glow.color = glm::vec4(beam.color, 0.20f * pulse);
        glow.alpha = 0.20f * pulse;
        glow.emissive = 1.0f;
        glow.castShadow = false;
        glow.model = segmentMatrix(beam.a, beam.b, width * 1.15f);
        out.transparent.push_back(glow);

        RenderObject core;
        core.mesh = &prims::cube();
        core.color = glm::vec4(0.86f, 0.98f, 1.0f, 0.92f);
        core.alpha = 0.92f;
        core.emissive = 1.5f;
        core.castShadow = false;
        core.model = segmentMatrix(beam.a, beam.b, width * 0.34f);
        out.transparent.push_back(core);
    }

    // 击杀粒子：厚重碎块 / 发光余烬 / 速度拉伸火花 + 双层冲击环
    for (const BurstParticle& p : mBurstParticles) {
        const float t = glm::clamp(p.age / glm::max(p.life, 0.001f), 0.0f, 1.0f);
        const float fade = 1.0f - t;
        RenderObject o;
        o.castShadow = false;
        o.emissive = p.emissive;
        if (p.shape == 0) {
            const float s = p.size * (1.0f - t * t);
            glm::mat4 m = glm::translate(glm::mat4(1.0f), p.pos);
            m = glm::rotate(m, p.spin * p.age, glm::vec3(0.0f, 1.0f, 0.0f));
            m = glm::rotate(m, p.spin * p.age * 0.63f, glm::vec3(1.0f, 0.0f, 0.0f));
            m = glm::scale(m, glm::vec3(s, s * 0.68f, s * 1.28f));
            o.mesh = &prims::cube();
            o.model = m;
            o.color = glm::vec4(p.color, glm::min(0.96f, fade * 1.65f));
        } else if (p.shape == 2 && glm::length(p.vel) > 0.05f) {
            o.mesh = &prims::cube();
            o.model = segmentMatrix(p.pos, p.pos - p.vel * 0.030f, p.size * (0.65f + 0.35f * fade));
            o.color = glm::vec4(p.color, fade * fade);
        } else {
            o.mesh = &prims::sphere();
            const float s = p.size * (1.0f + t * 0.55f) * fade;
            o.model = boxMatrix(p.pos, glm::vec3(s));
            o.color = glm::vec4(p.color, fade * 0.82f);
        }
        o.alpha = o.color.a;
        out.transparent.push_back(o);
    }
    for (const BurstRing& r : mBurstRings) {
        if (r.age < 0.0f) continue;
        const float t = glm::clamp(r.age / glm::max(r.life, 0.001f), 0.0f, 1.0f);
        const float u = 1.0f - std::pow(1.0f - t, 3.0f);
        const float radius = glm::mix(r.startRadius, r.endRadius, u);
        RenderObject ring;
        ring.mesh = &prims::torus();
        ring.color = glm::vec4(r.color, r.alpha * std::pow(1.0f - t, 1.35f));
        ring.alpha = ring.color.a;
        ring.emissive = 1.35f;
        ring.castShadow = false;
        ring.model = boxMatrix(r.pos, glm::vec3(radius * 2.0f, r.width * 10.0f, radius * 2.0f));
        out.transparent.push_back(ring);
    }

    // 爆炸：中心火团 + 地面冲击波
    for (const ExplosionFx& e : mExplosions) {
        const float t = glm::clamp(e.time / e.life, 0.0f, 1.0f);
        const float alpha = 1.0f - t;

        RenderObject fire;
        fire.mesh = &prims::cube();
        fire.color = glm::vec4(1.0f, 0.72f, 0.30f, 0.85f * alpha);
        fire.alpha = 0.85f * alpha;
        fire.emissive = 1.0f;
        fire.castShadow = false;
        const float size = e.radius * (0.14f + 0.30f * t);
        fire.model = boxMatrix(e.pos, glm::vec3(size, size, size));
        out.transparent.push_back(fire);

        RenderObject ring;
        ring.mesh = &prims::cylinder();
        ring.color = glm::vec4(1.0f, 0.85f, 0.45f, 0.45f * alpha);
        ring.alpha = 0.45f * alpha;
        ring.emissive = 0.8f;
        ring.castShadow = false;
        const float radius = e.radius * (0.4f + 1.4f * t);
        ring.model = boxMatrix(glm::vec3(e.pos.x, 0.04f, e.pos.z), glm::vec3(radius * 2.0f, 0.05f, radius * 2.0f));
        out.transparent.push_back(ring);
    }

    // 弹着点
    for (const ImpactFx& f : mImpacts) {
        const float alpha = glm::clamp(1.0f - f.time / f.life, 0.0f, 1.0f);
        RenderObject impact;
        impact.mesh = &prims::cube();
        const glm::vec3 color = f.onEnemy ? glm::vec3(1.0f, 0.35f, 0.30f) : glm::vec3(1.0f, 0.82f, 0.42f);
        impact.color = glm::vec4(color, 0.9f * alpha);
        impact.alpha = 0.9f * alpha;
        impact.emissive = 1.0f;
        impact.castShadow = false;
        const glm::vec3 p = f.pos + f.normal * 0.03f;
        impact.model = boxMatrix(p, glm::vec3(0.10f, 0.10f, 0.10f));
        out.transparent.push_back(impact);
    }

    // 透明物体远到近排序
    std::sort(out.transparent.begin(), out.transparent.end(),
              [&](const RenderObject& a, const RenderObject& b) {
                  const glm::vec3 pa = glm::vec3(a.model[3]);
                  const glm::vec3 pb = glm::vec3(b.model[3]);
                  return glm::distance2(pa, mCamera.position) > glm::distance2(pb, mCamera.position);
              });
}

} // namespace kese
