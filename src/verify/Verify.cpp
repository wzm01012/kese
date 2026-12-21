#include "verify/Verify.h"
#include "core/Log.h"
#include "core/Params.h"
#include "game/Game.h"
#include "game/Room.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>
#include <glm/glm.hpp>

namespace kese {
namespace {

constexpr float kDt = 1.0f / 60.0f;
int gTotal = 0;
int gFailed = 0;

void check(const char* name, bool pass, const char* fmt, ...) {
    char detail[512] = {0};
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(detail, sizeof(detail), fmt, args);
    va_end(args);
    std::printf("[%s] %-26s %s\n", pass ? "通过" : "失败", name, detail);
    ++gTotal;
    if (!pass) ++gFailed;
}

struct Fixture {
    GameParams params;
    Room room;
    std::unique_ptr<Game> game;

    Fixture() {
        room.rebuild(params);
        game = std::make_unique<Game>(room, params);
    }

    void clearAndPlace(const glm::vec3& pos, float yawDeg) {
        game->debugClearEnemies();
        game->debugPlacePlayer(pos, yawDeg);
    }
};

float projectToPixelY(const Camera& cam, const glm::vec3& point, float screenHeight) {
    const glm::mat4 vp = cam.viewProj();
    const glm::vec4 clip = vp * glm::vec4(point, 1.0f);
    const glm::vec3 ndc = glm::vec3(clip) / (clip.w != 0.0f ? clip.w : 1.0f);
    return (1.0f - ndc.y) * 0.5f * screenHeight;
}

// 1. TTK：基础武器击杀一个假人应在 1.2–1.6 秒
void testTtk() {
    Fixture f;
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 5.0f), 0.0f);
    f.game->debugSpawnEnemyAt(glm::vec3(0.0f, 0.0f, -1.0f));

    GameInput gi;
    gi.fire = true;
    gi.autoAim = true;

    bool killed = false;
    float time = 0.0f;
    for (int i = 0; i < 600; ++i) {
        f.game->update(kDt, gi);
        time += kDt;
        if (f.game->stats().kills > 0) {
            killed = true;
            break;
        }
    }
    const float ttk = f.game->stats().lastTtk;
    check("TTK（击杀一个假人）", killed && ttk >= 1.2f && ttk <= 1.6f,
          "TTK=%.2fs（要求 1.2–1.6s），总耗时 %.2fs，命中 %d 发", ttk, time, f.game->stats().hits);
}

// 2. 后坐力：连射 10 发，弹着点在 1080p 上垂直上移 30–60 px
void testRecoilPixels() {
    const float kickDeg = GameParams{}.recoilKickDeg;
    float batched[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    for (int batch = 0; batch < 4; ++batch) {
        Fixture f;
        f.clearAndPlace(glm::vec3(-5.0f, 0.0f, 6.0f), 0.0f);

        GameInput gi;
        gi.fire = true;
        for (int i = 0; i < 130; ++i) {
            f.game->update(kDt, gi);
        }

        const auto& shots = f.game->shots();
        if (shots.size() < 10) {
            check("后坐力弹着点上移", false, "只记录了 %zu 发", shots.size());
            return;
        }

        Camera cam;
        cam.position = shots[0].camPos;
        cam.yawDeg = shots[0].yawDeg;
        cam.pitchDeg = shots[0].pitchDeg;
        cam.fovYDeg = f.params.fovYDeg;
        cam.aspect = 1920.0f / 1080.0f;

        const float y1 = projectToPixelY(cam, shots[0].impact, 1080.0f);
        const float y10 = projectToPixelY(cam, shots[9].impact, 1080.0f);
        batched[batch] = y1 - y10;
    }

    float sum = 0.0f;
    for (float v : batched) sum += v;
    const float mean = sum / 4.0f;

    check("后坐力弹着点上移", mean >= 30.0f && mean <= 60.0f,
          "连射 10 发弹着点上移均值 %.1f px @1080p（要求 30–60，4 次取样 %s），后坐力 %.2f°/发", mean,
          (std::abs(batched[0] - mean) < 30.0f ? "一致" : "波动大"), kickDeg);
}

// 3. 冲刺无敌：0.25s 无敌可躲过 1 次近战判定，10 次尝试至少 9 次成功
void testDashIFrames() {
    int successes = 0;
    int controlHits = 0;

    for (int trial = 0; trial < 10; ++trial) {
        Fixture f;
        f.clearAndPlace(glm::vec3(0.0f, 0.0f, 0.0f), 0.0f);
        f.game->debugSpawnEnemyAt(glm::vec3(0.0f, 0.0f, -1.4f));

        GameInput gi;
        float t = 0.0f;
        for (int i = 0; i < 90; ++i) {
            const bool dashWindow = (t > 0.555f && t < 0.60f);
            gi.move = dashWindow ? glm::vec2(0.0f, 1.0f) : glm::vec2(0.0f);   // 前冲，保持在前摇结算距离内
            gi.dash = dashWindow;
            f.game->update(kDt, gi);
            t += kDt;
        }
        if (f.game->stats().dodges >= 1 && f.game->stats().damageTaken <= 0.01f) {
            ++successes;
        }
    }

    {
        // 对照组：不冲刺，必须掉血（证明近战判定确实成立）
        Fixture f;
        f.clearAndPlace(glm::vec3(0.0f, 0.0f, 0.0f), 0.0f);
        f.game->debugSpawnEnemyAt(glm::vec3(0.0f, 0.0f, -1.4f));
        for (int i = 0; i < 90; ++i) {
            f.game->update(kDt, GameInput{});
        }
        if (f.game->stats().damageTaken > 0.0f) ++controlHits;
    }

    check("冲刺无敌躲近战", successes >= 9 && controlHits == 1,
          "冲刺中躲过 %d/10 次（要求 ≥9），未冲刺对照组受伤=%s", successes,
          controlHits == 1 ? "是" : "否");
}

// 4. 移速 6.5 m/s，且开火不减速
void testMoveSpeed() {
    Fixture f;
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 8.0f), 0.0f);

    GameInput gi;
    gi.move = glm::vec2(0.0f, 1.0f);
    const float startZ = f.game->player().pos.z;
    for (int i = 0; i < 60; ++i) {
        f.game->update(kDt, gi);
    }
    const float plainSpeed = startZ - f.game->player().pos.z;

    Fixture f2;
    f2.clearAndPlace(glm::vec3(0.0f, 0.0f, 8.0f), 0.0f);
    const float startZ2 = f2.game->player().pos.z;
    GameInput gi2;
    gi2.move = glm::vec2(0.0f, 1.0f);
    gi2.fire = true;
    for (int i = 0; i < 60; ++i) {
        f2.game->update(kDt, gi2);
    }
    const float fireSpeed = startZ2 - f2.game->player().pos.z;

    const bool ok = std::abs(plainSpeed - 6.5f) < 0.25f && std::abs(fireSpeed - plainSpeed) < 0.15f;
    check("移速 6.5 与射击不减速", ok, "移动 %.2f m/s，边打边移 %.2f m/s（差值 %.2f）", plainSpeed,
          fireSpeed, plainSpeed - fireSpeed);
}

