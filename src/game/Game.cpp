#include "game/Game.h"
#include <algorithm>
#include <cmath>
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

} // namespace

Game::Game(Room& room, const GameParams& params) : mRoom(room), mParams(params) {
    reset();
}

void Game::reset() {
    mPlayer = PlayerState{};
    mPlayer.pos = mRoom.playerSpawn();
    mPlayer.pos.y = 0.0f;
    mPlayer.yawDeg = 0.0f;
    mPlayer.pitchDeg = 0.0f;
    mPlayer.maxHp = mParams.playerMaxHp;
    mPlayer.hp = mParams.playerMaxHp;
    mPlayer.alive = true;

    mWeapon = WeaponState{};
    mWeapon.ammo = mParams.magSize;
    mWeapon.fireTimer = 0.0f;

    mEnemies.clear();
    mShotRecords.clear();
    mTracers.clear();
    mImpacts.clear();
    mStats = GameStats{};
    mHitmarkerTime = 0.0f;
    mHitmarkerKill = false;
    mHitmarkerTick = -1;

    mElapsed = 0.0f;
    mDemoTimer = mParams.demoLength;
    mDemoFinished = false;
    mSpawnTimer = 0.0f;
    mFrameIndex = 0;
    mRng = 0x9E3779B9u;

    for (int i = 0; i < mParams.aliveEnemyTarget; ++i) {
        spawnEnemy(i);
    }
    updateCamera();
}

float Game::randomRange(float lo, float hi) {
    mRng = mRng * 1664525u + 1013904223u;
    const float unit = static_cast<float>((mRng >> 8) & 0xFFFFFFu) / static_cast<float>(0xFFFFFFu);
    return lo + (hi - lo) * unit;
}

glm::vec3 Game::debugEyePosition() const { return mCamera.position; }

void Game::debugPlacePlayer(const glm::vec3& pos, float yawDeg) {
    mPlayer.pos = pos;
    mPlayer.pos.y = 0.0f;
    mPlayer.yawDeg = yawDeg;
    mPlayer.pitchDeg = 0.0f;
    mPlayer.alive = true;
    mPlayer.hp = mParams.playerMaxHp;
    mWeapon.recoilPitch = 0.0f;
    mWeapon.recoilYaw = 0.0f;
    updateCamera();
}

void Game::debugSpawnEnemyAt(const glm::vec3& pos) {
    Enemy e;
    e.slot = 1;
    e.maxHp = mParams.enemyMaxHp;
    e.hp = mParams.enemyMaxHp;
    e.pos = pos;
    e.pos.y = 0.0f;
    e.spawnAnim = 1.0f;
    mEnemies.push_back(e);
}

void Game::debugClearEnemies() { mEnemies.clear(); }

void Game::clampToRoom() {
    mPlayer.pos.y = 0.0f;
    mRoom.resolveCircle(mPlayer.pos, mParams.playerRadius);
    for (Enemy& e : mEnemies) {
        e.pos.y = 0.0f;
        mRoom.resolveCircle(e.pos, mParams.enemyRadius);
    }
    updateCamera();
}