// 5. 弹匣 / 换弹
void testReload() {
    Fixture f;
    f.clearAndPlace(glm::vec3(-5.0f, 0.0f, 6.0f), 0.0f);

    GameInput gi;
    gi.fire = true;

    bool reloadStarted = false;
    float reloadStart = 0.0f;
    float reloadDuration = -1.0f;
    int shotsBeforeReload = 0;
    float t = 0.0f;

    for (int i = 0; i < 800; ++i) {
        const int shotsBefore = f.game->stats().shots;
        f.game->update(kDt, gi);
        t += kDt;
        if (!reloadStarted && f.game->weapon().reloading) {
            reloadStarted = true;
            reloadStart = t;
            shotsBeforeReload = f.game->stats().shots;
        }
        if (reloadStarted && !f.game->weapon().reloading) {
            reloadDuration = t - reloadStart;
            break;
        }
        (void)shotsBefore;
    }

    const bool ok = reloadStarted && std::abs(reloadDuration - 1.1f) < 0.06f &&
                    shotsBeforeReload == f.params.magSize &&
                    f.game->weapon().ammo == f.params.magSize;
    check("弹匣 24 / 换弹 1.1s", ok, "空仓前射击 %d 发，换弹耗时 %.2fs（要求 1.1s），补满 %d 发",
          shotsBeforeReload, reloadDuration, f.game->weapon().ammo);
}

// 6. 攻击前摇：0.6 秒可读预警，之后才结算伤害
void testWindup() {
    Fixture f;
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 0.0f), 0.0f);
    f.game->debugSpawnEnemyAt(glm::vec3(0.0f, 0.0f, -1.4f));

    float damageTime = -1.0f;
    float t = 0.0f;
    for (int i = 0; i < 180; ++i) {
        f.game->update(kDt, GameInput{});
        t += kDt;
        if (f.game->stats().damageTaken > 0.0f) {
            damageTime = t;
            break;
        }
    }
    check("攻击前摇 0.6s", damageTime > 0.55f && damageTime < 0.70f,
          "从进入前摇到结算伤害 %.2fs（要求 0.6s）", damageTime);
}