void Game::updateCamera() {
    mCamera.position = mPlayer.pos + glm::vec3(0.0f, mParams.eyeHeight, 0.0f);
    mCamera.yawDeg = mPlayer.yawDeg + mWeapon.recoilYaw + mWeapon.punchYaw;
    mCamera.pitchDeg = clampPitch(mPlayer.pitchDeg + mWeapon.recoilPitch + mWeapon.punchPitch);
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

void Game::startReload() {
    if (mWeapon.reloading) return;
    if (mWeapon.ammo >= mParams.magSize) return;
    mWeapon.reloading = true;
    mWeapon.reloadTimer = mParams.reloadTime;
}

glm::vec3 Game::spreadDirection(const glm::vec3& forward) {
    if (mParams.spreadDeg <= 0.0001f) return forward;
    const float radius = std::tan(glm::radians(mParams.spreadDeg)) * std::sqrt(randomRange(0.0f, 1.0f));
    const float angle = randomRange(0.0f, 2.0f * kPi);
    const Camera cam = mCamera;
    const glm::vec3 r = cam.right();
    const glm::vec3 u = cam.up();
    const glm::vec3 dir = forward + r * (radius * std::cos(angle)) + u * (radius * std::sin(angle));
    return glm::normalize(dir);
}

Game::RayHit Game::castShot(const glm::vec3& origin, const glm::vec3& dir) {
    RayHit best;
    float t = 0.0f;
    glm::vec3 normal(0.0f);
    if (mRoom.raycast(origin, dir, 150.0f, t, normal)) {
        best.hit = true;
        best.t = t;
        best.point = origin + dir * t;
        best.normal = normal;
    }

    for (size_t i = 0; i < mEnemies.size(); ++i) {
        const Enemy& e = mEnemies[i];
        if (!e.alive) continue;
        const glm::vec3 feet = e.pos + glm::vec3(0.0f, 0.25f, 0.0f);
        const glm::vec3 head = e.pos + glm::vec3(0.0f, 1.72f, 0.0f);
        float th = 0.0f;
        if (!rayCapsule(origin, dir, feet, head, 0.44f, th)) continue;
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

void Game::fireOnce() {
    mWeapon.ammo -= 1;
    mStats.shots += 1;

    updateCamera();
    const glm::vec3 origin = mCamera.position;
    const glm::vec3 dir = spreadDirection(mCamera.forward());
    const RayHit hit = castShot(origin, dir);

    ShotRecord rec;
    rec.camPos = mCamera.position;
    rec.yawDeg = mCamera.yawDeg;
    rec.pitchDeg = mCamera.pitchDeg;
    rec.impact = hit.hit ? hit.point : origin + dir * 60.0f;
    rec.hitEnemy = hit.enemyIndex >= 0;
    rec.time = mElapsed;
    mShotRecords.push_back(rec);
    if (mShotRecords.size() > 400) mShotRecords.erase(mShotRecords.begin());

    const glm::vec3 muzzle = origin + mCamera.forward() * 0.35f + mCamera.right() * 0.18f -
                             mCamera.up() * 0.12f;

    TracerFx tracer;
    tracer.a = muzzle;
    tracer.b = hit.hit ? hit.point : origin + dir * 45.0f;
    mTracers.push_back(tracer);

    if (hit.enemyIndex >= 0) {
        mStats.hits += 1;
        damageEnemy(hit.enemyIndex, mParams.weaponDamage, dir);
        mHitmarkerTime = glm::max(mHitmarkerTime, 0.16f);   // 击杀标记时长更久，不被覆盖
        mHitmarkerTick = mFrameIndex;

        ImpactFx fx;
        fx.pos = hit.point;
        fx.normal = hit.normal;
        fx.onEnemy = true;
        mImpacts.push_back(fx);
    } else if (hit.hit) {
        ImpactFx fx;
        fx.pos = hit.point;
        fx.normal = hit.normal;
        mImpacts.push_back(fx);
    }

    mWeapon.muzzleTimer = 0.05f;

    // 后坐力：抬枪 + 轻微左右抖动，停火 0.25s 后回正
    mWeapon.recoilPitch += mParams.recoilKickDeg + randomRange(-0.03f, 0.03f);
    mWeapon.recoilYaw += randomRange(-0.07f, 0.07f);
    mWeapon.sinceShot = 0.0f;
    updateCamera();
}

void Game::updateWeapon(float dt, const GameInput& input) {
    mWeapon.sinceShot += dt;
    mWeapon.muzzleTimer = glm::max(0.0f, mWeapon.muzzleTimer - dt);

    if (mWeapon.reloading) {
        mWeapon.reloadTimer -= dt;
        if (mWeapon.reloadTimer <= 0.0f) {
            mWeapon.reloading = false;
            mWeapon.reloadTimer = 0.0f;
            mWeapon.ammo = mParams.magSize;
        }
    } else {
        mWeapon.fireTimer = glm::max(mWeapon.fireTimer - dt, -0.05f);
    }

    if (input.reload && !mWeapon.reloading) {
        startReload();
    }

    if (!mWeapon.reloading && input.fire) {
        if (mWeapon.ammo > 0 && mWeapon.fireTimer <= 0.0f) {
            const float interval = 1.0f / glm::max(mParams.fireRate, 0.2f);
            mWeapon.fireTimer += interval;
            if (mWeapon.fireTimer < 0.0f) mWeapon.fireTimer = 0.0f;
            fireOnce();
        } else if (mWeapon.ammo <= 0) {
            startReload();
        }
    }

    // 后坐力回正
    if (mWeapon.sinceShot > 0.25f) {
        const float k = 1.0f - std::exp(-16.0f * dt);
        mWeapon.recoilPitch += (0.0f - mWeapon.recoilPitch) * k;
        mWeapon.recoilYaw += (0.0f - mWeapon.recoilYaw) * k;
    }
    const float kp = 1.0f - std::exp(-11.0f * dt);
    mWeapon.punchPitch += (0.0f - mWeapon.punchPitch) * kp;
    mWeapon.punchYaw += (0.0f - mWeapon.punchYaw) * kp;
}

void Game::damageEnemy(int index, float amount, const glm::vec3& dir) {
    if (index < 0 || index >= static_cast<int>(mEnemies.size())) return;
    Enemy& e = mEnemies[static_cast<size_t>(index)];
    if (!e.alive) return;

    e.hp -= amount;
    e.hitFlash = 0.12f;
    if (e.firstHitTime < 0.0f) e.firstHitTime = mElapsed;

    if (e.hp <= 0.0f) {
        e.hp = 0.0f;
        e.alive = false;
        e.state = Enemy::State::Dead;
        e.deathTime = mElapsed;
        mStats.kills += 1;

        const float ttk = mElapsed - e.firstHitTime;
        mStats.lastTtk = ttk;
        if (mStats.bestTtk <= 0.0f || ttk < mStats.bestTtk) mStats.bestTtk = ttk;

        mHitmarkerKill = true;
        mHitmarkerTime = 0.22f;
        mSpawnTimer = glm::max(mSpawnTimer, 1.2f);
        (void)dir;
    } else {
        mHitmarkerKill = false;
    }
}

void Game::damagePlayer(float amount) {
    if (!mPlayer.alive) return;
    mPlayer.hp -= amount;
    mStats.damageTaken += amount;
    mPlayer.hurtFlash = 0.45f;
    mWeapon.punchPitch += randomRange(-1.6f, 1.2f);
    mWeapon.punchYaw += randomRange(-1.8f, 1.8f);
    if (mPlayer.hp <= 0.0f) {
        mPlayer.hp = 0.0f;
        mPlayer.alive = false;
    }
}

glm::vec3 Game::enemyEye(const Enemy& enemy) const {
    return enemy.pos + glm::vec3(0.0f, 1.2f, 0.0f);
}

void Game::resolveAttack(Enemy& enemy) {
    const glm::vec3 toPlayer = mPlayer.pos - enemy.pos;
    const float dist = glm::length(glm::vec2(toPlayer.x, toPlayer.z));
    const bool inRange = dist <= mParams.enemyRange + 0.25f;
    const bool visible = mRoom.lineOfSight(enemyEye(enemy), mCamera.position);

    enemy.attackCd = mParams.enemyAttackCd;
    if (!inRange || !visible) return;

    if (mPlayer.invulnTimer > 0.0f) {
        mStats.dodges += 1;
        mPlayer.dodgeFlash = 0.65f;
        return;
    }
    damagePlayer(mParams.enemyDamage);
}

void Game::spawnEnemy(int slot) {
    Enemy e;
    e.slot = slot;
    e.maxHp = mParams.enemyMaxHp;
    e.hp = mParams.enemyMaxHp;

    const glm::vec3 a = mRoom.enemySpawn(0);
    const glm::vec3 b = mRoom.enemySpawn(1);
    const glm::vec3 base = glm::distance2(a, mPlayer.pos) > glm::distance2(b, mPlayer.pos) ? a : b;
    const float lateral = (slot % 2 == 0) ? -1.0f : 1.0f;
    e.pos = base + glm::vec3(lateral * (0.9f + 0.35f * static_cast<float>(slot % 3)), 0.0f,
                             (slot % 3) * 0.9f - 0.6f);
    e.pos.y = 0.0f;
    mRoom.resolveCircle(e.pos, mParams.enemyRadius);
    mEnemies.push_back(e);
}

void Game::trimCorpses() {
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

void Game::updateEnemies(float dt) {
    const glm::vec3 playerEye = mCamera.position;

    for (size_t i = 0; i < mEnemies.size(); ++i) {
        Enemy& e = mEnemies[i];
        if (!e.alive) continue;

        e.hitFlash = glm::max(0.0f, e.hitFlash - dt);
        e.spawnAnim = glm::min(1.0f, e.spawnAnim + dt * 4.0f);

        glm::vec3 toPlayer = mPlayer.pos - e.pos;
        toPlayer.y = 0.0f;
        const float distXZ = glm::length(toPlayer);
        const glm::vec3 dir = distXZ > 1.0e-4f ? toPlayer / distXZ : glm::vec3(0.0f, 0.0f, -1.0f);

        // 面向玩家
        e.yawDeg = glm::degrees(std::atan2(toPlayer.x, -toPlayer.z));

        if (e.attackCd > 0.0f) e.attackCd = glm::max(0.0f, e.attackCd - dt);

        switch (e.state) {
            case Enemy::State::Windup: {
                // 前摇期间不移动，玩家能看到预警并选择冲刺/走位
                e.stateTime += dt;
                if (e.stateTime >= mParams.enemyWindup) {
                    resolveAttack(e);
                    e.state = Enemy::State::Recover;
                    e.stateTime = 0.0f;
                }
                break;
            }
            case Enemy::State::Recover: {
                e.stateTime += dt;
                if (e.stateTime >= 0.3f) {
                    e.state = Enemy::State::Chase;
                    e.stateTime = 0.0f;
                }
                break;
            }
            case Enemy::State::Chase:
            case Enemy::State::Dead: {
                if (e.state == Enemy::State::Dead) break;
                const bool visible = mRoom.lineOfSight(enemyEye(e), playerEye);
                if (distXZ <= mParams.enemyRange && e.attackCd <= 0.0f && visible) {
                    e.state = Enemy::State::Windup;
                    e.stateTime = 0.0f;
                    break;
                }
                if (distXZ > mParams.enemyRange * 0.95f) {
                    const float step = mParams.enemySpeed * dt;
                    const glm::vec3 before = e.pos;
                    e.pos += dir * step;
                    mRoom.resolveCircle(e.pos, mParams.enemyRadius);
                    const float moved = glm::length(e.pos - before);
                    if (moved < step * 0.35f) {
                        const float sideSign = (e.slot % 2 == 0) ? 1.0f : -1.0f;
                        const glm::vec3 tangent(-dir.z, 0.0f, dir.x);
                        e.pos += tangent * sideSign * step;
                        mRoom.resolveCircle(e.pos, mParams.enemyRadius);
                    }
                }
                break;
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
            const float minDist = mParams.enemyRadius * 2.4f;
            if (d > 1.0e-4f && d < minDist) {
                e.pos += (delta / d) * ((minDist - d) * 0.5f);
            }
        }
        e.pos.y = 0.0f;
    }

    // 保持场上敌人数量
    int aliveCount = 0;
    for (const Enemy& e : mEnemies) {
        if (e.alive) ++aliveCount;
    }
    if (aliveCount < mParams.aliveEnemyTarget) {
        mSpawnTimer -= dt;
        if (mSpawnTimer <= 0.0f) {
            spawnEnemy(aliveCount);
            mSpawnTimer = 1.2f;
        }
    }
    trimCorpses();
}

void Game::updateFx(float dt) {
    mHitmarkerTime = glm::max(0.0f, mHitmarkerTime - dt);
    if (mHitmarkerTime <= 0.0f) mHitmarkerKill = false;

    for (TracerFx& t : mTracers) t.time += dt;
    mTracers.erase(std::remove_if(mTracers.begin(), mTracers.end(),
                                  [](const TracerFx& t) { return t.time >= t.life; }),
                   mTracers.end());

    for (ImpactFx& f : mImpacts) f.time += dt;
    mImpacts.erase(std::remove_if(mImpacts.begin(), mImpacts.end(),
                                  [](const ImpactFx& f) { return f.time >= f.life; }),
                   mImpacts.end());
}

void Game::update(float dt, const GameInput& input) {
    ++mFrameIndex;
    dt = glm::clamp(dt, 0.0f, 0.05f);
    updateFx(dt);

    if (input.restart) {
        reset();
        return;
    }

    if (mDemoFinished || !mPlayer.alive) {
        updateCamera();
        return;
    }

    mElapsed += dt;
    mDemoTimer = glm::max(0.0f, mDemoTimer - dt);
    if (mDemoTimer <= 0.0f) mDemoFinished = true;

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
            const glm::vec3 aim = target->pos + glm::vec3(0.0f, 1.15f, 0.0f);
            const glm::vec3 delta = aim - eye;
            const float len = glm::length(delta);
            const float desiredYaw = glm::degrees(std::atan2(delta.x, -delta.z));
            const float desiredPitch = glm::degrees(std::asin(glm::clamp(delta.y / glm::max(len, 0.001f), -1.0f, 1.0f)));
            mPlayer.yawDeg = desiredYaw;
            mPlayer.pitchDeg = clampPitch(desiredPitch - mWeapon.recoilPitch - mWeapon.punchPitch);
            updateCamera();
        }
    }

    updateWeapon(dt, input);
    updateEnemies(dt);
}

void Game::buildScene(SceneView& out, bool includeViewmodel) const {
    out.opaque.clear();
    out.transparent.clear();

    out.camera = mCamera;
    out.worldExtent = mRoom.worldExtent();

    // 房间
    mRoom.buildRenderObjects(out.opaque);

    // 出生点 / 出怪点标记（透明）
    {
        RenderObject marker;
        marker.mesh = &prims::cylinder();
        marker.color = glm::vec4(0.24f, 0.62f, 0.95f, 0.30f);
        marker.alpha = 0.30f;
        marker.emissive = 0.4f;
        for (int i = 0; i < 2; ++i) {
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

    // 敌人与尸体
    for (const Enemy& e : mEnemies) {
        if (e.alive) {
            const float windupT = (e.state == Enemy::State::Windup)
                                      ? glm::clamp(e.stateTime / glm::max(mParams.enemyWindup, 0.01f), 0.0f, 1.0f)
                                      : 0.0f;
            glm::vec3 bodyColor(0.78f, 0.36f, 0.30f);
            bodyColor = glm::mix(bodyColor, glm::vec3(0.98f, 0.20f, 0.12f), windupT);
            if (e.hitFlash > 0.0f) bodyColor = glm::mix(bodyColor, glm::vec3(1.0f), 0.65f);

            const float scale = 0.35f + 0.65f * e.spawnAnim;
            glm::mat4 rot = glm::rotate(glm::mat4(1.0f), glm::radians(e.yawDeg), glm::vec3(0.0f, 1.0f, 0.0f));

            RenderObject body;
            body.mesh = &prims::cube();
            body.color = glm::vec4(bodyColor, 1.0f);
            glm::mat4 m = glm::translate(glm::mat4(1.0f), e.pos + glm::vec3(0.0f, 0.95f, 0.0f));
            m = m * rot;
            m = glm::scale(m, glm::vec3(0.66f, 1.5f, 0.48f) * scale);
            body.model = m;
            out.opaque.push_back(body);

            RenderObject head;
            head.mesh = &prims::cube();
            head.color = glm::vec4(glm::vec3(bodyColor) * 1.12f, 1.0f);
            glm::mat4 hm = glm::translate(glm::mat4(1.0f), e.pos + glm::vec3(0.0f, 1.86f, 0.0f));
            hm = hm * rot;
            hm = glm::scale(hm, glm::vec3(0.38f, 0.36f, 0.38f) * scale);
            head.model = hm;
            out.opaque.push_back(head);

            if (windupT > 0.0f) {
                RenderObject ring;
                ring.mesh = &prims::cylinder();
                ring.color = glm::vec4(1.0f, 0.34f, 0.16f, 0.16f + 0.42f * windupT);
                ring.alpha = 0.16f + 0.42f * windupT;
                ring.emissive = 0.6f;
                const float radius = 1.4f + 2.2f * windupT;
                ring.model = boxMatrix(glm::vec3(e.pos.x, 0.02f, e.pos.z),
                                       glm::vec3(radius, 0.024f, radius));
                out.transparent.push_back(ring);
            }
        } else {
            RenderObject corpse;
            corpse.mesh = &prims::cube();
            corpse.color = glm::vec4(0.38f, 0.30f, 0.28f, 1.0f);
            corpse.specular = 0.12f;
            glm::mat4 m = glm::translate(glm::mat4(1.0f), e.pos + glm::vec3(0.0f, 0.22f, 0.0f));
            m = m * glm::rotate(glm::mat4(1.0f), glm::radians(e.yawDeg), glm::vec3(0.0f, 1.0f, 0.0f));
            m = m * glm::rotate(glm::mat4(1.0f), glm::radians(90.0f), glm::vec3(1.0f, 0.0f, 0.0f));
            m = glm::scale(m, glm::vec3(0.66f, 0.42f, 1.5f));
            corpse.model = m;
            out.opaque.push_back(corpse);

            RenderObject head;
            head.mesh = &prims::cube();
            head.color = glm::vec4(0.42f, 0.33f, 0.30f, 1.0f);
            head.model = boxMatrix(e.pos + glm::vec3(0.0f, 0.2f, -0.95f), glm::vec3(0.36f, 0.34f, 0.36f));
            out.opaque.push_back(head);
        }
    }

    // 枪械占位（视角模型，不投影阴影）
    if (includeViewmodel) {
        const glm::vec3 fwd = mCamera.forward();
        const glm::vec3 right = mCamera.right();
        const glm::vec3 up = mCamera.up();
        const float kick = mWeapon.muzzleTimer > 0.0f ? 0.035f : 0.0f;
        const glm::vec3 base = mCamera.position + fwd * (0.55f - kick) + right * 0.175f - up * 0.155f;

        glm::mat4 basis(1.0f);
        basis[0] = glm::vec4(right, 0.0f);
        basis[1] = glm::vec4(up, 0.0f);
        basis[2] = glm::vec4(fwd, 0.0f);

        RenderObject gun;
        gun.mesh = &prims::cube();
        gun.color = glm::vec4(0.20f, 0.21f, 0.24f, 1.0f);
        gun.specular = 0.5f;
        gun.castShadow = false;
        glm::mat4 gm = glm::translate(glm::mat4(1.0f), base);
        gm = gm * basis;
        gm = glm::scale(gm, glm::vec3(0.075f, 0.09f, 0.50f));
        gun.model = gm;
        out.opaque.push_back(gun);

        RenderObject slide;
        slide.mesh = &prims::cube();
        slide.color = glm::vec4(0.33f, 0.34f, 0.37f, 1.0f);
        slide.specular = 0.7f;
        slide.castShadow = false;
        glm::mat4 sm = glm::translate(glm::mat4(1.0f), base + up * 0.06f - fwd * 0.05f);
        sm = sm * basis;
        sm = glm::scale(sm, glm::vec3(0.05f, 0.045f, 0.36f));
        slide.model = sm;
        out.opaque.push_back(slide);

        if (mWeapon.muzzleTimer > 0.0f) {
            RenderObject flash;
            flash.mesh = &prims::cube();
            flash.color = glm::vec4(1.0f, 0.78f, 0.32f, 0.85f);
            flash.alpha = 0.85f;
            flash.emissive = 2.0f;
            flash.castShadow = false;
            flash.model = boxMatrix(base + fwd * 0.32f, glm::vec3(0.055f, 0.055f, 0.11f));
            out.transparent.push_back(flash);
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

        // 显示用底座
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
        tracer.color = glm::vec4(1.0f, 0.86f, 0.55f, 0.45f * alpha);
        tracer.alpha = 0.45f * alpha;
        tracer.emissive = 1.2f;
        tracer.castShadow = false;
        tracer.model = segmentMatrix(t.a, t.b, 0.012f);
        out.transparent.push_back(tracer);
    }

    // 弹着点
    for (const ImpactFx& f : mImpacts) {
        const float alpha = glm::clamp(1.0f - f.time / f.life, 0.0f, 1.0f);
        RenderObject impact;
        impact.mesh = &prims::cube();
        const glm::vec3 color = f.onEnemy ? glm::vec3(1.0f, 0.35f, 0.30f) : glm::vec3(1.0f, 0.82f, 0.42f);
        impact.color = glm::vec4(color, 0.9f * alpha);
        impact.alpha = 0.9f * alpha;
        impact.emissive = 1.4f;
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