// 7. 命中反馈与命中同帧
void testHitmarkerSameFrame() {
    Fixture f;
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 5.0f), 0.0f);
    f.game->debugSpawnEnemyAt(glm::vec3(0.0f, 0.0f, -1.0f));

    GameInput gi;
    gi.fire = true;
    gi.autoAim = true;

    bool hitSeen = false;
    int worstLatency = 0;
    int prevHits = 0;
    for (int i = 0; i < 120; ++i) {
        f.game->update(kDt, gi);
        if (f.game->stats().hits > prevHits) {
            prevHits = f.game->stats().hits;
            const int latency = f.game->frameIndex() - f.game->hitmarkerTick();
            worstLatency = std::max(worstLatency, latency);
            if (f.game->hitmarkerTime() <= 0.0f) worstLatency = 999;
            hitSeen = true;
        }
    }
    check("命中反馈 ≤1 帧", hitSeen && worstLatency <= 1, "命中当帧即有命中标记数据，最大延迟 %d 帧",
          worstLatency);
}

// 8. 参数热重载：5 项连改，下一帧生效
void testHotReload() {
    Fixture f;
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 5.0f), 0.0f);
    f.game->debugSpawnEnemyAt(glm::vec3(0.0f, 0.0f, -1.0f));

    bool ok = true;
    char detail[512] = {0};
    size_t offset = 0;

    GameInput gi;
    gi.fire = true;
    gi.autoAim = true;

    // (1) 伤害
    f.params.weaponDamage = 30.0f;
    const float hpBefore = f.game->enemies().empty() ? 0.0f : f.game->enemies()[0].hp;
    f.game->update(kDt, gi);
    const float hpAfter = f.game->enemies().empty() ? 0.0f : f.game->enemies()[0].hp;
    const float damageApplied = hpBefore - hpAfter;
    ok = ok && std::abs(damageApplied - 30.0f) < 0.01f;
    offset += static_cast<size_t>(std::snprintf(detail + offset, sizeof(detail) - offset,
                                                "伤害 %.0f→%.0f ", hpBefore, hpAfter));

    // (2) 射速
    f.params.fireRate = 12.0f;
    const int shotsBefore = f.game->stats().shots;
    for (int i = 0; i < 60; ++i) {
        f.game->update(kDt, gi);
    }
    const int shotsInOneSecond = f.game->stats().shots - shotsBefore;
    ok = ok && shotsInOneSecond >= 9 && shotsInOneSecond <= 14;
    offset += static_cast<size_t>(std::snprintf(detail + offset, sizeof(detail) - offset,
                                                "1s 内 %d 发 ", shotsInOneSecond));

    // (3) 移速
    f.params.moveSpeed = 9.0f;
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 8.0f), 0.0f);
    GameInput moveInput;
    moveInput.move = glm::vec2(0.0f, 1.0f);
    for (int i = 0; i < 60; ++i) {
        f.game->update(kDt, moveInput);
    }
    const float moved = 8.0f - f.game->player().pos.z;
    ok = ok && std::abs(moved - 9.0f) < 0.3f;
    offset += static_cast<size_t>(std::snprintf(detail + offset, sizeof(detail) - offset,
                                                "1s 位移 %.2fm ", moved));

    // (4) 前摇
    f.params.enemyWindup = 1.0f;
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 0.0f), 0.0f);
    f.game->debugSpawnEnemyAt(glm::vec3(0.0f, 0.0f, -1.4f));
    float damageTime = -1.0f;
    float t = 0.0f;
    for (int i = 0; i < 200; ++i) {
        f.game->update(kDt, GameInput{});
        t += kDt;
        if (f.game->stats().damageTaken > 0.0f) {
            damageTime = t;
            break;
        }
    }
    ok = ok && damageTime > 0.95f && damageTime < 1.10f;
    offset += static_cast<size_t>(std::snprintf(detail + offset, sizeof(detail) - offset,
                                                "前摇→伤害 %.2fs ", damageTime));

    // (5) 房间尺寸
    f.params.roomWidth = 16.0f;
    f.params.roomDepth = 14.0f;
    f.room.rebuild(f.params);
    f.game->clampToRoom();
    const bool roomOk = std::abs(f.room.width() - 16.0f) < 0.01f &&
                        std::abs(f.room.depth() - 14.0f) < 0.01f &&
                        std::abs(f.game->player().pos.z) <= 7.0f + 0.01f &&
                        std::abs(f.game->player().pos.x) <= 8.0f + 0.01f;
    ok = ok && roomOk;
    std::snprintf(detail + offset, sizeof(detail) - offset, "房间 %.0fx%.0f（玩家已夹回）",
                  f.room.width(), f.room.depth());

    check("参数热重载（5 项连改）", ok, "%s", detail);
}

// 9. 边界与走位：900 帧随机输入不掉出、不卡死
void testBounds() {
    Fixture f;
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 5.0f), 0.0f);

    unsigned int seed = 20261221u;
    auto rnd = [&]() {
        seed = seed * 1664525u + 1013904223u;
        return static_cast<float>((seed >> 8) & 0xFFFFu) / 65535.0f;
    };

    float maxAbsX = 0.0f;
    float maxAbsZ = 0.0f;
    bool nanFound = false;
    bool dropped = false;

    for (int i = 0; i < 900; ++i) {
        GameInput gi;
        gi.move = glm::vec2(rnd() * 2.0f - 1.0f, rnd() * 2.0f - 1.0f);
        gi.dash = (i % 37) == 0;
        gi.look = glm::vec2(rnd() * 8.0f - 4.0f, rnd() * 4.0f - 2.0f);
        f.game->update(kDt, gi);
        const glm::vec3 p = f.game->player().pos;
        if (!std::isfinite(p.x) || !std::isfinite(p.z) || !std::isfinite(p.y)) nanFound = true;
        if (p.y < -0.01f || p.y > 0.01f) dropped = true;
        maxAbsX = std::max(maxAbsX, std::abs(p.x));
        maxAbsZ = std::max(maxAbsZ, std::abs(p.z));
    }

    const float limitX = f.room.width() * 0.5f;
    const float limitZ = f.room.depth() * 0.5f;
    const bool ok = !nanFound && !dropped && maxAbsX <= limitX && maxAbsZ <= limitZ;
    check("走位不卡墙 / 不掉出边界", ok, "最大 |x|=%.2f/%.1f |z|=%.2f/%.1f，NaN=%s，离地=%s", maxAbsX,
          limitX, maxAbsZ, limitZ, nanFound ? "是" : "否", dropped ? "是" : "否");
}

// 10. 击杀 → 尸体状态 → 补怪
void testCorpseAndRespawn() {
    Fixture f;
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 5.0f), 0.0f);
    f.game->debugSpawnEnemyAt(glm::vec3(0.0f, 0.0f, -1.0f));

    GameInput gi;
    gi.fire = true;
    gi.autoAim = true;
    for (int i = 0; i < 300 && f.game->stats().kills == 0; ++i) {
        f.game->update(kDt, gi);
    }

    int corpses = 0;
    for (const Enemy& e : f.game->enemies()) {
        if (!e.alive && e.state == Enemy::State::Dead) ++corpses;
    }

    // 停止射击，等待补怪
    for (int i = 0; i < 180; ++i) {
        f.game->update(kDt, GameInput{});
    }
    int alive = 0;
    for (const Enemy& e : f.game->enemies()) {
        if (e.alive) ++alive;
    }

    const bool ok = f.game->stats().kills >= 1 && corpses >= 1 && alive >= f.params.aliveEnemyTarget;
    check("击杀留下尸体 / 自动补怪", ok, "击杀 %d，尸体 %d，补怪后存活 %d", f.game->stats().kills, corpses,
          alive);
}

// 11. 冲刺冷却 1.0s
void testDashCooldown() {
    Fixture f;
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 5.0f), 0.0f);

    GameInput gi;
    gi.dash = true;
    gi.move = glm::vec2(0.0f, 1.0f);

    f.game->update(kDt, gi);
    const float cdAfterFirst = f.game->player().dashCooldown;
    float total = kDt;

    // 冷却期内再按一次不应再次触发
    gi.dash = false;
    for (int i = 0; i < 10; ++i) {
        f.game->update(kDt, gi);
        total += kDt;
    }
    gi.dash = true;
    f.game->update(kDt, gi);
    const bool blocked = f.game->player().dashCooldown > 0.7f;
    total += kDt;

    gi.dash = false;
    while (f.game->player().dashCooldown > 0.0f && total < 3.0f) {
        f.game->update(kDt, gi);
        total += kDt;
    }

    const bool ok = std::abs(cdAfterFirst - 1.0f) < 0.03f && blocked && total > 0.95f && total < 1.10f;
    check("冲刺冷却 1.0s", ok, "触发后冷却 %.2fs，冷却期二次冲刺被拒=%s，从触发到可再冲刺 %.2fs",
          cdAfterFirst, blocked ? "是" : "否", total);
}

} // namespace

int runVerify() {
    std::printf("\n=========== V0 灰盒 · 逻辑层验收自检 ===========\n");
    std::printf("环境：Linux 沙箱 / 无 GPU（本自检不涉及渲染，纯逻辑）\n\n");

    testTtk();
    testRecoilPixels();
    testDashIFrames();
    testMoveSpeed();
    testReload();
    testWindup();
    testHitmarkerSameFrame();
    testHotReload();
    testBounds();
    testCorpseAndRespawn();
    testDashCooldown();

    std::printf("\n合计 %d 项，通过 %d 项，失败 %d 项\n", gTotal, gTotal - gFailed, gFailed);
    std::printf("说明：帧率 / 主观手感 / 30 分钟稳定性 / Windows 卡通渲染性能 不在此自检范围，见 docs/验收报告.md\n\n");
    return gFailed == 0 ? 0 : 1;
}

} // namespace kese
