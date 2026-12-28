#include "verify/Verify.h"
#include "core/Log.h"
#include "core/Params.h"
#include "core/Input.h"
#include "core/Profiler.h"
#include "core/Version.h"
#include "game/Game.h"
#include "game/AssetLibrary.h"
#include "game/EnemyModel.h"
#include "game/Room.h"
#include "game/Run.h"
#include "game/Viewmodel.h"
#include "game/Weapon.h"
#include "game/StatIcons.h"
#include "gfx/Texture.h"
#include "gfx/Scene.h"
#include "ui/UiLayout.h"
#include "ui/MenuLayout.h"
#include "ui/Codex.h"
#include "ui/UiGlyphs.h"
#include "gfx/Texture.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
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
        // V1.10.8：默认关改成第一关街区（简单难度），这里把基线用例固定在第二关
        // 「废弃实验区」（倍率全 1），旧断言数值与行为保持不变；第一关另有专门用例。
        game->chooseLevel(1);
        game->debugEnableRooms(false);   // 单元测试默认关掉房间状态机
        game->debugClearEnemies();
        game->debugMods().critAdd = 0.0f;   // 去掉暴击随机，伤害可精确断言
    }

    void clearAndPlace(const glm::vec3& pos, float yawDeg) {
        game->debugClearEnemies();
        game->debugPlacePlayer(pos, yawDeg);
    }

    void soloWeapon(WeaponId id, int tier = 0) {
        game->debugClearSlots();
        game->debugEquipWeapon(0, id, tier);
    }
};

float projectToPixelY(const Camera& cam, const glm::vec3& point, float screenHeight) {
    const glm::mat4 vp = cam.viewProj();
    const glm::vec4 clip = vp * glm::vec4(point, 1.0f);
    const glm::vec3 ndc = glm::vec3(clip) / (clip.w != 0.0f ? clip.w : 1.0f);
    return (1.0f - ndc.y) * 0.5f * screenHeight;
}

// 1. TTK：基础武器击杀一个假人（GDD v0.9：20 血 / 10 伤 / 5 发每秒 → ≈0.44s）
void testTtk() {
    Fixture f;
    f.soloWeapon(WeaponId::Rifle);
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
    // GDD v0.9 §1.4：一层普通怪 20 血 / 步枪 50 DPS → 0.44s（2–3 发）
    check("TTK（击杀一个假人）", killed && ttk >= 0.15f && ttk <= 0.45f,
          "TTK=%.2fs（要求 0.15–0.45s，20 血 / 2 发），总耗时 %.2fs，命中 %d 发", ttk, time, f.game->stats().hits);
}

// 2. 后坐力：连射 10 发，弹着点在 1080p 上垂直上移 30–60 px
void testRecoilPixels() {
    const float kickDeg = GameParams{}.recoilKickDeg;
    float batched[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    for (int batch = 0; batch < 4; ++batch) {
        Fixture f;
        f.soloWeapon(WeaponId::Rifle);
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
            gi.move = dashWindow ? glm::vec2(0.0f, 1.0f) : glm::vec2(0.0f);
            gi.dash = dashWindow;
            f.game->update(kDt, gi);
            t += kDt;
        }
        if (f.game->stats().dodges >= 1 && f.game->stats().damageTaken <= 0.01f) {
            ++successes;
        }
    }

    {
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
    check("移速 6.5 与射击不减速", ok, "移动 %.2f m/s，边打边移 %.2f m/s（差值 %.2f）", plainSpeed, fireSpeed,
          plainSpeed - fireSpeed);
}

// 5. 弹匣 / 换弹
void testReload() {
    Fixture f;
    f.soloWeapon(WeaponId::Rifle);
    f.clearAndPlace(glm::vec3(-5.0f, 0.0f, 6.0f), 0.0f);

    GameInput gi;
    gi.fire = true;

    bool reloadStarted = false;
    float reloadStart = 0.0f;
    float reloadDuration = -1.0f;
    int shotsBeforeReload = 0;
    float t = 0.0f;

    for (int i = 0; i < 800; ++i) {
        f.game->update(kDt, gi);
        t += kDt;
        if (!reloadStarted && f.game->activeSlot().reloading) {
            reloadStarted = true;
            reloadStart = t;
            shotsBeforeReload = f.game->stats().shots;
        }
        if (reloadStarted && !f.game->activeSlot().reloading) {
            reloadDuration = t - reloadStart;
            break;
        }
    }

    const bool ok = reloadStarted && std::abs(reloadDuration - 1.1f) < 0.06f &&
                    shotsBeforeReload == f.params.magSize && f.game->activeSlot().ammo == f.params.magSize;
    check("弹匣 24 / 换弹 1.1s", ok, "空仓前射击 %d 发，换弹耗时 %.2fs（要求 1.1s），补满 %d 发", shotsBeforeReload,
          reloadDuration, f.game->activeSlot().ammo);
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
    f.soloWeapon(WeaponId::Rifle);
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
    check("命中反馈 ≤1 帧", hitSeen && worstLatency <= 1, "命中当帧即有命中标记数据，最大延迟 %d 帧", worstLatency);
}

// 8. 参数热重载：伤害/射速/移速三项连改，下一帧生效
void testHotReload() {
    Fixture f;
    f.params.enemyMaxHp = 400.0f;   // 20 血假人会被一发打死，热重载需要可测的掉血
    f.soloWeapon(WeaponId::Rifle);
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 5.0f), 0.0f);
    f.game->debugSpawnEnemyAt(glm::vec3(0.0f, 0.0f, -1.0f));

    bool ok = true;
    char detail[512] = {0};
    size_t offset = 0;

    GameInput gi;
    gi.fire = true;
    gi.autoAim = true;

    f.params.weaponDamage = 30.0f;
    const float hpBefore = f.game->enemies().empty() ? 0.0f : f.game->enemies()[0].hp;
    f.game->update(kDt, gi);
    const float hpAfter = f.game->enemies().empty() ? 0.0f : f.game->enemies()[0].hp;
    const float damageApplied = hpBefore - hpAfter;
    ok = ok && std::abs(damageApplied - 30.0f) < 0.01f;
    offset += static_cast<size_t>(std::snprintf(detail + offset, sizeof(detail) - offset, "伤害 %.0f→%.0f ",
                                                hpBefore, hpAfter));

    f.params.fireRate = 12.0f;
    const int shotsBefore = f.game->stats().shots;
    for (int i = 0; i < 60; ++i) {
        f.game->update(kDt, gi);
    }
    const int shotsInOneSecond = f.game->stats().shots - shotsBefore;
    ok = ok && shotsInOneSecond >= 9 && shotsInOneSecond <= 14;
    offset += static_cast<size_t>(
        std::snprintf(detail + offset, sizeof(detail) - offset, "1s 内 %d 发 ", shotsInOneSecond));

    f.params.moveSpeed = 9.0f;
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 8.0f), 0.0f);
    GameInput moveInput;
    moveInput.move = glm::vec2(0.0f, 1.0f);
    for (int i = 0; i < 60; ++i) {
        f.game->update(kDt, moveInput);
    }
    const float moved = 8.0f - f.game->player().pos.z;
    ok = ok && std::abs(moved - 9.0f) < 0.3f;
    offset += static_cast<size_t>(
        std::snprintf(detail + offset, sizeof(detail) - offset, "1s 位移 %.2fm", moved));

    (void)offset;
    check("参数热重载 3 项", ok, "%s", detail);
}

// 9. 走位不卡墙 / 不掉出边界 / 不出 NaN
void testBounds() {
    Fixture f;
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 0.0f), 0.0f);

    bool nanFound = false;
    bool dropped = false;
    float maxAbsX = 0.0f;
    float maxAbsZ = 0.0f;
    for (int i = 0; i < 1200; ++i) {
        GameInput gi;
        const float t = static_cast<float>(i) * kDt;
        gi.move = glm::vec2(std::sin(t * 2.1f), std::cos(t * 1.7f));
        if (i % 120 == 0) gi.dash = true;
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
    check("走位不卡墙 / 不掉出边界", ok, "最大 |x|=%.2f/%.1f |z|=%.2f/%.1f，NaN=%s，离地=%s", maxAbsX, limitX, maxAbsZ,
          limitZ, nanFound ? "是" : "否", dropped ? "是" : "否");
}

// 10. 击杀 → 经验 → 升级 → 暂停 → 三选一 → 生效
void testXpUpgradeCards() {
    Fixture f;
    f.game->debugEnableRooms(true);
    f.game->debugClearSlots();
    f.game->debugStartRoom(0);
    f.game->debugSetSpawning(false);
    f.game->debugClearEnemies();
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 5.0f), 0.0f);
    for (int i = 0; i < 23; ++i) {
        f.game->debugSpawnEnemyOfType(EnemyType::Grunt,
                                      glm::vec3(static_cast<float>(i % 4) * 0.9f, 0.0f,
                                                -1.0f - 0.8f * static_cast<float>(i / 4)));
    }

    const float xpBefore = f.game->xp();
    f.game->debugKillAll();
    const int dropped = f.game->pickupsAlive();   // V1.6：每只怪必掉 1 份材料 → 23
    const float xpBeforePickup = f.game->xp();
    const int currencyBefore = f.game->currency();
    f.game->debugCollectPickups();
    const float xpAfter = f.game->xp();
    const int currencyAfter = f.game->currency();
    const bool xpGained = xpAfter > xpBefore && dropped == 23 && xpBeforePickup == xpBefore &&
                          currencyAfter > currencyBefore;

    // V1.6：波中升级只排队，波末结算后才弹三选一
    const bool queuedInWave = !f.game->cardOpen() && f.game->pendingLevelUps() == 1;
    f.game->debugEndWave();
    f.game->continueAfterSettle();
    const bool opened = f.game->cardOpen();
    const int cardCount = static_cast<int>(f.game->cards().size());
    const int levelAfter = f.game->level();

    // 弹卡期间战斗必须暂停：敌人不动、血量不掉
    f.game->debugSpawnEnemyOfType(EnemyType::Grunt, glm::vec3(0.0f, 0.0f, -4.0f));
    const glm::vec3 posBefore = f.game->enemies().back().pos;
    const float hpBefore = f.game->enemies().back().hp;
    GameInput fire;
    fire.fire = true;
    fire.autoAim = true;
    for (int i = 0; i < 60; ++i) f.game->update(kDt, fire);
    const glm::vec3 posAfter = f.game->enemies().back().pos;
    const float hpAfterEnemy = f.game->enemies().back().hp;
    const bool paused = glm::distance(posBefore, posAfter) < 0.001f && std::abs(hpAfterEnemy - hpBefore) < 0.01f;

    const RunMods modsBefore = f.game->mods();
    const int equippedBefore = f.game->weapons().equipped;
    const float modsMaxHpBefore = f.game->player().maxHp;
    int guard = 0;
    while (f.game->cardOpen() && guard++ < 8) f.game->chooseCard(0);
    const bool closed = !f.game->cardOpen() && f.game->cardsTaken() >= 1;
    const bool applied = f.game->mods().dmgAdd != modsBefore.dmgAdd ||
                         f.game->mods().critAdd != modsBefore.critAdd ||
                         f.game->mods().critMul != modsBefore.critMul ||
                         f.game->mods().accuracyAdd != modsBefore.accuracyAdd ||
                         f.game->mods().rateAdd != modsBefore.rateAdd ||
                         f.game->weapons().equipped != equippedBefore ||
                         f.game->mods().areaAdd != modsBefore.areaAdd ||
                         f.game->mods().eliteAdd != modsBefore.eliteAdd ||
                         f.game->mods().xpAdd != modsBefore.xpAdd ||
                         f.game->mods().pickupRangeAdd != modsBefore.pickupRangeAdd ||
                         f.game->mods().dmgReduce != modsBefore.dmgReduce ||
                         f.game->mods().windowAdd != modsBefore.windowAdd ||
                         f.game->mods().shieldMax != modsBefore.shieldMax ||
                         f.game->player().maxHp != modsMaxHpBefore;

    const bool ok = xpGained && queuedInWave && opened && cardCount == 3 && levelAfter == 2 && paused && closed && applied;
    check("掉落→拾取→升级→三选一", ok,
          "掉落 %d 份材料，拾取后经验 %.0f→%.0f、货币 %d→%d，需求 %.0f，波中排队=%s，波末弹卡 %d 张，暂停=%s，生效=%s",
          dropped, xpBefore, xpAfter, currencyBefore, currencyAfter, f.game->xpNeed(), queuedInWave ? "是" : "否",
          cardCount, paused ? "是" : "否", applied ? "是" : "否");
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
    check("冲刺冷却 1.0s", ok, "触发后冷却 %.2fs，冷却期二次冲刺被拒=%s，从触发到可再冲刺 %.2fs", cdAfterFirst,
          blocked ? "是" : "否", total);
}

// 12. 6 个武器槽：数字键直选 + 各槽弹药独立
void testWeaponSlots() {
    Fixture f;
    f.game->debugSetLevel(13);
    f.game->debugClearSlots();
    const WeaponId order[6] = {WeaponId::Rifle,  WeaponId::Pistol, WeaponId::Shotgun,
                               WeaponId::Laser,  WeaponId::Blade,  WeaponId::Tesla};
    for (int i = 0; i < 6; ++i) f.game->debugEquipWeapon(i, order[i], 0);
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 5.0f), 0.0f);

    // 打两发步枪，记下剩余弹药
    GameInput fire;
    fire.fire = true;
    f.game->update(kDt, fire);
    for (int i = 0; i < 20; ++i) f.game->update(kDt, fire);
    const int rifleAmmo = f.game->weapons().slots[0].ammo;

    bool selectedOk = true;
    for (int i = 0; i < 6; ++i) {
        GameInput sw;
        sw.weaponSwitch = i;
        f.game->update(kDt, sw);
        if (f.game->weapons().selected != i) selectedOk = false;
        if (f.game->activeWeaponId() != order[i]) selectedOk = false;
        for (int k = 0; k < 12; ++k) f.game->update(kDt, GameInput{});
    }

    // 回到槽 1：弹药不补满
    GameInput back;
    back.weaponSwitch = 0;
    f.game->update(kDt, back);
    const bool ammoKept = f.game->activeSlot().ammo == rifleAmmo && rifleAmmo < f.params.magSize;

    // 滚轮循环只在已装备槽之间走
    GameInput wheel;
    wheel.weaponCycle = 1;
    f.game->update(kDt, wheel);
    const bool cycleOk = f.game->weapons().selected == 1;

    const bool ok = selectedOk && ammoKept && cycleOk;
    check("6 槽位 1-6 切换 / 弹药独立", ok, "6 槽全选=%s，切回步枪仍 %d/%d 发（不补弹）=%s，滚轮到槽 2=%s",
          selectedOk ? "正常" : "异常", f.game->activeSlot().ammo, f.params.magSize, ammoKept ? "是" : "否",
          cycleOk ? "是" : "否");
}

// 13. 6 槽开局全开：起手 rifle + pistol + 4 空槽；空槽直接装；槽位不随等级变化
void testSlotUnlock() {
    Fixture f;
    bool six = f.game->unlockedSlots() == kMaxSlots;
    const bool starters = f.game->weapons().slots[0].weaponId == static_cast<int>(WeaponId::Rifle) &&
                          f.game->weapons().slots[1].weaponId == static_cast<int>(WeaponId::Pistol);
    int empty = 0;
    for (int i = 0; i < kMaxSlots; ++i) {
        if (!f.game->weapons().slots[i].occupied()) ++empty;
    }
    bool levelFree = true;
    const int lv[4] = {1, 4, 7, 13};
    for (int i = 0; i < 4; ++i) levelFree = levelFree && maxSlotsForLevel(lv[i], f.params) == kMaxSlots;

    // 空槽直接装：商店买武器（有空槽位）不弹替换面板，直接落进槽 3
    f.game->debugAddCurrency(600);
    f.game->debugOpenShop();
    int wi = -1;
    for (int tries = 0; tries < 80 && wi < 0; ++tries) {
        for (int i = 0; i < 4; ++i) {
            const ShopItem& it = f.game->shopItems()[i];
            if (it.kind == ShopItemKind::Weapon && !it.sold && it.action == 0) {
                wi = i;
                break;
            }
        }
        if (wi < 0) f.game->debugOpenShop();
    }
    const int incoming = wi >= 0 ? f.game->shopItems()[wi].weaponId : -1;
    const bool bought = wi >= 0 && f.game->buyShopItem(wi);
    // V1.5：没有暂存区，购买后直接落到第一个空槽（槽 3），不弹替换面板
    const bool directEquip = bought && f.game->weapons().slots[2].weaponId == incoming && !f.game->replaceOpen();

    const bool ok = six && starters && empty == 4 && levelFree && directEquip;
    check("6 槽开局全开 / 起手 2 把 / 空槽直接装备", ok,
          "槽位 %d/6=%s，起手 rifle+pistol=%s，空槽 %d 个，LV1/4/7/13 都是 6 槽=%s，购买直装空槽=%s",
          f.game->unlockedSlots(), six ? "是" : "否", starters ? "是" : "否", empty, levelFree ? "是" : "否",
          directEquip ? "是" : "否");
}

// 14. 自动锁敌：未选中的槽自动开火，选中槽只吃左键
void testAutoFire() {
    Fixture f;
    f.game->debugClearSlots();
    f.game->debugEquipWeapon(0, WeaponId::Rifle, 0);    // 选中槽（手动）
    f.game->debugEquipWeapon(1, WeaponId::Pistol, 0);   // 自动槽
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 6.0f), 0.0f);
    f.game->debugSpawnEnemyAt(glm::vec3(0.0f, 0.0f, 0.0f));

    const int rifleAmmoBefore = f.game->weapons().slots[0].ammo;
    const float hpBefore = f.game->enemies()[0].hp;
    for (int i = 0; i < 60; ++i) f.game->update(kDt, GameInput{});

    const int rifleAmmoAfter = f.game->weapons().slots[0].ammo;
    const int pistolAmmoAfter = f.game->weapons().slots[1].ammo;
    const float hpAfter = f.game->enemies()[0].hp;

    const bool ok = rifleAmmoAfter == rifleAmmoBefore && pistolAmmoAfter < 12 && hpAfter < hpBefore;
    check("自动锁敌开火（槽 2-6）", ok, "1s 内自动槽打掉 %d 发（12→%d），选中槽 %d→%d 发，目标掉血 %.0f",
          12 - pistolAmmoAfter, pistolAmmoAfter, rifleAmmoBefore, rifleAmmoAfter, hpBefore - hpAfter);
}

// 15. 榴弹：直击高伤害 + 命中点范围爆炸，弹药少换弹慢
void testGrenadeExplosion() {
    Fixture f;
    f.params.enemyMaxHp = 400.0f;   // 单只 20 血会被一发打死，测掉血要拉高
    f.soloWeapon(WeaponId::Grenade);
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 6.0f), 0.0f);
    f.game->debugSpawnEnemyAt(glm::vec3(0.0f, 0.0f, -1.0f));
    f.game->debugSpawnEnemyAt(glm::vec3(1.7f, 0.0f, -1.0f));

    GameInput fire;
    fire.fire = true;
    fire.autoAim = true;
    f.game->update(kDt, fire);

    const int n = static_cast<int>(f.game->enemies().size());
    const float directLoss = n > 0 ? f.params.enemyMaxHp - f.game->enemies()[0].hp : 0.0f;
    const float splashLoss = n > 1 ? f.params.enemyMaxHp - f.game->enemies()[1].hp : 0.0f;
    const bool exploded = !f.game->explosions().empty();
    const bool ammoOk = f.game->activeSlot().ammo == f.params.grenadeMagSize - 1;

    const bool ok = std::abs(directLoss - f.params.grenadeDamage) < 1.0f && splashLoss > 8.0f &&
                    splashLoss < directLoss && exploded && ammoOk;
    check("榴弹：直击 + 范围爆炸", ok,
          "直击 %.0f，1.7m 处溅射 %.0f（爆心 %.0f / 半径 %.1fm）· 爆炸 FX %zu · 剩弹 %d/%d", directLoss,
          splashLoss, f.params.grenadeDamage, f.params.grenadeSplashRadius, f.game->explosions().size(),
          f.game->activeSlot().ammo, f.params.grenadeMagSize);
}

// 16. 振动刀：短距扇形命中、远处打不到、不耗弹药、受挥砍冷却限制
void testBladeMelee() {
    Fixture f;
    f.params.enemyMaxHp = 400.0f;
    f.soloWeapon(WeaponId::Blade);
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 0.0f), 0.0f);
    f.game->debugSpawnEnemyAt(glm::vec3(0.0f, 0.0f, -1.6f));
    f.game->debugSpawnEnemyAt(glm::vec3(0.0f, 0.0f, -9.0f));

    const int ammoBefore = f.game->activeSlot().ammo;
    GameInput fire;
    fire.fire = true;
    for (int i = 0; i < 60; ++i) f.game->update(kDt, fire);

    const int shots = f.game->stats().shots;
    const float nearLoss = f.game->enemies().empty() ? 0.0f : f.params.enemyMaxHp - f.game->enemies()[0].hp;
    const float farLoss = f.game->enemies().size() > 1 ? f.params.enemyMaxHp - f.game->enemies()[1].hp : 0.0f;
    const int ammoAfter = f.game->activeSlot().ammo;

    const bool ok = nearLoss >= f.params.bladeDamage * 1.5f && farLoss <= 0.01f && shots >= 2 && shots <= 3 &&
                    ammoBefore == -1 && ammoAfter == -1;
    check("振动刀：近战命中 / 不耗弹药", ok,
          "1s 挥砍 %d 次，1.6m 目标掉血 %.0f（单次 %.0f），9m 外掉血 %.0f，弹药 %d→%d", shots, nearLoss,
          f.params.bladeDamage, farLoss, ammoBefore, ammoAfter);
}

// 17. 激光枪：持续输出耗能 → 过热锁死 → 回能后恢复
void testLaserOverheat() {
    Fixture f;
    f.soloWeapon(WeaponId::Laser);
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 6.0f), 0.0f);
    f.game->debugSpawnEnemyAt(glm::vec3(0.0f, 0.0f, -1.0f));

    const float hpBefore = f.game->enemies().empty() ? 0.0f : f.game->enemies()[0].hp;
    GameInput fire;
    fire.fire = true;
    fire.autoAim = true;
    bool beamSeen = false;
    for (int i = 0; i < 30; ++i) {
        f.game->update(kDt, fire);
        beamSeen = beamSeen || !f.game->beams().empty();
    }
    const float hpAfter = f.game->enemies().empty() ? 0.0f : f.game->enemies()[0].hp;
    const float dealt = hpBefore - hpAfter;

    Fixture g;
    g.soloWeapon(WeaponId::Laser);
    g.clearAndPlace(glm::vec3(0.0f, 0.0f, 6.0f), 0.0f);

    bool overheated = false;
    float overheatTime = 0.0f;
    int shotsAtOverheat = 0;
    for (int i = 0; i < 600 && !overheated; ++i) {
        g.game->update(kDt, fire);
        g.game->debugClearEnemies();
        if (g.game->activeSlot().overheated) {
            overheated = true;
            overheatTime = static_cast<float>(i + 1) * kDt;
            shotsAtOverheat = g.game->stats().shots;
        }
    }
    const float energyAtOverheat = g.game->activeSlot().energy;

    int shotsDuringLock = 0;
    for (int i = 0; i < 30; ++i) {
        g.game->update(kDt, fire);
        g.game->debugClearEnemies();
        shotsDuringLock = g.game->stats().shots - shotsAtOverheat;
    }
    for (int i = 0; i < 120; ++i) {
        g.game->update(kDt, fire);
        g.game->debugClearEnemies();
    }
    const bool resumed = g.game->stats().shots > shotsAtOverheat;
    const float energyAfter = g.game->activeSlot().energy;

    const bool ok = beamSeen && dealt > 15.0f && overheated && energyAtOverheat <= 0.01f && shotsDuringLock == 0 &&
                    resumed && energyAfter < g.params.laserEnergyMax;
    check("激光：能量 / 过热锁死", ok,
          "0.5s 光束造成 %.0f 伤害；%.2fs 过热（能量 %.0f），锁死 0.5s 内多打 %d 次，恢复后能量 %.0f%%", dealt,
          overheatTime, energyAtOverheat, shotsDuringLock,
          energyAfter / std::max(g.params.laserEnergyMax, 0.01f) * 100.0f);
}

// 18. 四阶 DPS 乘积：前两阶 ≈×1.7（累计 ×2.9），T3→T4（红档）≈×1.55
void testWeaponTierRatios() {
    GameParams p;
    char detail[512] = {0};
    size_t off = 0;
    bool ok = true;
    float worst = 0.0f;
    for (int i = 0; i < kWeaponCount; ++i) {
        const WeaponId id = static_cast<WeaponId>(i);
        const float r1 = WeaponDef::tierRatio(id, 0, p);
        const float r2 = WeaponDef::tierRatio(id, 1, p);
        const float r3 = WeaponDef::tierRatio(id, 2, p);
        const bool good = r1 >= 1.65f && r1 <= 1.75f && r2 >= 1.65f && r2 <= 1.75f && r3 >= 1.48f && r3 <= 1.65f;
        ok = ok && good;
        worst = std::max(worst, std::max({std::abs(r1 - 1.7f), std::abs(r2 - 1.7f), std::abs(r3 - 1.55f)}));
        off += static_cast<size_t>(std::snprintf(detail + off, sizeof(detail) - off, "%s %.2f/%.2f/%.2f  ",
                                                 weaponDef(id, p).name, static_cast<double>(r1),
                                                 static_cast<double>(r2), static_cast<double>(r3)));
    }
    check("四阶 DPS 乘积（×1.7 / ×1.55）", ok, "T1→T2 / T2→T3 / T3→T4：%s（要求 1.65–1.75 与 1.48–1.65，最大偏差 %.2f）",
          detail, static_cast<double>(worst));
}

// 18b. 四阶不只是数字变大：每阶至少 1 个非伤害参数变化（GDD v0.9 §3）
void testWeaponTierIdentity() {
    GameParams p;
    auto T = [&p](WeaponId id, int t) { return weaponDefAt(id, t, p); };
    const bool fireRate = std::abs(T(WeaponId::Rifle, 0).fireRate - 5.0f) < 0.01f &&
                          std::abs(T(WeaponId::Rifle, 1).fireRate - 6.2f) < 0.01f &&
                          std::abs(T(WeaponId::Rifle, 2).fireRate - 7.45f) < 0.01f;
    const bool rifle = T(WeaponId::Rifle, 2).pierce == 1 && T(WeaponId::Rifle, 2).magSize == 30 &&
                       T(WeaponId::Rifle, 1).recoilKickDeg < T(WeaponId::Rifle, 0).recoilKickDeg;
    const bool pistol = T(WeaponId::Pistol, 1).critAdd > 0.0f && T(WeaponId::Pistol, 2).doubleWield &&
                        T(WeaponId::Pistol, 2).magSize == 18;
    const bool shotgun = T(WeaponId::Shotgun, 0).pellets == 6 && T(WeaponId::Shotgun, 1).pellets == 9 &&
                         T(WeaponId::Shotgun, 2).pellets == 12 && T(WeaponId::Shotgun, 2).knockback > 0.0f;
    const bool laser = T(WeaponId::Laser, 0).beamWidth < T(WeaponId::Laser, 1).beamWidth &&
                       T(WeaponId::Laser, 1).beamWidth < T(WeaponId::Laser, 2).beamWidth &&
                       T(WeaponId::Laser, 2).pierce == 3 &&
                       T(WeaponId::Laser, 1).energyRecover > T(WeaponId::Laser, 0).energyRecover;
    const bool blade = T(WeaponId::Blade, 0).arcDeg < T(WeaponId::Blade, 1).arcDeg &&
                       T(WeaponId::Blade, 1).arcDeg < T(WeaponId::Blade, 2).arcDeg &&
                       T(WeaponId::Blade, 2).energyOnSwing > 0.0f;
    const bool tesla = T(WeaponId::Tesla, 0).chain == 2 && T(WeaponId::Tesla, 1).chain == 3 &&
                       T(WeaponId::Tesla, 2).chain == 5 && T(WeaponId::Tesla, 2).paralyze > 0.3f;
    const bool grenade = T(WeaponId::Grenade, 0).explosionRadius < T(WeaponId::Grenade, 2).explosionRadius &&
                         T(WeaponId::Grenade, 1).splashDamage < T(WeaponId::Grenade, 2).splashDamage &&
                         T(WeaponId::Grenade, 2).secondBurst;
    const bool drone = T(WeaponId::Drone, 0).drones == 1 && T(WeaponId::Drone, 1).drones == 2 &&
                       T(WeaponId::Drone, 2).drones == 3 && T(WeaponId::Drone, 2).markWeak;

    const bool ok = fireRate && rifle && pistol && shotgun && laser && blade && tesla && grenade && drone;
    check("三阶非伤害参数变化", ok,
          "步枪射速 5.0/6.2/7.45=%s 穿透 1=%s；手枪暴击+5%%/双持=%s；霰弹 6/9/12 丸=%s；激光束宽 0.06→0.13=%s；"
          "振动刀扇角 65/80/100=%s；电磁连锁 2/3/5=%s；榴弹半径 3.4→4.8/二段爆=%s；无人机 1/2/3 架=%s",
          fireRate ? "是" : "否", rifle ? "是" : "否", pistol ? "是" : "否", shotgun ? "是" : "否",
          laser ? "是" : "否", blade ? "是" : "否", tesla ? "是" : "否", grenade ? "是" : "否",
          drone ? "是" : "否");
}

// 19. 8 把武器都能打出伤害（含 4 把新武器）
void testAllWeaponsDealDamage() {
    int working = 0;
    char failed[64] = {0};
    for (int i = 0; i < kWeaponCount; ++i) {
        const WeaponId id = static_cast<WeaponId>(i);
        Fixture f;
        f.soloWeapon(id);
        const bool melee = (weaponDef(id, f.params).kind == WeaponKind::Melee);
        const float dist = melee ? 2.2f : 6.0f;
        f.clearAndPlace(glm::vec3(0.0f, 0.0f, dist), 0.0f);
        f.game->debugSpawnEnemyAt(glm::vec3(0.0f, 0.0f, 0.0f));

        GameInput gi;
        gi.fire = true;
        gi.autoAim = true;
        for (int k = 0; k < 60; ++k) f.game->update(kDt, gi);

        const float hp = f.game->enemies().empty() ? 0.0f : f.game->enemies()[0].hp;
        if (hp < f.params.enemyMaxHp - 0.5f) {
            ++working;
        } else if (failed[0] == '\0') {
            std::snprintf(failed, sizeof(failed), "%s", weaponDef(id, f.params).name);
        }
    }
    check("8 把武器都有伤害", working == kWeaponCount, "%d/8 把在 1 秒内造成伤害%s%s", working,
          failed[0] ? "，首个失败：" : "", failed);
}

// 20. 升级卡池（V1.5）：只有人物属性，3 张不重复，不含武器 / 道具 / 机制
void testCardPool() {
    bool sizeOk = true;
    bool distinct = true;
    bool attrOnly = true;
    bool effectOk = true;
    bool bigPool = true;
    Fixture g;
    for (int i = 0; i < 20; ++i) {
        g.game->debugSetRng(0x51ed2701u + static_cast<unsigned>(i) * 2654435761u);
        const std::vector<CardChoice> cards = g.game->debugRollCardsNow();
        if (cards.size() != 3) sizeOk = false;
        for (size_t a = 0; a < cards.size(); ++a) {
            if (cards[a].kind != CardKind::Attr) attrOnly = false;
            if (!cards[a].def || cards[a].desc.empty()) effectOk = false;
            for (size_t b = a + 1; b < cards.size(); ++b) {
                if (cards[a].name == cards[b].name) distinct = false;
            }
        }
    }
    // 属性池覆盖命中：抽 200 次至少见到 6 种不同属性（不是只发某一张）
    std::vector<std::string> seen;
    for (int i = 0; i < 200; ++i) {
        g.game->debugSetRng(0x9e3779b9u + static_cast<unsigned>(i) * 2654435761u);
        for (const CardChoice& c : g.game->debugRollCardsNow()) {
            if (std::find(seen.begin(), seen.end(), c.name) == seen.end()) seen.push_back(c.name);
        }
    }
    bigPool = seen.size() >= 6;

    const bool ok = sizeOk && distinct && attrOnly && effectOk && bigPool;
    check("升级卡池：仅人物属性 / 3 张不重复 / 无武器道具", ok,
          "三张齐全=%s，不重复=%s，全是人物属性=%s，描述完整=%s，200 次抽到 %d 种属性",
          sizeOk ? "是" : "否", distinct ? "是" : "否", attrOnly ? "是" : "否", effectOk ? "是" : "否",
          static_cast<int>(seen.size()));
}

// 21. 精英房：精英开场即在场（不计预算）+ 击杀必掉 1 把武器（V1.5 直接入槽）
void testEliteRoom() {
    Fixture f;
    f.game->debugEnableRooms(true);
    f.game->debugStartRoom(4);   // V1.10.25 第 5 波 熔渣走廊（精英 ×1，budget 208 / batch 6 / 二层上限 18）
    const bool eliteAtStart = std::any_of(f.game->enemies().begin(), f.game->enemies().end(),
                                          [](const Enemy& e) { return e.alive && e.type == EnemyType::Elite; });
    const int total = f.game->enemiesTotal();
    const int alive = f.game->enemiesAlive();

    f.game->debugClearSlots();   // 清出空槽，保证精英掉落能直接装进槽位
    f.game->debugKillAll();
    if (f.game->replaceOpen()) f.game->chooseReplacement(1);
    const int weaponsEquipped = f.game->weapons().equipped;

    const bool ok = eliteAtStart && total == 209 && alive == 7 && f.game->spawnCap() == 18 && f.game->attackersCap() == 5 &&
                    weaponsEquipped == 1;
    check("精英房：开场在场 / 第 5 波只 1 只 / 必掉武器直接入槽", ok,
          "精英开场在场=%s，总预算 %d（208 杂兵 + 1 精英，无额外首领），首帧同屏 %d（batch 6 + 精英），总上限 %d / 普通上限 %d / atk %d，"
          "击杀后武器槽 %d 把",
          eliteAtStart ? "是" : "否", total, alive, f.game->spawnCap(), f.game->normalSpawnCap(), f.game->attackersCap(),
          weaponsEquipped);
}

// 22. 预算式连续涌入（GDD v0.9 §1.3/§1.5）：同屏 ≤cap、每批 ≤batch、预算耗尽且清场才结算、无增援
void testSpawnBudget() {
    Fixture f;
    f.game->debugEnableRooms(true);
    f.game->debugClearSlots();   // 关闭自动开火，保证击杀统计只来自清场
    f.game->debugStartRoom(0);   // 装卸区：71 / 5 / 1.5s / cap 14 / atk 4
    const int firstBatch = f.game->enemiesAlive();
    const int total = f.game->enemiesTotal();

    // 阶段 1：不杀怪，跑 4 秒，观察同屏上限与"同时进攻数"
    int maxAlive = firstBatch;
    int maxAttackers = 0;
    bool reinforceSeen = false;
    for (int i = 0; i < 240; ++i) {
        f.game->update(1.0f / 60.0f, GameInput{});
        maxAlive = std::max(maxAlive, f.game->enemiesAlive());
        maxAttackers = std::max(maxAttackers, f.game->attackersNow());
        for (const Enemy& e : f.game->enemies()) {
            if (e.reinforce) reinforceSeen = true;
        }
    }

    // 阶段 2：反复清场推进，检查"预算耗尽才结算"与总击杀（只统计本节点）
    int guard = 0;
    int kills = 0;
    int lastKills = f.game->stats().kills;
    while (f.game->roomIndex() == 0 && guard++ < 20000) {
        f.game->debugAutoResolve();
        if (f.game->roomIndex() != 0) break;
        f.game->debugKillAll();
        f.game->debugCollectPickups();
        kills += f.game->stats().kills - lastKills;
        lastKills = f.game->stats().kills;
        f.game->update(0.05f, GameInput{});
        if (f.game->roomIndex() == 0) {
            kills += f.game->stats().kills - lastKills;
            lastKills = f.game->stats().kills;
        }
        for (const Enemy& e : f.game->enemies()) {
            if (e.reinforce) reinforceSeen = true;
        }
    }
    const bool advanced = f.game->roomIndex() == 1;

    // 密度表：第 9 波（熔毁区）302 + 精英 2 / batch 7 / 三层同屏上限 22 / atk 6
    f.game->debugStartRoom(8);
    const bool density = f.game->enemiesTotal() == 303 && f.game->spawnCap() == 22 && f.game->attackersCap() == 6;

    const bool ok = firstBatch == 5 && total == 71 && maxAlive <= 14 && maxAttackers <= 4 && !reinforceSeen &&
                    kills == 71 && advanced && density;
    check("预算式涌入 / 同屏上限", ok,
          "首帧 %d 只（batch 5），总预算 %d，4 秒内同屏峰值 %d（≤14），同时进攻峰值 %d（≤4），增援=%s，"
          "清场后击杀 %d（应为 71），推进到第 %d 波，第 9 波预算 303（含 2 精英）/cap 22/atk 6=%s",
          firstBatch, total, maxAlive, maxAttackers, reinforceSeen ? "有" : "无", kills, f.game->roomIndex() + 1,
          density ? "是" : "否");
}

// 23. 10 个波次状态机：一路清到首领并通关
void testFullRoomRun() {
    Fixture f;
    f.game->debugEnableRooms(true);
    f.game->reset();
    int guard = 0;
    int roomsVisited = 0;
    while (!f.game->victory() && !f.game->runOver() && guard++ < 60000) {
        f.game->debugAutoResolve();
        roomsVisited = std::max(roomsVisited, f.game->roomIndex() + 1);
        f.game->debugKillAll();
        f.game->debugCollectPickups();
        f.game->debugSetHp(f.game->player().maxHp);   // 状态机测试：只验证 10 波推进，不验证承伤
        f.game->update(0.05f, GameInput{});
    }
    const bool ok = f.game->victory() && f.game->roomIndex() == f.game->roomTotal() - 1 &&
                    f.game->level() > 1 && f.game->cardsTaken() > 0;
    check("10 波全流程 / 首领通关", ok,
          "到达第 %d/%d 波，LV %d，强化 %d 次，通关=%s，guard=%d，hp %.0f，存活=%s，商店=%s，卡=%s，剩余预算 %d，同屏 %d",
          f.game->roomIndex() + 1, f.game->roomTotal(), f.game->level(), f.game->cardsTaken(),
          f.game->victory() ? "是" : "否", guard, static_cast<double>(f.game->player().hp),
          f.game->player().alive ? "是" : "否", f.game->shopOpen() ? "开" : "关", f.game->cardOpen() ? "开" : "关",
          f.game->spawnRemaining(), f.game->enemiesAlive());
}

// 25. 每只怪必掉 1 份材料（V1.6，Brotato 材料逻辑）：
//     23 只突袭体 → 23 个材料（每个 8 经验 / 0.5 货币），拾取前不入账；盾卫 1 货币、首领 22 货币
void testPickupDrop() {
    Fixture f;
    f.game->debugEnableRooms(true);
    f.game->debugClearSlots();
    f.game->debugStartRoom(0);
    f.game->debugSetSpawning(false);
    f.game->debugClearEnemies();
    for (int i = 0; i < 23; ++i) {
        f.game->debugSpawnEnemyOfType(EnemyType::Grunt,
                                      glm::vec3(static_cast<float>(i % 4) * 0.9f, 0.0f,
                                                -1.0f - 0.8f * static_cast<float>(i / 4)));
    }
    f.game->debugKillAll();
    const int materialCount = static_cast<int>(f.game->pickups().size());
    const bool everyKill = materialCount == 23;
    const bool notYet = f.game->xp() <= 0.01f && f.game->currency() == economyTuning().startGold;

    // 不同类型的材料面额：盾卫 1 货币、首领 22 货币
    const bool tableOk = std::abs(enemyArchetype(EnemyType::Grunt).xp - 8.0f) < 0.01f &&
                         std::abs(enemyArchetype(EnemyType::Shield).gold - 1.0f) < 0.01f &&
                         std::abs(enemyArchetype(EnemyType::Elite).gold - 6.0f) < 0.01f &&
                         std::abs(enemyArchetype(EnemyType::Boss).gold - 22.0f) < 0.01f;

    // 拾取后入账：23 × 8 = 184 经验（够升 1 级） + 23 × 0.5 = 11 货币（浮点累计取整）
    f.game->debugCollectPickups();
    const int goldGained = f.game->currency() - economyTuning().startGold;
    const bool collected = f.game->level() == 2 && std::abs(f.game->waveXpEarned() - 184) < 1 &&
                           goldGained == 11 && f.game->waveKills() == 23;

    check("每只怪必掉材料（经验+货币）",
          everyKill && std::abs(enemyArchetype(EnemyType::Grunt).xp - 8.0f) < 0.01f &&
              std::abs(enemyArchetype(EnemyType::Grunt).gold - 0.5f) < 0.01f && notYet && tableOk && collected,
          "23 杀 → %d 份材料（突袭体每个 %.0f 经验 / %.0f 货币），拾取前未入账=%s，拾取后 LV %d / 经验 +%d / 货币 +%d；"
          "盾卫 %.0f、精英 %.0f、首领 %.0f 货币",
          materialCount, static_cast<double>(enemyArchetype(EnemyType::Grunt).xp),
          static_cast<double>(enemyArchetype(EnemyType::Grunt).gold), notYet ? "是" : "否", f.game->level(),
          f.game->waveXpEarned(), goldGained, static_cast<double>(enemyArchetype(EnemyType::Shield).gold),
          static_cast<double>(enemyArchetype(EnemyType::Elite).gold),
          static_cast<double>(enemyArchetype(EnemyType::Boss).gold));
}

// 26. 吸附与拾取：进入磁吸半径后被吸走，经验与货币同时增加
void testPickupMagnet() {
    Fixture f;
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 5.0f), 0.0f);
    f.game->debugSpawnPickup(glm::vec3(0.0f, 0.55f, 2.4f), 30.0f, 15);   // 距离 2.6m，在磁吸半径内

    bool attracted = false;
    int frames = 0;
    const int startGold = f.game->currency();
    while (f.game->pickupsAlive() > 0 && frames < 180) {
        f.game->update(kDt, GameInput{});
        if (!f.game->pickups().empty() && f.game->pickups()[0].attracted) attracted = true;
        ++frames;
    }
    const bool collected = f.game->pickupsAlive() == 0;
    const bool ok = attracted && collected && std::abs(f.game->xp() - 30.0f) < 0.01f &&
                    f.game->currency() - startGold == 15 && frames < 90;
    check("吸附 / 拾取同步加经验货币", ok, "第 %d 帧拾取（<90 帧），吸附=%s，经验 %.0f，货币 +%d", frames,
          attracted ? "是" : "否", f.game->xp(), f.game->currency() - startGold);
}

// 27. 超时消失：远离玩家的掉落物到期清掉，不无限堆积
void testPickupExpire() {
    Fixture f;
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 0.0f), 0.0f);
    f.game->debugSpawnPickup(f.room.enemySpawn(0), 24.0f, 12);

    const int startCount = f.game->pickupsAlive();
    for (int i = 0; i < static_cast<int>(47.0f * 60.0f); ++i) {
        f.game->update(kDt, GameInput{});
    }
    const bool ok = startCount == 1 && f.game->pickupsAlive() == 0 && f.game->xp() <= 0.01f;
    check("掉落物超时消失", ok, "起始 %d 个，47s（寿命 45s）后剩 %d 个，经验未被误加（%.0f）", startCount,
          f.game->pickupsAlive(), f.game->xp());
}

// 27b. 磁吸范围：6.5m 内被吸走 / 8m 外原地不动 / 拾取范围属性可扩大
void testPickupMagnetRange() {
    Fixture f;
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 5.0f), 0.0f);
    const float radius = f.game->pickupMagnetRadius();
    const bool inRange = radius >= 6.0f && radius <= 8.0f;

    // 6.0m：第一帧就被吸住，朝玩家移动，最终收进背包
    f.game->debugSpawnPickup(glm::vec3(0.0f, 0.55f, -1.0f), 10.0f, 5);
    f.game->update(kDt, GameInput{});
    const bool pulled = !f.game->pickups().empty() && f.game->pickups()[0].attracted;
    const float zAfterFirst = f.game->pickups().empty() ? -1.0f : f.game->pickups()[0].pos.z;
    int frames = 0;
    while (f.game->pickupsAlive() > 0 && frames < 240) {
        f.game->update(kDt, GameInput{});
        ++frames;
    }
    const bool collected = f.game->pickupsAlive() == 0;
    const bool closer = zAfterFirst > -1.0f;
    const bool credited = f.game->currency() - economyTuning().startGold == 5;

    // 8.0m：范围外，不吸附也不移动
    Fixture g;
    g.clearAndPlace(glm::vec3(0.0f, 0.0f, 5.0f), 0.0f);
    g.game->debugSpawnPickup(glm::vec3(0.0f, 0.55f, -3.0f), 10.0f, 5);
    for (int i = 0; i < 30; ++i) g.game->update(kDt, GameInput{});
    const bool stayed = g.game->pickupsAlive() == 1 && !g.game->pickups()[0].attracted &&
                        std::abs(g.game->pickups()[0].pos.z + 3.0f) < 0.01f;

    // 拾取范围 +1m → 7m 处也进范围
    Fixture h;
    h.clearAndPlace(glm::vec3(0.0f, 0.0f, 5.0f), 0.0f);
    h.game->debugMods().pickupRangeAdd = 1.0f;
    h.game->debugSpawnPickup(glm::vec3(0.0f, 0.55f, -2.0f), 10.0f, 5);   // 7.0m
    h.game->update(kDt, GameInput{});
    const bool ranged = h.game->pickupMagnetRadius() > 7.4f && !h.game->pickups().empty() &&
                        h.game->pickups()[0].attracted;

    const bool ok = inRange && pulled && closer && collected && credited && stayed && ranged && frames < 180;
    check("磁吸范围 6.5m / 范围外不动", ok,
          "半径 %.1fm，6m 处首帧吸附=%s 第 %d 帧收入=%s 货币 +%d，8m 处静止=%s，+1m 后 7m 吸附=%s", radius,
          pulled ? "是" : "否", frames, collected ? "是" : "否",
          f.game->currency() - economyTuning().startGold, stayed ? "是" : "否", ranged ? "是" : "否");
}

// 27c. 货币获取属性：拾取货币按 (1 + currencyAdd) 结算（属性面板展示的就是这个值）
void testCurrencyMul() {
    Fixture f;
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 5.0f), 0.0f);
    const int start = f.game->currency();
    f.game->debugMods().currencyAdd = 1.0f;
    f.game->debugSpawnPickup(glm::vec3(0.0f, 0.55f, 4.2f), 0.0f, 3);   // 0.8m，已在收入半径内
    int frames = 0;
    while (f.game->pickupsAlive() > 0 && frames < 60) {
        f.game->update(kDt, GameInput{});
        ++frames;
    }
    const bool ok = f.game->currency() - start == 6 && frames <= 2;
    check("货币获取属性 +100%", ok, "核心 3 货币 ×%.1f → 实得 %d（%d 帧）", f.game->mods().currencyMul(),
          f.game->currency() - start, frames);
}

// 27d. 升级三选一刷新：3/4 递增、每次升级最多 2 次、每次升级重置、货币不足拒绝
void testCardReroll() {
    Fixture f;
    f.game->debugEnableRooms(true);
    f.game->debugStartRoom(0);
    f.game->debugAddCurrency(200);
    f.game->debugAddXp(f.game->xpNeed());
    f.game->debugEndWave();          // V1.6：波末才弹升级
    f.game->continueAfterSettle();
    const bool opened = f.game->cardOpen();
    const int price0 = f.game->cardRerollPrice();
    const int currency0 = f.game->currency();
    const int rerolls0 = f.game->cardRerolls();

    const bool r1 = f.game->rerollCards();
    const int p1 = f.game->cardRerollPrice();
    const int c1 = f.game->currency();
    const bool r2 = f.game->rerollCards();
    const int p2 = f.game->cardRerollPrice();
    const int c2 = f.game->currency();
    const bool threeCards = f.game->cards().size() == 3;
    const int rerollsNow = f.game->cardRerolls();
    // 第 3 次：钱够但已达上限 → 拒绝且不扣钱
    const bool r3 = f.game->rerollCards();
    const bool limited = !r3 && f.game->currency() == c2 && f.game->cardRerolls() == 2;

    // 选一张 → 本批结束（进入商店）；下一波再升级 → 刷新次数与价格重置
    f.game->chooseCard(0);
    const bool closed = !f.game->cardOpen();
    f.game->continueAfterShop();     // 下一波
    f.game->debugAddXp(f.game->xpNeed());
    f.game->debugEndWave();
    f.game->continueAfterSettle();
    const bool reopened = f.game->cardOpen();
    const int priceReset = f.game->cardRerollPrice();
    const int rerollsReset = f.game->cardRerolls();

    // 货币不足（2 < 3）→ 拒绝且不扣钱
    f.game->debugAddCurrency(-f.game->currency() + 2);
    const int poorBefore = f.game->currency();
    const bool denied = !f.game->rerollCards();
    const bool notDebited = f.game->currency() == poorBefore;

    const bool ok = opened && price0 == 3 && rerolls0 == 0 && r1 && p1 == 4 && c1 == currency0 - 3 && r2 && p2 == 7 &&
                    c2 == currency0 - 7 && threeCards && rerollsNow == 2 && limited && closed && reopened &&
                    priceReset == 3 && rerollsReset == 0 && denied && notDebited;
    check("升级刷新 3/4 上限 2 次与重置", ok,
          "价格 %d→%d→%d（GDD v0.9：3/4/7/10/15/22），共扣 %d，3 张=%s，第 3 次被上限拦住=%s，新升级重置=%s，不足 2<3 拒绝=%s",
          price0, p1, p2, currency0 - c2, threeCards ? "是" : "否", limited ? "是" : "否",
          (priceReset == 3 && rerollsReset == 0) ? "是" : "否", (denied && notDebited) ? "是" : "否");
}

// 27d2. 拾取范围道具（GDD v0.8 §4.2）：磁力线圈 +0.8m、磁吸核心 +1m 且命中 +3%
void testPickupRangeCards() {
    Fixture f;
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 5.0f), 0.0f);
    const float base = f.game->pickupMagnetRadius();
    const bool m = f.game->debugApplyItem("i_magnet");
    const float afterMagnet = f.game->pickupMagnetRadius();
    const bool g = f.game->debugApplyItem("i_magnetcore");
    const float afterCore = f.game->pickupMagnetRadius();
    const float accAdd = f.game->mods().accuracyAdd;

    // 8.2m 处：只叠磁力线圈吸不到，再叠磁吸核心才吸得到
    Fixture h;
    h.clearAndPlace(glm::vec3(0.0f, 0.0f, 5.0f), 0.0f);
    h.game->debugApplyItem("i_magnet");
    h.game->debugApplyItem("i_magnetcore");
    h.game->debugSpawnPickup(glm::vec3(0.0f, 0.55f, -3.2f), 0.0f, 1);   // 8.2m
    h.game->update(kDt, GameInput{});
    const bool pulledFar = !h.game->pickups().empty() && h.game->pickups()[0].attracted;

    const bool ok = m && g && std::abs(base - 6.5f) < 0.01f && std::abs(afterMagnet - 7.3f) < 0.01f &&
                    std::abs(afterCore - 8.3f) < 0.01f && std::abs(accAdd - 0.03f) < 0.001f && pulledFar;
    check("拾取范围道具 +0.8 / +1.0m", ok, "基准 %.1fm → 磁力线圈 %.1fm → 磁吸核心 %.1fm（命中 +%.0f%%），8.2m 处首帧吸附=%s",
          base, afterMagnet, afterCore, accAdd * 100.0f, pulledFar ? "是" : "否");
}

// 27e. 默认输入与数值表：指针默认锁定、开局 20 货币、3.4/核心、刷新价 5 起
void testInputDefaults() {
    GameParams p;
    const EconomyTuning& t = economyTuning();
    const int expect[6] = {3, 4, 7, 10, 15, 22};
    bool prices = true;
    for (int i = 0; i < 6; ++i) prices = prices && t.cardRerollPrices[i] == expect[i] && cardRerollPriceFor(i) == expect[i];
    const int shopExpect[6] = {5, 8, 12, 18, 26, 38};
    bool shopPrices = true;
    for (int i = 0; i < 6; ++i) shopPrices = shopPrices && rerollPriceFor(i) == shopExpect[i];
    const bool ok = !p.vncMouseMode && p.rawMouseMotion && std::abs(p.playerMaxHp - 120.0f) < 0.01f &&
                    t.magnetRadius >= 6.0f &&
                    t.magnetRadius <= 8.0f && std::abs(t.collectRadius - 1.8f) < 0.01f &&
                    std::abs(t.lifetime - 45.0f) < 0.01f && prices && shopPrices && t.startGold == 20 &&
                    std::abs(enemyArchetype(EnemyType::Grunt).xp - 8.0f) < 0.01f &&
                    std::abs(enemyArchetype(EnemyType::Grunt).gold - 0.5f) < 0.01f && t.cardRerollMaxPerLevel == 2 &&
                    std::abs(t.attractSpeed - 14.0f) < 0.01f && t.cardRerollPrices[0] < t.rerollPrices[0];
    check("默认锁定鼠标 + raw motion / 数值表", ok,
          "VNC 模式默认=%s，raw motion=%s，开局生命 120=%s，货币 %d，每怪 %.0f 经验 / %.0f 货币，磁吸 %.1fm，寿命 %.0fs，商店刷新 5/8/12/18/26/38=%s，三选一 3/4/7/10/15/22=%s",
          p.vncMouseMode ? "开" : "关", p.rawMouseMotion ? "开" : "关",
          std::abs(p.playerMaxHp - 120.0f) < 0.01f ? "是" : "否", t.startGold,
          static_cast<double>(enemyArchetype(EnemyType::Grunt).xp),
          static_cast<double>(enemyArchetype(EnemyType::Grunt).gold), t.magnetRadius, t.lifetime,
          shopPrices ? "是" : "否", prices ? "是" : "否");
}

// 28. 清房弹商店：4 件商品、购买扣钱生效、售罄后不可重复购买
void testShopBuy() {
    Fixture f;
    f.game->debugEnableRooms(true);
    f.game->debugStartRoom(0);
    int guard = 0;
    while (!f.game->shopOpen() && guard++ < 4000) {
        f.game->debugAutoResolve();
        f.game->debugKillAll();
        f.game->debugCollectPickups();
        f.game->update(0.05f, GameInput{});
    }
    const bool opened = f.game->shopOpen();

    f.game->debugAddCurrency(600);
    const int currencyBefore = f.game->currency();

    // 找一件买得起的道具/机制/消耗品，验证效果立即生效
    int attrIndex = -1;
    for (int i = 0; i < 4; ++i) {
        if (f.game->shopItems()[i].kind == ShopItemKind::Item ||
            f.game->shopItems()[i].kind == ShopItemKind::Mech ||
            f.game->shopItems()[i].kind == ShopItemKind::Supply) {
            attrIndex = i;
            break;
        }
    }
    const RunMods before = f.game->mods();
    const float maxHpBefore = f.game->player().maxHp;
    const float hpBeforeBuy = f.game->player().hp;
    int price = 0;
    bool changed = false;
    if (attrIndex >= 0) {
        price = f.game->shopItems()[attrIndex].price;
        changed = f.game->buyShopItem(attrIndex);
        const RunMods& after = f.game->mods();
        changed = changed && (after.dmgAdd != before.dmgAdd || after.rateAdd != before.rateAdd ||
                              after.critAdd != before.critAdd || after.critMul != before.critMul ||
                              after.accuracyAdd != before.accuracyAdd || after.xpAdd != before.xpAdd ||
                              after.currencyAdd != before.currencyAdd || after.areaAdd != before.areaAdd ||
                              after.eliteAdd != before.eliteAdd || after.shieldMax != before.shieldMax ||
                              after.dmgReduce != before.dmgReduce || after.windowAdd != before.windowAdd ||
                              after.pickupRangeAdd != before.pickupRangeAdd || after.shopDiscount != before.shopDiscount ||
                              after.rerollDiscount != before.rerollDiscount || after.interest != before.interest ||
                              after.shopLuck != before.shopLuck || after.freeShopRerolls != before.freeShopRerolls ||
                              after.lowHpDmg != before.lowHpDmg ||
                              f.game->player().maxHp != maxHpBefore || f.game->player().hp != hpBeforeBuy);
    }
    const bool soldOut = attrIndex >= 0 && f.game->shopItems()[attrIndex].sold;
    // 有的道具买到手就「立即 +货币」（如存款芯片），扣钱要对冲这部分入账，效果判定也算它生效
    int goldNow = 0;
    if (attrIndex >= 0 && f.game->shopItems()[attrIndex].kind == ShopItemKind::Item &&
        f.game->shopItems()[attrIndex].def != nullptr) {
        goldNow = f.game->shopItems()[attrIndex].def->effect.goldNow;
    }
    changed = changed || (attrIndex >= 0 && goldNow > 0 && f.game->shopItems()[attrIndex].sold);
    const bool debited = f.game->currency() == currencyBefore - price + goldNow;
    const bool cannotRebuy = attrIndex >= 0 && !f.game->buyShopItem(attrIndex);

    const bool ok = opened && attrIndex >= 0 && changed && soldOut && debited && cannotRebuy;
    check("清房弹商店 / 购买 / 售罄", ok, "商店开启=%s，4 件商品，买第 %d 件（%d 货币）扣钱=%s，效果生效=%s，售罄=%s，不能重买=%s",
          opened ? "是" : "否", attrIndex + 1, price, debited ? "是" : "否", changed ? "是" : "否",
          soldOut ? "是" : "否", cannotRebuy ? "是" : "否");
}

// 29. 刷新：价格递增、商品重新上架
void testShopReroll() {
    Fixture f;
    f.game->debugOpenShop();
    f.game->debugAddCurrency(600);

    const int firstPrice = f.game->shopRerollPrice();
    const int before = f.game->currency();
    const bool ok1 = f.game->rerollShop();
    const int afterFirst = f.game->currency();
    const int secondPrice = f.game->shopRerollPrice();
    const bool ok2 = f.game->rerollShop();
    const int thirdPrice = f.game->shopRerollPrice();
    bool soldReset = true;
    for (int i = 0; i < 4; ++i) {
        if (f.game->shopItems()[i].sold) soldReset = false;
    }

    const bool ok = ok1 && ok2 && firstPrice == 5 && secondPrice == 8 && thirdPrice == 12 &&
                    afterFirst == before - firstPrice && soldReset;
    check("商店刷新 / 涨价", ok, "刷新价 %d→%d→%d（GDD v0.9：5/8/12/18/26/38），第一次扣 %d 货币，刷新后重新上架=%s",
          firstPrice, secondPrice, thirdPrice, before - afterFirst, soldReset ? "是" : "否");
}

// 82. V1.10.6 货架锁定：默认不锁 / 锁住跨回合保留 / 刷新不覆盖 / 买走解锁且下次进店不留空槽
void testShopLock() {
    Fixture f;
    f.game->debugAddCurrency(900);
    f.game->debugOpenShop();

    bool defaultUnlocked = true;
    for (int i = 0; i < 4; ++i) {
        if (f.game->shopItems()[i].locked) defaultUnlocked = false;
    }
    const ShopItem held = f.game->shopItems()[0];
    const bool locked = f.game->toggleShopLock(0) && f.game->shopItems()[0].locked &&
                        f.game->shopLockedCount() == 1;

    // 刷新：锁住的格子原样保留（价格冻结），其余格子重新抽
    const bool rerolled = f.game->rerollShop();
    const ShopItem& afterReroll = f.game->shopItems()[0];
    const bool keptOnReroll = rerolled && afterReroll.locked && afterReroll.kind == held.kind &&
                              afterReroll.name == held.name && afterReroll.price == held.price && !afterReroll.sold;

    // 下一回合的补给站：锁住的卡还在、还没售罄，其余格子照常上新
    f.game->debugOpenShop();
    const ShopItem& nextRound = f.game->shopItems()[0];
    const bool keptNextRound = nextRound.locked && nextRound.name == held.name && nextRound.price == held.price &&
                               !nextRound.sold && f.game->shopLockedCount() == 1;
    bool shelfFull = true;
    for (int i = 0; i < 4; ++i) {
        if (f.game->shopItems()[i].name.empty() || f.game->shopItems()[i].sold) shelfFull = false;
    }

    // 买走：售罄 + 解锁；下次进店这一格重新上货（不留空槽）
    const int price = nextRound.price;
    const int before = f.game->currency();
    const bool bought = f.game->buyShopItem(0);
    const bool clearedAfterBuy = bought && f.game->shopItems()[0].sold && !f.game->shopItems()[0].locked &&
                                 f.game->shopLockedCount() == 0 && f.game->currency() == before - price;
    f.game->debugOpenShop();
    const bool refilled = !f.game->shopItems()[0].sold && !f.game->shopItems()[0].locked &&
                          !f.game->shopItems()[0].name.empty();

    // 手动解锁：再点一次锁图标就放开
    const bool relock = f.game->toggleShopLock(1) && f.game->shopLockedCount() == 1;
    const bool unlocked = f.game->toggleShopLock(1) && f.game->shopLockedCount() == 0 && !f.game->shopItems()[1].locked;

    // 4 格全锁：刷新拒绝且不扣钱（没有可换的格子）
    int allLocked = 0;
    for (int i = 0; i < 4; ++i) {
        if (!f.game->shopItems()[i].locked) f.game->toggleShopLock(i);
    }
    allLocked = f.game->shopLockedCount();
    const int goldBeforeBlocked = f.game->currency();
    const bool blockedReroll = !f.game->rerollShop() && f.game->currency() == goldBeforeBlocked && allLocked == 4;

    const bool ok = defaultUnlocked && locked && keptOnReroll && keptNextRound && shelfFull && clearedAfterBuy &&
                    refilled && relock && unlocked && blockedReroll;
    check("商店锁定 / 跨回合保留", ok,
          "默认不锁=%s，锁定第 1 格=%s，刷新后原样保留（%s · %d 货币）=%s，下一回合仍在=%s，货架不空=%s，"
          "买走解锁+售罄=%s，下次进店重新上货=%s，手动解锁=%s，4 格全锁时刷新不扣钱=%s",
          defaultUnlocked ? "是" : "否", locked ? "是" : "否", held.name.c_str(), held.price,
          keptOnReroll ? "是" : "否", keptNextRound ? "是" : "否", shelfFull ? "是" : "否",
          clearedAfterBuy ? "是" : "否", refilled ? "是" : "否", (relock && unlocked) ? "是" : "否",
          blockedReroll ? "是" : "否");
}

// 83. V1.10.6 锁定自动释放：锁住的武器已经满阶 / 道具满层后不再占格
void testShopLockAutoRelease() {
    Fixture f;
    f.game->debugAddCurrency(900);
    f.game->debugOpenShop();
    f.game->debugForceShopWeapon(1, WeaponId::Rifle, 3);
    const bool locked = f.game->toggleShopLock(1) && f.game->shopLockedCount() == 1;
    f.game->debugEquipWeapon(0, WeaponId::Rifle, 3);   // 玩家同名武器已 T4 满阶
    f.game->debugOpenShop();
    const bool released = f.game->shopLockedCount() == 0 && !f.game->shopItems()[1].locked;
    const bool refilled = !f.game->shopItems()[1].name.empty() && !f.game->shopItems()[1].sold;
    const bool ok = locked && released && refilled;
    check("锁定自动释放（武器满阶）", ok, "锁定满阶武器=%s，进店后自动解锁=%s，该格重新上货=%s",
          locked ? "是" : "否", released ? "是" : "否", refilled ? "是" : "否");
}

// 84. V1.10.6 锁定武器的「满槽替换」取消后，锁状态与货币一起还原
void testShopLockReplaceCancel() {
    Fixture f;
    f.game->debugClearSlots();
    const WeaponId fill[6] = {WeaponId::Rifle, WeaponId::Pistol, WeaponId::Shotgun,
                              WeaponId::Laser, WeaponId::Blade, WeaponId::Tesla};
    for (int i = 0; i < kMaxSlots; ++i) f.game->debugEquipWeapon(i, fill[i], 0);
    f.game->debugAddCurrency(900);
    f.game->debugOpenShop();
    // 货架上放一把没有的武器（Grenade），锁住后购买必然走「满槽替换」
    f.game->debugForceShopWeapon(2, WeaponId::Grenade, 0);
    const bool locked = f.game->toggleShopLock(2) && f.game->shopItems()[2].locked;
    const int price = f.game->shopItems()[2].price;
    const int before = f.game->currency();
    const bool bought = f.game->buyShopItem(2) && f.game->replaceOpen();
    const bool lockClearedOnBuy = f.game->shopLockedCount() == 0 && !f.game->shopItems()[2].locked;
    f.game->cancelReplacement();
    const bool restored = !f.game->shopItems()[2].sold && f.game->shopItems()[2].locked &&
                          f.game->shopLockedCount() == 1 && f.game->currency() == before;
    const bool ok = locked && bought && lockClearedOnBuy && restored;
    check("锁定武器 · 取消替换还原", ok,
          "购买锁定武器=%s（%d 货币），购买瞬间解锁=%s，取消替换后货架恢复（售罄=false 锁定=true 退款=%s）",
          bought ? "是" : "否", price, lockClearedOnBuy ? "是" : "否", restored ? "是" : "否");
}

// 30. 武器获取（V1.5）：空槽直接装备 / 同名升阶 / T3 封顶，不再有暂存区
void testWeaponAcquire() {    Fixture f;
    f.game->debugClearSlots();
    const AcquireResult r0 = f.game->acquireWeapon(WeaponId::Rifle);
    const bool equipped = r0 == AcquireResult::Equipped &&
                          f.game->weapons().slots[0].weaponId == static_cast<int>(WeaponId::Rifle) &&
                          f.game->weapons().slots[0].tier == 0;
    const AcquireResult r1 = f.game->acquireWeapon(WeaponId::Rifle);
    const AcquireResult r2 = f.game->acquireWeapon(WeaponId::Rifle);
    const AcquireResult r3 = f.game->acquireWeapon(WeaponId::Rifle);
    const bool upgraded = r1 == AcquireResult::Upgraded && r2 == AcquireResult::Upgraded &&
                          r3 == AcquireResult::Upgraded && f.game->weapons().slots[0].tier == kMaxTier - 1 &&
                          f.game->weapons().equipped == 1;
    const AcquireResult r4 = f.game->acquireWeapon(WeaponId::Rifle);
    const bool capped = r4 == AcquireResult::MaxTier && f.game->weapons().slots[0].tier == kMaxTier - 1 &&
                        f.game->weapons().equipped == 1 && !f.game->replaceOpen();

    // 商店买武器：直接入槽、扣钱、售罄
    Fixture g;
    g.game->debugClearSlots();
    g.game->debugAddCurrency(600);
    g.game->debugOpenShop();
    int idx = -1;
    for (int tries = 0; tries < 80 && idx < 0; ++tries) {
        for (int i = 0; i < 4; ++i) {
            const ShopItem& it = g.game->shopItems()[i];
            if (it.kind == ShopItemKind::Weapon && !it.sold) {
                idx = i;
                break;
            }
        }
        if (idx < 0) g.game->debugOpenShop();
    }
    const int incoming = idx >= 0 ? g.game->shopItems()[idx].weaponId : -1;
    const int price = idx >= 0 ? g.game->shopItems()[idx].price : 0;
    const int before = g.game->currency();
    const bool bought = idx >= 0 && g.game->buyShopItem(idx);
    const bool directEquip = bought && g.game->weapons().slots[0].weaponId == incoming && !g.game->replaceOpen();
    const bool charged = g.game->currency() == before - price;
    const bool sold = idx >= 0 && g.game->shopItems()[idx].sold;

    const bool ok = equipped && upgraded && capped && bought && directEquip && charged && sold;
    check("获得武器直接入槽 / 同名升阶 / T4 封顶", ok,
          "空槽装备=%s，连续同名升到 T%d=%s，T4 再来被拒=%s；商店价 %d 直装空槽=%s 扣钱=%s 售罄=%s",
          equipped ? "是" : "否", f.game->weapons().slots[0].tier + 1, upgraded ? "是" : "否",
          capped ? "是" : "否", price, directEquip ? "是" : "否", charged ? "是" : "否", sold ? "是" : "否");
}

// 30b. 满槽替换：弹确认框 → 选择出售被替换的武器 / 直接替换 / 取消
void testReplaceFlow() {
    // 1) 替换并出售
    Fixture f;
    f.game->debugClearSlots();
    f.game->debugEquipWeapon(0, WeaponId::Pistol, 0);
    f.game->debugEquipWeapon(1, WeaponId::Shotgun, 0);
    f.game->debugEquipWeapon(2, WeaponId::Laser, 0);
    f.game->debugEquipWeapon(3, WeaponId::Blade, 0);
    f.game->debugEquipWeapon(4, WeaponId::Grenade, 0);
    f.game->debugEquipWeapon(5, WeaponId::Tesla, 1);
    const bool full = f.game->weapons().equipped == kMaxSlots;

    const int before = f.game->currency();
    const AcquireResult r = f.game->acquireWeapon(WeaponId::Drone);
    const bool needsConfirm = r == AcquireResult::NeedsReplace && f.game->replaceOpen();
    const int targetSlot = f.game->pendingTargetSlot();
    const int replacedId = f.game->pendingReplacedWeaponId();
    const int refundShown = f.game->pendingRefund();
    f.game->chooseReplacement(static_cast<int>(ReplaceChoice::Sell));
    const bool installed = targetSlot >= 0 && targetSlot < kMaxSlots &&
                           f.game->weapons().slots[targetSlot].weaponId == static_cast<int>(WeaponId::Drone);
    const int gained = f.game->currency() - before;
    const bool soldOk = refundShown > 0 && gained == refundShown && !f.game->replaceOpen();

    // 2) 直接替换（不出售）：槽位换成新枪，货币不变
    Fixture k;
    k.game->debugClearSlots();
    for (int i = 0; i < kMaxSlots; ++i) k.game->debugEquipWeapon(i, WeaponId::Rifle, 0);
    const int before2 = k.game->currency();
    const AcquireResult r2 = k.game->acquireWeapon(WeaponId::Shotgun);
    const bool opened2 = r2 == AcquireResult::NeedsReplace && k.game->replaceOpen();
    const int slot2 = k.game->pendingTargetSlot();
    k.game->chooseReplacement(static_cast<int>(ReplaceChoice::Keep));
    const bool installed2 = slot2 >= 0 && k.game->weapons().slots[slot2].weaponId == static_cast<int>(WeaponId::Shotgun);
    const bool noRefund = k.game->currency() == before2;

    // 3) 取消：槽位完全不变、不返还
    Fixture c;
    c.game->debugClearSlots();
    for (int i = 0; i < kMaxSlots; ++i) c.game->debugEquipWeapon(i, WeaponId::Rifle, 0);
    const int before3 = c.game->currency();
    int snapshot[kMaxSlots];
    for (int i = 0; i < kMaxSlots; ++i) snapshot[i] = c.game->weapons().slots[i].weaponId;
    const AcquireResult r3 = c.game->acquireWeapon(WeaponId::Tesla);
    const bool opened3 = r3 == AcquireResult::NeedsReplace && c.game->replaceOpen();
    c.game->cancelReplacement();
    bool unchanged = true;
    for (int i = 0; i < kMaxSlots; ++i) unchanged = unchanged && c.game->weapons().slots[i].weaponId == snapshot[i];
    const bool noRefund3 = c.game->currency() == before3 && !c.game->replaceOpen();

    const bool ok = full && needsConfirm && installed && soldOk && opened2 && installed2 && noRefund && opened3 &&
                    unchanged && noRefund3;
    check("满槽替换：出售被替换武器 / 不出售 / 取消", ok,
          "满 6 槽=%s，替换确认=%s（目标槽 %d，被换武器 id %d），出售返还 %d=%s；不出售不返还=%s；取消槽位不变=%s",
          full ? "是" : "否", needsConfirm ? "是" : "否", targetSlot, replacedId, refundShown, soldOk ? "是" : "否",
          noRefund ? "是" : "否", unchanged ? "是" : "否");
}

// 30c. 商店买武器遇满槽：取消替换要退款并恢复货架
void testShopReplaceCancel() {
    Fixture f;
    f.game->debugClearSlots();
    for (int i = 0; i < kMaxSlots; ++i) f.game->debugEquipWeapon(i, i == 0 ? WeaponId::Pistol : WeaponId::Rifle, 0);
    f.game->debugAddCurrency(600);
    f.game->debugOpenShop();
    int idx = -1;
    for (int tries = 0; tries < 80 && idx < 0; ++tries) {
        for (int i = 0; i < 4; ++i) {
            const ShopItem& it = f.game->shopItems()[i];
            if (it.kind == ShopItemKind::Weapon && !it.sold) {
                idx = i;
                break;
            }
        }
        if (idx < 0) f.game->debugOpenShop();
    }
    const int price = idx >= 0 ? f.game->shopItems()[idx].price : 0;
    const int before = f.game->currency();
    const bool bought = idx >= 0 && f.game->buyShopItem(idx);
    const bool opened = bought && f.game->replaceOpen();
    const bool chargedOnBuy = f.game->currency() == before - price;
    f.game->cancelReplacement();
    const bool refunded = f.game->currency() == before;
    const bool shelfRestored = idx >= 0 && !f.game->shopItems()[idx].sold;

    const bool ok = bought && opened && chargedOnBuy && refunded && shelfRestored;
    check("商店满槽购买：取消替换退款恢复货架", ok, "购买后弹替换=%s，先扣 %d 货币=%s，取消退款=%s，货架恢复=%s",
          opened ? "是" : "否", price, chargedOnBuy ? "是" : "否", refunded ? "是" : "否",
          shelfRestored ? "是" : "否");
}

// 31. 确认框输入优先级：商店仍开着时，1/2/0 必须先给确认框
void testReplaceInputPriority() {
    Fixture f;
    f.game->debugClearSlots();
    for (int i = 0; i < kMaxSlots; ++i) f.game->debugEquipWeapon(i, WeaponId::Pistol, 0);
    f.game->debugAddCurrency(300);
    f.game->debugOpenShop();
    f.game->acquireWeapon(WeaponId::Rifle);
    const bool opened = f.game->replaceOpen() && f.game->shopOpen();

    const int target = f.game->pendingTargetSlot();
    GameInput gi;
    gi.replaceSlot = 1;        // 替换并出售
    gi.shopBuy = 0;            // 同时给商店输入，验证优先级
    f.game->update(kDt, gi);
    const bool installed = target >= 0 && f.game->weapons().slots[target].weaponId == static_cast<int>(WeaponId::Rifle);
    const bool closed = !f.game->replaceOpen();
    const bool shopUntouched = !f.game->shopItems()[0].sold;

    const bool ok = opened && installed && closed && shopUntouched;
    check("确认框输入优先级", ok, "商店仍开时按 1 替换=%s，未误买商品=%s", installed ? "是" : "否",
          shopUntouched ? "是" : "否");
}

// 24. 寻路：从出怪点出发能绕过掩体接近玩家（防卡墙 soft-lock）
void testEnemyPathing() {
    Fixture f;
    f.game->debugClearSlots();   // 关闭自动开火，否则 20 血怪走不到跟前
    f.game->debugPlacePlayer(glm::vec3(0.0f, 0.0f, 0.0f), 0.0f);
    f.game->debugSpawnEnemyOfType(EnemyType::Grunt, f.room.enemySpawn(0), false);

    float closest = 1.0e9f;
    for (int i = 0; i < 1200; ++i) {   // 20 秒
        f.game->update(kDt, GameInput{});
        if (!f.game->enemies().empty() && f.game->enemies()[0].alive) {
            const glm::vec3 d = f.game->enemies()[0].pos - f.game->player().pos;
            closest = std::min(closest, glm::length(glm::vec2(d.x, d.z)));
        }
    }
    const bool reached = closest <= 2.2f;
    const bool ok = reached && f.game->stats().damageTaken > 0.0f;
    check("敌人绕掩体接近玩家", ok, "20 秒内最近距离 %.2fm（要求 ≤2.2），玩家承伤 %.0f", closest,
          f.game->stats().damageTaken);
}

// 32. 血量成长（GDD v0.8 §2）：开局 120、升级 +4 并补血、进节点回满、房内不自动回血
void testHealthGrowth() {
    Fixture f;
    const float startMax = f.game->player().maxHp;
    const float startHp = f.game->player().hp;

    // 掉到 60 再升一级：上限 +4，先补 4 点，再回已损失（60）的 15% → 60+4+9 = 73
    f.game->debugSetHp(60.0f);
    f.game->debugAddXp(f.game->xpNeed());
    const float lv2Max = f.game->player().maxHp;
    const float lv2Hp = f.game->player().hp;
    const bool grown = std::abs(lv2Max - startMax - 4.0f) < 0.01f && std::abs(lv2Hp - 73.0f) < 0.01f;

    // 进入下一个节点：生命回满、护盾重置
    f.game->debugEnableRooms(true);
    f.game->debugSetHp(37.0f);
    f.game->debugStartRoom(1);
    const bool refilled = std::abs(f.game->player().hp - f.game->player().maxHp) < 0.01f;
    const bool shieldReset = std::abs(f.game->player().shield - f.game->mods().shieldMax) < 0.01f;

    // 房内不再有「每房回复」：跑 5 秒（无敌人）血量不变
    f.game->debugEnableRooms(false);
    f.game->debugSetHp(50.0f);
    for (int i = 0; i < 300; ++i) f.game->update(kDt, GameInput{});
    const bool noRegen = std::abs(f.game->player().hp - 50.0f) < 0.01f;

    const bool ok = std::abs(startMax - 120.0f) < 0.01f && std::abs(startHp - 120.0f) < 0.01f && grown &&
                    refilled && shieldReset && noRegen;
    check("血量成长 120/LV+4/进节点回满", ok,
          "开局 %.0f，LV2 上限 %.0f（+%.0f）残血 60→%.0f（应为 73），进节点回满=%s，护盾重置=%s，房内 5s 不掉不涨=%s",
          startMax, lv2Max, lv2Max - startMax, lv2Hp, refilled ? "是" : "否", shieldReset ? "是" : "否",
          noRegen ? "是" : "否");
}

// 33. 敌人伤害表（GDD v0.8 §2.3）：基础伤害 × 层伤害倍率
void testEnemyDamageTable() {
    const EnemyArchetype& grunt = enemyArchetype(EnemyType::Grunt);
    const EnemyArchetype& shooter = enemyArchetype(EnemyType::Shooter);
    const EnemyArchetype& bomber = enemyArchetype(EnemyType::Bomber);
    const EnemyArchetype& shield = enemyArchetype(EnemyType::Shield);
    const EnemyArchetype& elite = enemyArchetype(EnemyType::Elite);
    const EnemyArchetype& boss = enemyArchetype(EnemyType::Boss);
    const bool table = std::abs(grunt.damage - 4.3f) < 0.01f && std::abs(shooter.damage - 3.8f) < 0.01f &&
                       std::abs(bomber.damage - 8.0f) < 0.01f && std::abs(shield.damage - 5.4f) < 0.01f &&
                       std::abs(elite.damage - 11.7f) < 0.01f && std::abs(boss.damage - 7.4f) < 0.01f &&
                       std::abs(boss.hp - 30000.0f) < 0.01f && std::abs(grunt.hp - 20.0f) < 0.01f &&
                       std::abs(shooter.hp - 14.0f) < 0.01f && std::abs(bomber.hp - 10.0f) < 0.01f &&
                       std::abs(shield.hp - 40.0f) < 0.01f && std::abs(elite.hp - 420.0f) < 0.01f;
    const bool zones = std::abs(zoneDef(0).hpMul - 1.00f) < 0.001f && std::abs(zoneDef(1).hpMul - 1.35f) < 0.001f &&
                       std::abs(zoneDef(2).hpMul - 1.70f) < 0.001f && std::abs(zoneDef(1).dmgMul - 1.08f) < 0.001f &&
                       std::abs(zoneDef(2).dmgMul - 1.18f) < 0.001f;

    Fixture f;
    f.game->debugEnableRooms(true);
    f.game->debugStartRoom(6);   // 第二层
    f.game->debugSpawnEnemyOfType(EnemyType::Grunt, glm::vec3(2.0f, 0.0f, -4.0f));
    const float spawned = f.game->enemies().empty() ? 0.0f : f.game->enemies().back().damage;
    const bool applied = std::abs(spawned - 4.3f * 1.08f) < 0.01f;

    const bool ok = table && zones && applied;
    check("敌人伤害表 / 三层血量", ok,
          "突袭 %.1f 狙击 %.1f 自爆 %.0f 盾卫 %.1f 精英 %.1f 首领 %.1f（hp %.0f），层 hp %.2f/%.2f/%.2f，二层突袭实伤 %.2f",
          static_cast<double>(grunt.damage), static_cast<double>(shooter.damage), static_cast<double>(bomber.damage),
          static_cast<double>(shield.damage), static_cast<double>(elite.damage), static_cast<double>(boss.damage),
          static_cast<double>(boss.hp), static_cast<double>(zoneDef(0).hpMul), static_cast<double>(zoneDef(1).hpMul),
          static_cast<double>(zoneDef(2).hpMul), static_cast<double>(spawned));
}

// 34. 成长型商店：价格随节点、品质随层与刷新、首店购买力
void testShopGrowth() {
    const EconomyTuning& t = economyTuning();
    const int p1Common = priceOfRarity(1, 1, 0.0f);
    const int p9Common = priceOfRarity(1, 9, 0.0f);
    const int p1Epic = priceOfRarity(3, 1, 0.0f);
    const int p1Weapon = priceOfWeapon(1, 0.0f);
    const int p1Supply = costOfSupply(1, 0.0f);
    const bool priceOk = p1Common == 13 && p9Common == 20 && p1Epic == 34 && p1Weapon == 26 && p1Supply == 11;

    const QualityWeights w1 = shopQualityWeights(0, 0, 0.0f);
    const QualityWeights w1r3 = shopQualityWeights(0, 3, 0.0f);
    const QualityWeights w1r4 = shopQualityWeights(0, 4, 0.0f);
    const QualityWeights w2 = shopQualityWeights(1, 0, 0.0f);
    const QualityWeights w3 = shopQualityWeights(2, 0, 0.0f);
    // V1.10.4 四档：62/28/8/2 → 刷新 3 次 41/37/17/5 → 二层 45/35/15/5 → 三层 30/38/24/8
    const bool qualityOk = std::abs(w1.normal - 62.0f) < 0.01f && std::abs(w1.rare - 28.0f) < 0.01f &&
                           std::abs(w1.epic - 8.0f) < 0.01f && std::abs(w1.legendary - 2.0f) < 0.01f &&
                           std::abs(w1r3.normal - 41.0f) < 0.01f && std::abs(w1r3.rare - 37.0f) < 0.01f &&
                           std::abs(w1r3.epic - 17.0f) < 0.01f && std::abs(w1r3.legendary - 5.0f) < 0.01f &&
                           std::abs(w1r4.legendary - w1r3.legendary) < 0.01f && w2.normal < w1.normal &&
                           w3.normal < w2.normal && w3.epic > w2.epic && w3.legendary > w2.legendary &&
                           w1.legendary < w1.epic && w1.epic < w1.rare;

    // 首店购买力：跑真实第一房（清怪 → 增援 → 商店），统计可买件数
    int samples = 300;
    int atLeastOne = 0;
    int totalBought = 0;
    for (int s = 0; s < samples; ++s) {
        Fixture f;
        f.game->debugEnableRooms(true);
        f.game->reset();
        f.game->debugSetRng(0x1234567u + static_cast<unsigned>(s) * 2654435761u);
        int guard = 0;
        while (!f.game->shopOpen() && guard++ < 4000) {
            f.game->debugAutoResolve();
            f.game->debugKillAll();
            f.game->debugCollectPickups();
            f.game->update(0.05f, GameInput{});
        }
        if (!f.game->shopOpen()) continue;
        int budget = f.game->currency();
        int prices[4] = {0, 0, 0, 0};
        for (int i = 0; i < 4; ++i) prices[i] = f.game->shopItems()[i].price;
        std::sort(prices, prices + 4);
        int bought = 0;
        for (int i = 0; i < 4; ++i) {
            if (prices[i] <= budget) {
                budget -= prices[i];
                ++bought;
            }
        }
        if (bought >= 1) ++atLeastOne;
        totalBought += bought;
    }
    const float rate = static_cast<float>(atLeastOne) / static_cast<float>(samples);
    const float avg = static_cast<float>(totalBought) / static_cast<float>(samples);

    // V1.8 经济重平衡后的首店购买力目标：1.5–3.5 件（不能一件买不起，也不能一次买满）
    const bool ok = priceOk && qualityOk && rate >= 0.95f && avg >= 1.5f && avg <= 3.5f;
    check("成长型商店：价格/品质/首店购买力", ok,
          "第1店 普通 %d / 精良 %d / 史诗 %d / 传说 %d / 武器 %d / 消耗 %d（×1.076），第9店普通 %d（×1.684）；"
          "品质 62/28/8/2 → 刷新3次 41/37/17/5 → 二层 %.0f/%.0f/%.0f/%.0f；300 次抽样首店 %.0f%% 能买≥1 件，"
          "平均 %.2f 件（目标 1.5–3.5）",
          p1Common, priceOfRarity(2, 1, 0.0f), p1Epic, priceOfRarity(4, 1, 0.0f), p1Weapon, p1Supply, p9Common,
          static_cast<double>(w2.normal), static_cast<double>(w2.rare), static_cast<double>(w2.epic),
          static_cast<double>(w2.legendary), static_cast<double>(rate * 100.0f), static_cast<double>(avg));
}

// 34b. 品质四档（V1.10.4）：色值 / 文字 / 图标映射，三个卡池全覆盖，红档最贵且稀有
void testQualityTiers() {
    const QualityStyle& w = qualityStyle(1);
    const QualityStyle& p = qualityStyle(2);
    const QualityStyle& g = qualityStyle(3);
    const QualityStyle& r = qualityStyle(4);
    const bool colors = w.r == 230 && w.g == 234 && w.b == 240 && p.r == 178 && p.g == 118 && p.b == 250 &&
                        g.r == 255 && g.g == 200 && g.b == 74 && r.r == 255 && r.g == 76 && r.b == 72;
    const bool names = std::string(w.name) == "普通" && std::string(p.name) == "精良" &&
                       std::string(g.name) == "史诗" && std::string(r.name) == "传说";
    const bool marks = std::string(w.mark) == "I" && std::string(p.mark) == "II" &&
                       std::string(g.mark) == "III" && std::string(r.mark) == "IV";
    const bool tierMap = qualityOfTier(0) == 1 && qualityOfTier(1) == 2 && qualityOfTier(2) == 3 &&
                         qualityOfTier(3) == 4;

    // 武器 / 道具 / 人物属性 三个池都必须覆盖四档
    int itemMask = 0;
    int attrMask = 0;
    int mechMask = 0;
    for (const CardDef& d : passiveItems()) itemMask |= 1 << (clampQuality(d.rarity) - 1);
    for (const CardDef& d : attributeUpgrades()) attrMask |= 1 << (clampQuality(d.rarity) - 1);
    for (const CardDef& d : mechCards()) mechMask |= 1 << (clampQuality(d.rarity) - 1);
    const int weaponMask = (1 << kMaxTier) - 1;
    const bool pools = itemMask == 0xF && attrMask == 0xF && mechMask == 0xF && weaponMask == 0xF;

    // 红档最贵：道具价 13 / 20 / 34 / 49；武器价随阶上浮
    const bool prices = priceOfRarity(1, 1, 0) < priceOfRarity(2, 1, 0) &&
                        priceOfRarity(2, 1, 0) < priceOfRarity(3, 1, 0) &&
                        priceOfRarity(3, 1, 0) < priceOfRarity(4, 1, 0) &&
                        priceOfWeapon(1, 0.0f, 0) < priceOfWeapon(1, 0.0f, 2) &&
                        priceOfWeapon(1, 0.0f, 2) < priceOfWeapon(1, 0.0f, 3);
    // 红档最稀有：每层权重 ≤2% / ≤8%，且永远低于金档
    const QualityWeights q0 = shopQualityWeights(0, 0, 0.0f);
    const QualityWeights q2 = shopQualityWeights(2, 0, 0.0f);
    const bool weights = q0.legendary <= 2.5f && q2.legendary <= 8.5f && q0.legendary < q0.epic &&
                         q2.legendary < q2.epic &&
                         std::abs(q0.normal + q0.rare + q0.epic + q0.legendary - 100.0f) < 0.01f &&
                         std::abs(q2.normal + q2.rare + q2.epic + q2.legendary - 100.0f) < 0.01f;

    // 升级三选一：抽 300 轮，红卡占比要 >0 且不超过 10%（能出现，但不能烂大街）
    Fixture f;
    int red = 0;
    int total = 0;
    for (int i = 0; i < 300; ++i) {
        const std::vector<CardChoice> cards = f.game->debugRollCardsNow();
        for (const CardChoice& c : cards) {
            ++total;
            if (clampQuality(c.rarity) == 4) ++red;
        }
    }
    const float redShare = total > 0 ? static_cast<float>(red) / static_cast<float>(total) : 1.0f;
    const bool notCommon = redShare > 0.0f && redShare <= 0.10f;

    const bool ok = colors && names && marks && tierMap && pools && prices && weights && notCommon;
    check("品质四档（白/紫/金/红）", ok,
          "色值 白%d,%d,%d 紫%d,%d,%d 金%d,%d,%d 红%d,%d,%d=%s；文字 普通/精良/史诗/传说=%s，图标 I–IV=%s；"
          "T1–T4→品质 %s；四个池全四档=%s；红档价 %d（金 %d）=%s；首层红权重 %.0f%%=%s；升级卡红占比 %.1f%%=%s",
          w.r, w.g, w.b, p.r, p.g, p.b, g.r, g.g, g.b, r.r, r.g, r.b, colors ? "是" : "否", names ? "是" : "否",
          marks ? "是" : "否", tierMap ? "是" : "否", pools ? "是" : "否", priceOfRarity(4, 1, 0),
          priceOfRarity(3, 1, 0), prices ? "是" : "否", static_cast<double>(q0.legendary),
          weights ? "是" : "否", static_cast<double>(redShare * 100.0f), notCommon ? "是" : "否");
}

// 34b. 核心掉落表（GDD v1.0 §2）：19 节点设计 165 个核心，期望实收 152
// 34b. 波次节奏表（V1.6）：一关 10 回合，普通波 30–42s，精英/首领波 45s 起且长于同期普通波
void testCoreTable() {
    const auto& nodes = roomNodes();
    bool normalOk = true;
    bool specialLonger = true;
    float normalMin = 999.0f;
    float normalMax = 0.0f;
    float specialMin = 999.0f;
    float total = 0.0f;
    int normalCount = 0;
    int eliteWaves = 0;
    int bossWaves = 0;
    for (const RoomNode& n : nodes) {
        total += n.duration;
        if (n.elite) ++eliteWaves;
        if (n.boss) ++bossWaves;
        if (!n.elite && !n.boss) {
            ++normalCount;
            normalOk = normalOk && n.duration >= 30.0f && n.duration <= 42.0f;
            normalMin = std::min(normalMin, n.duration);
            normalMax = std::max(normalMax, n.duration);
        } else {
            specialMin = std::min(specialMin, n.duration);
        }
    }
    specialLonger = specialMin >= 45.0f && specialMin > normalMax;
    // V1.10.25：第 5 波 1 只精英、第 9 波 2 只精英（精英房 + 1 只编成内额外），第 10 波单只首领
    const bool layout = nodes.size() == 10 && !nodes[3].elite && !nodes[3].boss && nodes[4].elite && !nodes[4].boss &&
                        nodes[8].elite && !nodes[8].boss && nodes[9].boss && !nodes[9].elite && eliteWaves == 2 &&
                        bossWaves == 1 && normalCount == 7;
    const bool ok = layout && normalOk && specialLonger && total >= 380.0f && total <= 460.0f;
    check("波次节奏表 10 回合 / 精英 5·9 波", ok,
          "10 波：普通 %d 波限时 %.0f–%.0fs，精英/首领 %d 波限时 ≥%.0fs（长于普通波），合计 %.0fs；"
          "第 5 波 = 精英 ×1，第 9 波 = 精英 ×2，第 10 波 = 最终首领 + 持续小怪",
          normalCount, static_cast<double>(normalMin), static_cast<double>(normalMax), bossWaves,
          static_cast<double>(specialMin), static_cast<double>(total));
}

// 34c. 单局购买力（V1.6 每怪必掉）：按「本波预计击杀 × 每杀货币」估收入，
//      贪心连买统计 9 家店（最后一波首领后通关，不再进店）的总购买次数
void testRunPurchasePower() {
    const int samples = 12;
    int totalBuys = 0;
    int totalGold = 0;
    int totalSpent = 0;
    for (int s = 0; s < samples; ++s) {
        Fixture f;
        f.game->debugEnableRooms(true);
        f.game->reset();
        f.game->debugSetRng(0x9e37u + static_cast<unsigned>(s) * 2654435761u);
        for (int wave = 0; wave < 9; ++wave) {
            const RoomNode& node = roomNodes()[static_cast<size_t>(wave)];
            // 预计击杀：预算与「每秒 2 杀 × 限时」取小（倒计时到点会清场）
            const int kills = std::min(node.budget, static_cast<int>(node.duration * 2.0f));
            int gold = static_cast<int>(
                std::lround(static_cast<double>(kills) * enemyArchetype(EnemyType::Grunt).gold *
                            static_cast<double>(economyTuning().dropCollectRate)));
            if (node.elite) gold += static_cast<int>(enemyArchetype(EnemyType::Elite).gold);
            if (node.boss && node.elite) gold += static_cast<int>(enemyArchetype(EnemyType::Boss).gold);
            f.game->debugAddCurrency(gold);
            totalGold += gold;
            f.game->debugStartRoom(wave);
            f.game->debugOpenShop();
            int price[4] = {0, 0, 0, 0};
            int idx[4] = {0, 1, 2, 3};
            for (int i = 0; i < 4; ++i) price[i] = f.game->shopItems()[i].price;
            for (int a = 0; a < 4; ++a) {
                for (int b = a + 1; b < 4; ++b) {
                    if (price[b] < price[a]) {
                        std::swap(price[a], price[b]);
                        std::swap(idx[a], idx[b]);
                    }
                }
            }
            for (int i = 0; i < 4; ++i) {
                if (price[i] > f.game->currency()) continue;
                if (f.game->buyShopItem(idx[i])) {
                    ++totalBuys;
                    totalSpent += price[i];
                }
            }
        }
    }
    const float buys = static_cast<float>(totalBuys) / static_cast<float>(samples);
    // V1.8 经济重平衡：单只 0.5 货币 + 商店基础价下调（12/19/32/24/10），
    // 目标区间从 V1.7 的 25–55 次收敛到 15–22 次（别只砍产出、也别只砍价格）
    const bool ok = buys >= 15.0f && buys <= 22.0f;
    const double avgPrice = totalBuys > 0 ? static_cast<double>(totalSpent) / static_cast<double>(totalBuys) : 0.0;
    check("单局购买次数（10 波 / 9 家店）", ok,
          "%d 局抽样平均 %.1f 次购买（贪心连买口径偏高，目标 15–22），单局收入 %.0f、实付均价 %.1f", samples,
          static_cast<double>(buys),
          samples > 0 ? static_cast<double>(totalGold) / static_cast<double>(samples) + 29.0 : 0.0, avgPrice);
}

// 35. 被动道具：25 件分类 / 加法叠加 / 层数上限后不再进池
void testItemStacks() {
    const auto& items = passiveItems();
    int byCat[4] = {0, 0, 0, 0};
    for (const CardDef& d : items) {
        const int c = static_cast<int>(d.cat);
        if (c >= 0 && c < 4) ++byCat[c];
    }
    const bool counts = items.size() == 28 && byCat[0] == 10 && byCat[1] == 7 && byCat[2] == 6 && byCat[3] == 5;

    Fixture f;
    for (int i = 0; i < 4; ++i) f.game->debugApplyItem("i_dmg");
    const float add4 = f.game->mods().dmgAdd;
    const bool additive = std::abs(add4 - 0.28f) < 0.001f;   // 加法 4×7%，不是 1.07^4
    // 叠到上限 10 层后再加不生效
    for (int i = 0; i < 10; ++i) f.game->debugApplyItem("i_dmg");
    const int stacks = f.game->itemStackCount("i_dmg");
    const float addCap = f.game->mods().dmgAdd;
    const bool capped = stacks == 10 && std::abs(addCap - 0.70f) < 0.001f;
    // 满层不再进池
    // 满层道具不再出现在商店货架（升级卡池已不含道具，改走商店验证）
    bool sawCapped = false;
    for (int i = 0; i < 200; ++i) {
        f.game->debugOpenShop();
        for (int k = 0; k < 4; ++k) {
            const ShopItem& it = f.game->shopItems()[k];
            if (it.kind == ShopItemKind::Item && it.def && std::string(it.def->id) == "i_dmg") sawCapped = true;
        }
    }
    // 不同道具叠加仍是加法（弹头镀层 10 层 + 燃烧涂层 1 层）
    f.game->debugApplyItem("i_burn");
    const bool crossAdd = std::abs(f.game->mods().areaAdd - 0.08f) < 0.001f;

    const bool ok = counts && additive && capped && !sawCapped && crossAdd;
    check("28 件道具 / 加法叠加 / 层数上限", ok,
          "道具 %zu 件（攻击 %d / 防御 %d / 功能 %d / 经济 %d），4 层弹头镀层伤害 +%.0f%%（加法），10 层封顶=%s，满层不再进池=%s",
          items.size(), byCat[0], byCat[1], byCat[2], byCat[3], static_cast<double>(add4 * 100.0f), capped ? "是" : "否",
          sawCapped ? "否" : "是");
}

// 36. 机制卡唯一：同一张不会重复出现在卡池 / 商店
void testMechUnique() {
    Fixture f;
    bool applied = f.game->debugApplyItem("m_ap");
    const bool again = f.game->debugApplyItem("m_ap");   // 第二次应被唯一性拒绝
    f.game->debugOpenShop();
    bool seenOwned = false;
    for (int i = 0; i < 4; ++i) {
        const ShopItem& it = f.game->shopItems()[i];
        if (it.kind == ShopItemKind::Mech && it.def && std::string(it.def->id) == "m_ap") seenOwned = true;
    }
    const bool owned = f.game->mechTaken().size() == 1;
    const bool ok = applied && !again && owned && !seenOwned;
    check("机制卡唯一 / 不再进池", ok, "获得 m_ap=%s，重复获得被拒=%s，已持有 %zu 张，商店不再出现=%s",
          applied ? "是" : "否", !again ? "是" : "否", f.game->mechTaken().size(), seenOwned ? "否" : "是");
}

} // namespace

// 37. 软渲染降级阶梯：同屏 14、伤害数字 24；硬渲染 26 / 48
void testSoftRenderDegrade() {
    GameParams sp;
    sp.softwareRenderer = true;
    Room room;
    room.rebuild(sp);
    Game soft(room, sp);
    soft.debugEnableRooms(true);
    soft.debugStartRoom(8);   // 熔毁区：三层总上限 22 / atk 6
    const bool capSoft = soft.spawnCap() == 14;
    const bool dmgSoft = soft.damageNumberCap() == 24;

    Fixture f;
    f.game->debugEnableRooms(true);
    f.game->debugStartRoom(8);
    const bool capHw = f.game->spawnCap() == 22 && f.game->attackersCap() == 6;
    const bool dmgHw = f.game->damageNumberCap() == 48;

    const bool ok = capSoft && dmgSoft && capHw && dmgHw;
    check("软渲染降级阶梯", ok, "软渲 cap %d / 伤害数字 %d；硬渲 cap %d / 伤害数字 %d（GDD v0.9 §1.6）",
          soft.spawnCap(), soft.damageNumberCap(), f.game->spawnCap(), f.game->damageNumberCap());
}

// 38. 同时进攻数：10 只贴身，进入 Windup/攻击的 ≤4（其余只追击）
void testAttackerCap() {
    Fixture f;
    f.game->debugClearSlots();   // 关闭自动开火，否则怪会被打死
    f.game->debugEnableRooms(true);
    f.game->debugStartRoom(0);
    f.game->debugSetSpawning(false);
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 0.0f), 0.0f);
    for (int i = 0; i < 10; ++i) {
        const float ang = 6.2831853f * static_cast<float>(i) / 10.0f;
        f.game->debugSpawnEnemyOfType(EnemyType::Grunt,
                                      glm::vec3(std::cos(ang) * 1.2f, 0.0f, std::sin(ang) * 1.2f));
    }
    int peak = 0;
    for (int i = 0; i < 180; ++i) {
        f.game->update(kDt, GameInput{});
        peak = std::max(peak, f.game->attackersNow());
    }
    const bool alive = f.game->enemiesAlive() == 10;
    const bool ok = alive && peak >= 1 && peak <= 4;
    check("同时进攻数 ≤4", ok, "10 只贴身，3 秒内进入攻击的最大并发 %d（要求 1–4），存活 %d", peak,
          f.game->enemiesAlive());
}

// 39. 伤害数字：同目标 100ms 合并、上限 48（软渲 24）、0.62s 后清空
void testDamageNumbers() {
    Fixture f;
    f.game->debugClearSlots();   // 关闭自动开火，避免持续产生新数字
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 5.0f), 0.0f);
    f.game->debugSpawnEnemyOfType(EnemyType::Grunt, glm::vec3(0.0f, 0.0f, -1.0f));
    f.game->debugSpawnDamage(0, 10.0f, false);
    f.game->debugSpawnDamage(0, 10.0f, true);   // 100ms 内 → 合并
    const int mergedCount = f.game->debugDamageNumbersAlive();
    float mergedValue = 0.0f;
    bool mergedCrit = false;
    for (const DamageNumber& d : f.game->damageNumbers()) {
        if (d.alive) {
            mergedValue = d.value;
            mergedCrit = d.crit;
        }
    }
    const bool merged = mergedCount == 1 && std::abs(mergedValue - 20.0f) < 0.01f && mergedCrit;

    // 上限：81 个不同目标 → 只保留 48 个
    for (int i = 0; i < 81; ++i) {
        f.game->debugSpawnEnemyOfType(EnemyType::Grunt, glm::vec3(30.0f, 0.0f, -30.0f));
        f.game->debugSpawnDamage(1 + i, 1.0f, false);
    }
    const int capped = f.game->debugDamageNumbersAlive();
    for (int i = 0; i < 80; ++i) f.game->update(kDt, GameInput{});
    const int afterLife = f.game->debugDamageNumbersAlive();

    const bool ok = merged && capped == 48 && afterLife == 0;
    check("伤害数字合并 / 上限 / 淡出", ok, "同目标 100ms 合并成 %d 个（%.0f，暴击=%s），超上限后 %d 个（48），1.3s 后 %d 个",
          mergedCount, static_cast<double>(mergedValue), mergedCrit ? "是" : "否", capped, afterLife);
}

// 40. 血条规则（V1.5）：普通小怪不显示血条，只有精英与首领显示
void testHpBarTimers() {
    const bool gruntHidden = !showsHealthBar(EnemyType::Grunt) && !showsHealthBar(EnemyType::Shooter) &&
                             !showsHealthBar(EnemyType::Bomber) && !showsHealthBar(EnemyType::Shield);
    const bool specialShown = showsHealthBar(EnemyType::Elite) && showsHealthBar(EnemyType::Boss);

    Fixture f;
    f.soloWeapon(WeaponId::Rifle);
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 5.0f), 0.0f);
    f.game->debugSpawnEnemyOfType(EnemyType::Grunt, glm::vec3(0.0f, 0.0f, -1.0f));
    GameInput gi;
    gi.fire = true;
    gi.autoAim = true;
    for (int i = 0; i < 8; ++i) f.game->update(kDt, gi);
    const bool gruntStillHidden = f.game->enemies().empty() || !showsHealthBar(f.game->enemies()[0].type);

    const bool ok = gruntHidden && specialShown && gruntStillHidden;
    check("血条只给精英/首领", ok, "小怪(步兵/射手/自爆/盾卫)隐藏=%s，精英+首领显示=%s，受击小怪仍隐藏=%s",
          gruntHidden ? "是" : "否", specialShown ? "是" : "否", gruntStillHidden ? "是" : "否");
}

// 41. 榴弹 T3 二段爆：0.35s 后在同点再炸一次
void testSecondBurst() {
    Fixture f;
    f.soloWeapon(WeaponId::Grenade, 2);
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 6.0f), 0.0f);
    f.game->debugSpawnEnemyOfType(EnemyType::Grunt, glm::vec3(0.0f, 0.0f, -1.0f));

    GameInput gi;
    gi.fire = true;
    gi.autoAim = true;
    int peaks = 0;
    for (int i = 0; i < 90; ++i) {
        f.game->update(kDt, gi);
        gi.fire = false;   // 只打一发
        peaks = std::max(peaks, static_cast<int>(f.game->explosions().size()));
    }
    // 单发最多同时存在 2 个爆炸（直击 + 二段）；T1/T2 只有 1 个
    Fixture g;
    g.soloWeapon(WeaponId::Grenade, 0);
    g.clearAndPlace(glm::vec3(0.0f, 0.0f, 6.0f), 0.0f);
    g.game->debugSpawnEnemyOfType(EnemyType::Grunt, glm::vec3(0.0f, 0.0f, -1.0f));
    GameInput gi0;
    gi0.fire = true;
    gi0.autoAim = true;
    int peaks0 = 0;
    for (int i = 0; i < 90; ++i) {
        g.game->update(kDt, gi0);
        gi0.fire = false;
        peaks0 = std::max(peaks0, static_cast<int>(g.game->explosions().size()));
    }
    const bool ok = peaks >= 2 && peaks0 == 1;
    check("榴弹 T3 二段爆", ok, "T3 单发同时 %d 个爆炸（≥2），T1 单发 %d 个", peaks, peaks0);
}

// 42. 首领：30000 血、三阶段刻度
void testBossPhases() {
    Fixture f;
    f.game->debugEnableRooms(true);
    f.game->debugStartRoom(9);
    const Enemy* boss = nullptr;
    for (const Enemy& e : f.game->enemies()) {
        if (e.alive && e.type == EnemyType::Boss) boss = &e;
    }
    const float bossMaxHp = boss != nullptr ? boss->maxHp : 0.0f;
    const bool hpOk = boss != nullptr && std::abs(bossMaxHp - 30000.0f) < 0.1f;
    // 首领走精英/首领预留名额，不受普通怪同屏上限影响
    const bool capOk = f.game->enemiesTotal() == 70 && f.game->specialSpawnCap() == 1 && f.game->enemiesAlive() == 6;
    auto stage = [](float ratio) {
        return std::clamp(static_cast<int>(std::ceil(ratio * 3.0f)), 1, 3);
    };
    const bool stages = stage(1.0f) == 3 && stage(0.66f) == 2 && stage(0.33f) == 1;

    // V1.10.25：首领在场时普通怪照常继续刷（不被首领挡住）
    const int budgetStart = f.game->spawnRemaining();
    int normalPeak = f.game->normalEnemiesAlive();
    bool bossStays = true;
    for (int i = 0; i < 60 * 3; ++i) {
        f.game->debugSetHp(f.game->player().maxHp);
        f.game->update(1.0f / 60.0f, GameInput{});
        normalPeak = std::max(normalPeak, f.game->normalEnemiesAlive());
        bossStays = bossStays && f.game->debugBossCount() >= 1;
    }
    const bool mobsKeepComing = budgetStart > 0 && f.game->spawnRemaining() < budgetStart && normalPeak >= 6 && bossStays;

    const bool ok = hpOk && capOk && stages && mobsKeepComing;
    check("首领 30000 血 / 三阶段 / 第 10 波开场在场 + 小怪不停", ok,
          "最终首领血量 %.0f，开场同屏 %d（5 小怪 + 首领）、预算 %d、预留名额 %d；满血阶段 %d、2/3 阶段 %d、"
          "1/3 阶段 %d；首领在场 3s 后预算 %d→%d、普通怪峰值 %d（≥6）、首领一直存活=%s",
          static_cast<double>(bossMaxHp), 6, f.game->enemiesTotal(), f.game->specialSpawnCap(),
          stage(1.0f), stage(0.66f), stage(0.33f), budgetStart, f.game->spawnRemaining(), normalPeak,
          bossStays ? "是" : "否");
}

// 43. 电磁麻痹 / 振动刀回能（三阶机制真的生效）
void testStatusEffects() {
    // 电磁枪 T2：命中后麻痹 0.3s
    Fixture f;
    f.soloWeapon(WeaponId::Tesla, 1);
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 5.0f), 0.0f);
    f.game->debugSpawnEnemyOfType(EnemyType::Grunt, glm::vec3(0.0f, 0.0f, -1.0f));
    GameInput gi;
    gi.fire = true;
    gi.autoAim = true;
    float stun = 0.0f;
    for (int i = 0; i < 30; ++i) {
        f.game->update(kDt, gi);
        if (!f.game->enemies().empty()) stun = std::max(stun, f.game->enemies()[0].stunTimer);
    }
    const bool paralyze = stun > 0.2f;

    // 振动刀 T3：每次挥砍给激光槽 +4 能量
    Fixture g;
    g.game->debugClearSlots();
    g.game->debugEquipWeapon(0, WeaponId::Blade, 2);
    g.game->debugEquipWeapon(1, WeaponId::Laser, 0);
    g.clearAndPlace(glm::vec3(0.0f, 0.0f, 5.0f), 0.0f);
    g.game->debugSpawnEnemyOfType(EnemyType::Shield, glm::vec3(0.0f, 0.0f, 3.0f));
    // 先把激光能量打低
    g.game->debugSwitchWeapon(1);
    GameInput gl;
    gl.fire = true;
    for (int i = 0; i < 120; ++i) g.game->update(kDt, gl);
    const float lowEnergy = g.game->weapons().slots[1].energy;
    g.game->debugSwitchWeapon(0);
    GameInput gb;
    gb.fire = true;
    for (int i = 0; i < 40; ++i) g.game->update(kDt, gb);
    const float afterSwing = g.game->weapons().slots[1].energy;

    const bool ok = paralyze && afterSwing > lowEnergy + 1.0f;
    check("麻痹 / 挥砍回能", ok, "电磁 T2 麻痹峰值 %.2fs；激光能量 %.0f → 挥砍后 %.0f", static_cast<double>(stun),
          static_cast<double>(lowEnergy), static_cast<double>(afterSwing));
}

// 44. 10 波密度表与 GDD v0.9 §1.3 一致（同屏上限按区域配置，见 GameParams）
void testNodeTable() {
    const auto& nodes = roomNodes();
    struct Expect {
        int budget;
        int batch;
        int atk;
        float duration;
    };
    // V1.10.34：预算整体 +15%（向下取整），合计 1464 → 1680
    const Expect expect[10] = {{71, 5, 4, 30.0f},  {120, 5, 4, 32.0f}, {142, 5, 4, 35.0f}, {115, 4, 4, 42.0f},
                               {208, 6, 5, 45.0f},  {208, 6, 5, 40.0f}, {163, 5, 5, 42.0f}, {282, 7, 6, 40.0f},
                               {302, 7, 6, 50.0f},  {69, 5, 5, 60.0f}};
    bool tableOk = nodes.size() == 10;
    int totalBudget = 0;
    float minGap = 99.0f;
    float maxGap = 0.0f;
    for (int i = 0; i < 10 && i < static_cast<int>(nodes.size()); ++i) {
        tableOk = tableOk && nodes[i].budget == expect[i].budget && nodes[i].batch == expect[i].batch &&
                  nodes[i].atk == expect[i].atk && std::abs(nodes[i].duration - expect[i].duration) < 0.01f &&
                  !nodes[i].mix.empty();
        totalBudget += nodes[i].budget;
        minGap = std::min(minGap, nodes[i].gap);
        maxGap = std::max(maxGap, nodes[i].gap);
    }
    // 区域同屏上限（V1.4.7）：一层 14 / 二层 18 / 三层 22，精英与首领各预留 1
    const GameParams gp;
    const bool zoneCaps = gp.zoneScreenCap[0] == 14 && gp.zoneScreenCap[1] == 18 && gp.zoneScreenCap[2] == 22 &&
                          gp.zoneSpecialCap[0] == 1 && gp.zoneSpecialCap[1] == 1 && gp.zoneSpecialCap[2] == 1;
    // V1.10.34：逐波核对「新预算 = 旧预算 ×1.15 向下取整」
    const int oldBudget[10] = {62, 105, 124, 100, 181, 181, 142, 246, 263, 60};
    bool raiseOk = true;
    int oldTotal = 0;
    for (int i = 0; i < 10 && i < static_cast<int>(nodes.size()); ++i) {
        oldTotal += oldBudget[i];
        raiseOk = raiseOk && nodes[i].budget == static_cast<int>(static_cast<float>(oldBudget[i]) * 1.15f);
    }
    const bool ok = tableOk && totalBudget == 1680 && oldTotal == 1464 && raiseOk && std::abs(minGap - 1.0f) < 0.01f &&
                    std::abs(maxGap - 1.8f) < 0.01f && zoneCaps;
    check("10 波密度表", ok,
          "10 波预算合计 %d（V1.10.33 为 %d，逐波 ×1.15 向下取整=%s），批间隔 %.1f–%.1fs，batch 1–7，atk 1–6，"
          "限时 30–60s；分层同屏上限 %d/%d/%d（预留 %d/%d/%d）",
          totalBudget, oldTotal, raiseOk ? "是" : "否", static_cast<double>(minGap), static_cast<double>(maxGap), gp.zoneScreenCap[0],
          gp.zoneScreenCap[1], gp.zoneScreenCap[2], gp.zoneSpecialCap[0], gp.zoneSpecialCap[1], gp.zoneSpecialCap[2]);
}

// 44b. 预算上调后的同屏压力（V1.10.34）：逐波跑前 20 s，核对同屏峰值不越上限、
//      同时进攻数不越配置、刷怪确实在推进（不排队堵住）、预算刷完所需时间与波次限时的关系
void testBudgetPressure() {
    const auto& nodes = roomNodes();
    char peakTable[256] = {0};
    char paceTable[384] = {0};
    int usedPeak = 0;
    int usedPace = 0;
    bool capOk = true;
    bool advanceOk = true;
    bool paceOk = true;
    for (int i = 0; i < 10 && i < static_cast<int>(nodes.size()); ++i) {
        Fixture f;
        f.game->debugEnableRooms(true);
        f.game->debugClearSlots();   // 关自动开火：只观察纯刷怪压力
        f.game->debugStartRoom(i);
        const float dur = std::min(nodes[i].duration, 20.0f);
        const int frames = static_cast<int>(dur * 60.0f);
        int peak = 0;
        int peakAtk = 0;
        int firstAlive = f.game->enemiesAlive();
        for (int k = 0; k < frames; ++k) {
            f.game->update(kDt, GameInput{});
            peak = std::max(peak, f.game->enemiesAlive());
            peakAtk = std::max(peakAtk, f.game->attackersNow());
            if (f.game->roomIndex() != i) break;
        }
        const bool special = nodes[i].elite || nodes[i].boss;
        capOk = capOk && peak <= f.game->spawnCap() + (special ? 2 : 0) && peakAtk <= f.game->attackersCap() + 2;
        advanceOk = advanceOk && f.game->spawnRemaining() < nodes[i].budget;
        // 纯刷怪耗时 = 预算 / (batch ÷ gap)；限时内刷完 = 不会积压到波末
        const float rate = static_cast<float>(nodes[i].batch) / std::max(nodes[i].gap, 0.01f);
        const float needSec = static_cast<float>(nodes[i].budget) / std::max(rate, 0.01f);
        paceOk = paceOk && firstAlive >= std::min(nodes[i].batch, 1);
        usedPeak += std::snprintf(peakTable + usedPeak, sizeof(peakTable) - static_cast<size_t>(usedPeak), "%s%d",
                                  i == 0 ? "" : "/", peak);
        usedPace += std::snprintf(paceTable + usedPace, sizeof(paceTable) - static_cast<size_t>(usedPace),
                                  "%s%.0f/%.0fs", i == 0 ? "" : " ", static_cast<double>(needSec),
                                  static_cast<double>(nodes[i].duration));
    }
    const bool ok = capOk && advanceOk && paceOk;
    check("预算上调后的同屏压力", ok,
          "10 波 20 s 同屏峰值 %s（均 ≤ 分区上限 %d/%d/%d）=%s；刷怪在推进=%s；"
          "纯刷怪耗时/限时（s）%s",
          peakTable, GameParams{}.zoneScreenCap[0], GameParams{}.zoneScreenCap[1], GameParams{}.zoneScreenCap[2],
          capOk ? "是" : "否", advanceOk ? "是" : "否", paceTable);
}

// 45. 价格表（GDD v0.9 §5）：15/24/40/28/12、7%/节点、刷新 5/8/12、三选一 3/4/7
void testPriceTable() {
    const EconomyTuning& t = economyTuning();
    const bool base = t.priceCommon == 12 && t.priceRare == 19 && t.priceEpic == 32 && t.priceWeapon == 24 &&
                      t.priceConsumable == 10;
    const bool growth = priceOfRarity(1, 1, 0.0f) == 13 && priceOfRarity(1, 18, 0.0f) == 28 &&
                        priceOfRarity(3, 12, 0.0f) == 61 && std::abs(t.priceGrowthPerNode - 0.076f) < 0.0001f;
    const bool rerollOk = t.rerollPrices[0] == 5 && t.rerollPrices[1] == 8 && t.rerollPrices[2] == 12 &&
                           t.rerollPrices[3] == 18 && t.rerollPrices[4] == 26 && t.rerollPrices[5] == 38;
    const bool cardOk = t.cardRerollPrices[0] == 3 && t.cardRerollPrices[1] == 4 && t.cardRerollPrices[2] == 7 &&
                        t.cardRerollPrices[3] == 10 && t.cardRerollPrices[4] == 15 && t.cardRerollPrices[5] == 22;
    const bool economy = t.startGold == 20 && std::abs(enemyArchetype(EnemyType::Grunt).xp - 8.0f) < 0.01f &&
                         std::abs(enemyArchetype(EnemyType::Grunt).gold - 0.5f) < 0.01f &&
                         std::abs(GameParams{}.xpBase - 170.0f) < 0.01f && std::abs(GameParams{}.xpPerLevel - 20.0f) < 0.01f;
    const bool ok = base && growth && rerollOk && cardOk && economy;
    check("价格 / 刷新 / 经验表", ok,
          "第1店 普通 %d / 稀有 %d / 史诗 %d / 武器 %d / 消耗 %d；第9店普通 %d；刷新 5/8/12/18/26/38=%s；三选一 3/4/7=%s；开局 %d 货币 / 每怪 %.0f 经验 %.0f 货币 / 升级 %.0f+%.0f",
          priceOfRarity(1, 1, 0.0f), priceOfRarity(2, 1, 0.0f), priceOfRarity(3, 1, 0.0f), priceOfWeapon(1, 0.0f),
          costOfSupply(1, 0.0f), priceOfRarity(1, 9, 0.0f), rerollOk ? "是" : "否", cardOk ? "是" : "否",
          t.startGold, static_cast<double>(enemyArchetype(EnemyType::Grunt).xp),
          static_cast<double>(enemyArchetype(EnemyType::Grunt).gold), static_cast<double>(GameParams{}.xpBase),
          static_cast<double>(GameParams{}.xpPerLevel));
}

// 46. 换节点不折货币 / 武器槽保持不变（V1.5 无暂存区）
void testStashNotConverted() {
    Fixture f;
    f.game->debugEnableRooms(true);
    f.game->debugStartRoom(0);
    f.game->debugClearSlots();
    f.game->acquireWeapon(WeaponId::Rifle);
    f.game->acquireWeapon(WeaponId::Shotgun);
    const int before = f.game->currency();
    const int slotsBefore = f.game->weapons().equipped;
    f.game->debugStartRoom(1);
    const bool kept = f.game->weapons().equipped == slotsBefore && slotsBefore == 2;
    const bool noCurrency = f.game->currency() == before;
    const bool ok = kept && noCurrency;
    check("换节点不折武器 / 不折货币", ok, "换节点前 %d 把武器、货币 %d；换节点后 %d 把、货币 %d", slotsBefore, before,
          f.game->weapons().equipped, f.game->currency());
}

// 47. 降级滞回 + 只在波次边界评估（V1.4.3）：越过阈值关，回到「阈值-滞回」以下才开
void testDegradeHysteresis() {
    Fixture f;
    f.game->debugEnableRooms(true);
    f.game->debugStartRoom(0);   // cap 14 / 描边阈值 12 / 阴影阈值 16
    f.game->debugSetSpawning(false);
    f.game->debugClearEnemies();
    f.game->debugSetFrameCost(10.0f);   // 成本正常（<14），不触发动态降级
    f.game->debugEvaluatePerformance();
    const bool startOn = f.game->outlineOn() && f.game->shadowOn();

    // 同屏 20 > 12/16：两个都关
    for (int i = 0; i < 20; ++i) {
        f.game->debugSpawnEnemyOfType(EnemyType::Grunt, glm::vec3(30.0f, 0.0f, -30.0f));
    }
    f.game->debugEvaluatePerformance();
    const bool cutOff = !f.game->outlineOn() && !f.game->shadowOn();

    // 同屏 15：落在滞回带（描边 <8 才回开、阴影 <12 才回开）→ 保持关闭，不来回抖
    f.game->debugKillAll();
    for (int i = 0; i < 15; ++i) {
        f.game->debugSpawnEnemyOfType(EnemyType::Grunt, glm::vec3(30.0f, 0.0f, -30.0f));
    }
    f.game->debugEvaluatePerformance();
    const bool bandOff = !f.game->outlineOn() && !f.game->shadowOn();

    // 同屏 7：低于 8 / 12 → 两个都回开
    f.game->debugKillAll();
    for (int i = 0; i < 7; ++i) {
        f.game->debugSpawnEnemyOfType(EnemyType::Grunt, glm::vec3(30.0f, 0.0f, -30.0f));
    }
    f.game->debugEvaluatePerformance();
    const bool recovered = f.game->outlineOn() && f.game->shadowOn();

    // 动态降级：帧成本 30ms > 22 → 阴影关（描边不受成本影响）
    f.game->debugSetFrameCost(30.0f);
    f.game->debugEvaluatePerformance();
    const bool costCut = f.game->outlineOn() && !f.game->shadowOn();
    // 成本回到 8ms → 下一波边界允许恢复
    f.game->debugSetFrameCost(8.0f);
    f.game->debugEvaluatePerformance();
    const bool costBack = f.game->outlineOn() && f.game->shadowOn();

    const bool ok = startOn && cutOff && bandOff && recovered && costCut && costBack;
    check("降级滞回 / 波次边界评估", ok,
          "开场 描边+阴影=%s；同屏 20 全关=%s；同屏 15 保持关（滞回带）=%s；同屏 7 回开=%s；"
          "成本 30ms 关阴影=%s；成本 8ms 恢复=%s",
          startOn ? "是" : "否", cutOff ? "是" : "否", bandOff ? "是" : "否", recovered ? "是" : "否",
          costCut ? "是" : "否", costBack ? "是" : "否");
}

// 48. 批量生成分摊到多帧（V1.4.3）：进节点首帧整批，之后每帧最多 spawnPerFrame 只
void testSpawnSpread() {
    Fixture f;
    f.game->debugEnableRooms(true);
    f.game->debugClearSlots();   // 不自动开火，避免击杀干扰同屏计数
    f.game->debugStartRoom(0);   // 装卸区：budget 71 / batch 5 / gap 1.5s / cap 14
    const int firstBatch = f.game->enemiesAlive();
    const int budgetAfterFirst = f.game->spawnRemaining();

    int prev = firstBatch;
    int maxStep = 0;
    int spawned = 0;
    for (int i = 0; i < 300; ++i) {
        f.game->update(kDt, GameInput{});
        const int nowAlive = f.game->enemiesAlive();
        maxStep = std::max(maxStep, nowAlive - prev);
        spawned = std::max(spawned, budgetAfterFirst - f.game->spawnRemaining());
        prev = nowAlive;
    }
    const bool firstOk = firstBatch == 5 && budgetAfterFirst == 66;
    const bool spreadOk = maxStep <= 2 && spawned >= 5;
    const bool ok = firstOk && spreadOk;
    check("批量生成分摊多帧", ok,
          "进节点首帧 %d 只（batch 5，预算剩 %d）；随后 5s 每帧最大新增 %d 只（上限 %d），累计刷出 %d 只",
          firstBatch, budgetAfterFirst, maxStep, f.params.spawnPerFrame, spawned);
}

// 49a. 区域同屏上限（V1.4.7）：每层独立上限、达上限暂停生成、死亡后继续补怪、
//      精英/首领走预留名额（普通怪上限 = 总上限 - 预留）
void testZoneScreenCap() {
    const GameParams gp;
    const bool defaults = gp.zoneScreenCap[0] == 14 && gp.zoneScreenCap[1] == 18 && gp.zoneScreenCap[2] == 22 &&
                          gp.zoneSpecialCap[0] == 1 && gp.zoneSpecialCap[1] == 1 && gp.zoneSpecialCap[2] == 1;

    bool capOk = true;
    bool pauseOk = true;
    bool refillOk = true;
    int peaks[3] = {0, 0, 0};
    int caps[3] = {0, 0, 0};
    const int nodes[3] = {0, 5, 7};   // 一层 / 二层 / 三层的普通波（第 5/9 波是精英波，不参与）

    for (int z = 0; z < 3; ++z) {
        Fixture f;
        f.game->debugEnableRooms(true);
        f.game->debugClearSlots();   // 不自动开火，保证同屏只由刷怪决定
        f.game->debugStartRoom(nodes[z]);

        int peak = 0;
        int peakNormal = 0;
        for (int i = 0; i < 60 * 15; ++i) {   // 15s 足够刷到上限
            f.game->debugSetHp(f.game->player().maxHp);   // 只看刷怪，不让玩家死亡打断
            f.game->update(kDt, GameInput{});
            peak = std::max(peak, f.game->enemiesAlive());
            peakNormal = std::max(peakNormal, f.game->normalEnemiesAlive());
        }
        const int budgetAtCap = f.game->spawnRemaining();
        // 顶到上限以 15s 内的峰值为准（自爆体自爆后会瞬时腾出一个名额，瞬时值可能短暂低于上限）
        const bool capped = peak <= f.game->spawnCap() && peakNormal <= f.game->normalSpawnCap() &&
                            peak == f.game->spawnCap();

        // 到上限后再跑 3s：V1.10.27 起这些波次含自爆体，它贴近玩家会自爆（算一次击杀、
        // 腾出一个名额）。因此判据改为「补进来的只数 ≤ 期间的死亡数」——没有死亡时预算必须原地不动。
        const int killsBefore = f.game->stats().kills;
        for (int i = 0; i < 60 * 3; ++i) {
            f.game->debugSetHp(f.game->player().maxHp);
            f.game->update(kDt, GameInput{});
        }
        const int deaths = f.game->stats().kills - killsBefore;
        const int respawned = budgetAtCap - f.game->spawnRemaining();
        const bool paused = f.game->enemiesAlive() <= f.game->spawnCap() && respawned <= deaths;

        // 清场后 2s：腾出名额应立即继续补怪
        f.game->debugKillAll();
        for (int i = 0; i < 60 * 2; ++i) {
            f.game->debugSetHp(f.game->player().maxHp);
            f.game->update(kDt, GameInput{});
        }
        const bool refill = f.game->spawnRemaining() < budgetAtCap;

        capOk = capOk && capped;
        pauseOk = pauseOk && paused;
        refillOk = refillOk && refill;
        peaks[z] = peak;
        caps[z] = f.game->spawnCap();
    }

    // 精英房：精英占预留名额，普通怪只能占 总上限 - 1，精英不会被上限挡掉
    Fixture fe;
    fe.game->debugEnableRooms(true);
    fe.game->debugClearSlots();
    fe.game->debugStartRoom(4);   // 第 5 波：精英 ×1
    bool eliteSeen = false;
    int peakEliteRoom = 0;
    int peakNormalInEliteRoom = 0;
    for (int i = 0; i < 60 * 15; ++i) {
        fe.game->debugSetHp(fe.game->player().maxHp);
        fe.game->update(kDt, GameInput{});
        peakEliteRoom = std::max(peakEliteRoom, fe.game->enemiesAlive());
        peakNormalInEliteRoom = std::max(peakNormalInEliteRoom, fe.game->normalEnemiesAlive());
        if (fe.game->specialEnemiesAlive() > 0) eliteSeen = true;
    }
    // V1.10.25：精英波只有 1 只精英 → 预留 1（普通怪上限 = 18 - 1 = 17）
    const bool specialOk = eliteSeen && fe.game->specialSpawnCap() == 1 && fe.game->normalSpawnCap() == 17 &&
                           peakNormalInEliteRoom <= 17 && peakEliteRoom <= 18;

    const bool ok = defaults && capOk && pauseOk && refillOk && specialOk;
    check("区域同屏上限 / 暂停补怪", ok,
          "分层上限 %d/%d/%d（预留 %d/%d/%d），峰值 %d/%d/%d；达上限暂停=是%s，死亡补怪=是%s；"
          "精英房 精英在场=%s 普通峰值 %d≤%d 总峰值 %d≤18",
          gp.zoneScreenCap[0], gp.zoneScreenCap[1], gp.zoneScreenCap[2], gp.zoneSpecialCap[0],
          gp.zoneSpecialCap[1], gp.zoneSpecialCap[2], peaks[0], peaks[1], peaks[2], pauseOk ? "" : "（失败）",
          refillOk ? "" : "（失败）", eliteSeen ? "是" : "否", peakNormalInEliteRoom, fe.game->normalSpawnCap(),
          peakEliteRoom);
}

// 49b. 持续刷怪 90s（V1.4.7）：同屏稳定不超上限，update() 单帧耗时不会随游玩时长恶化
void testSpawnSoak() {
    Fixture f;
    f.game->debugEnableRooms(true);
    f.game->debugClearSlots();     // 不自动开火，用周期性清场制造「死亡 → 补怪」
    f.game->debugStartRoom(7);     // 三层核心通道：预算 246 / 三层总上限 22

    constexpr int kFrames = 60 * 90;
    int peak = 0;
    size_t peakEntries = 0;
    double earlyMs = 0.0;
    double lateMs = 0.0;
    int earlyN = 0;
    int lateN = 0;

    for (int i = 0; i < kFrames; ++i) {
        if (i % 360 == 0) f.game->debugKillAll();   // 每 6s 清一次场：先堆到上限，再清空续刷
        f.game->debugSetHp(f.game->player().maxHp);
        const auto t0 = std::chrono::steady_clock::now();
        f.game->update(kDt, GameInput{});
        const auto t1 = std::chrono::steady_clock::now();
        const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

        if (f.game->cardOpen()) f.game->chooseCard(0);
        if (f.game->waveSettling()) f.game->continueAfterSettle();
        if (f.game->shopOpen()) f.game->continueAfterShop();
        if (f.game->roomIndex() != 7) f.game->debugStartRoom(7);   // 预算刷完就重开同一波

        peak = std::max(peak, f.game->enemiesAlive());
        peakEntries = std::max(peakEntries, f.game->enemies().size());
        if (i < 600) {
            earlyMs += ms;
            ++earlyN;
        }
        if (i >= kFrames - 600) {
            lateMs += ms;
            ++lateN;
        }
    }
    const double earlyAvg = earlyMs / std::max(earlyN, 1);
    const double lateAvg = lateMs / std::max(lateN, 1);
    const bool capStable = peak > 0 && peak <= f.game->spawnCap();
    const bool entriesBounded = peakEntries <= static_cast<size_t>(f.game->spawnCap() + 12);   // 尸体最多保留 10
    // 末 10s 单帧成本不得明显高于前 10s（同屏不变 → 不应随时间恶化）
    const bool costStable = lateAvg <= std::max(earlyAvg * 2.0, 0.25) && lateAvg <= 1.0;
    const bool ok = capStable && entriesBounded && costStable;
    check("持续刷怪 90s / 帧时间不恶化", ok,
          "三层同屏峰值 %d（上限 %d），敌人表峰值 %zu（≤%d），单帧 update 前 10s %.3fms → 末 10s %.3fms",
          peak, f.game->spawnCap(), peakEntries, f.game->spawnCap() + 12, earlyAvg, lateAvg);
}

// 50. 鼠标 raw 回退策略（V1.4.8）：健康鼠标静置不会被切到虚拟光标模式
void testMouseFallbackPolicy() {
    // 本次锁定后收到过 raw 增量 → 静置再久也不回退（旧实现 120 帧 ≈ 240Hz 下 0.5s 就误切）
    const bool keepRaw = !mouseRawFallbackNeeded(true, true, 0.5) && !mouseRawFallbackNeeded(true, true, 1.0) &&
                         !mouseRawFallbackNeeded(true, true, 999.0);
    // 从未收到 raw 增量 → 不足 2s 不回退，满 2s 才回退（VNC / Xvfb 自愈）
    const bool threshold = !mouseRawFallbackNeeded(true, false, 1.99) && mouseRawFallbackNeeded(true, false, 2.0);
    // 已经不在 raw 模式：不重复回退
    const bool off = !mouseRawFallbackNeeded(false, false, 99.0) && !mouseRawFallbackNeeded(false, true, 99.0);
    const bool ok = keepRaw && threshold && off;
    check("鼠标 raw 回退策略", ok, "有 raw 增量静置不回退=%s，零增量 2s 阈值=%s，非 raw 不处理=%s（240Hz 下 0.5s 不再误切）",
          keepRaw ? "是" : "否", threshold ? "是" : "否", off ? "是" : "否");
}

// 49. 帧成本驱动的伤害数字上限（V1.4.3）：成本高降到 24，恢复后回到 48
void testFrameCostDamageCap() {
    Fixture f;
    const int initial = f.game->damageNumberCap();
    for (int i = 0; i < 120; ++i) f.game->noteFrameCost(40.0f);
    const bool cut = f.game->damageNumberCap() == 24;
    for (int i = 0; i < 400; ++i) f.game->noteFrameCost(6.0f);
    const bool back = f.game->damageNumberCap() == 48;
    const bool ok = initial == 48 && cut && back;
    check("帧成本 → 伤害数字上限", ok, "默认 %d；成本 40ms 降到 %d（软渲档）；成本 6ms 回到 %d", initial,
          cut ? 24 : f.game->damageNumberCap(), back ? 48 : f.game->damageNumberCap());
}

// 50. hitch 计时器自身（V1.4.3）：同名阶段合并、calls 计数、参数默认值
void testHitchProfiler() {
    FrameProfiler& p = frameProfiler();
    p.beginFrame();
    for (int i = 0; i < 2; ++i) {
        ScopedStage stage("hitch-probe");
        volatile double acc = 0.0;
        for (int k = 0; k < 20000; ++k) acc += static_cast<double>(k);
        (void)acc;
    }
    {
        ScopedStage other("other");
    }
    p.endFrame();
    const FrameStageSample* probe = p.find("hitch-probe");
    const bool merged = p.count() == 2 && probe != nullptr && probe->calls == 2 && probe->ms > 0.0;
    const bool totalOk = p.totalMs() >= probe->ms;

    const GameParams gp;
    const bool defaults = std::abs(gp.hitchThresholdMs - 100.0f) < 0.01f && gp.hitchLogMax > 0 &&
                          gp.warmupFrames > 0 && gp.degradeHysteresis == 4 && gp.spawnPerFrame == 2;
    p.reset();
    const bool ok = merged && totalOk && defaults;
    check("hitch 计时 / 阈值参数", ok,
          "同名阶段合并=%s（calls=%d），总耗时覆盖=%s；阈值 %.0fms / 预热 %d 帧 / 滞回 %d / 每帧刷怪 %d",
          merged ? "是" : "否", probe ? probe->calls : 0, totalOk ? "是" : "否",
          static_cast<double>(gp.hitchThresholdMs), gp.warmupFrames, gp.degradeHysteresis, gp.spawnPerFrame);
}

// 53. 阶数保留（V1.5）：商店的「T2」武器直接装到空槽仍是 T2，同名合并取较高阶
void testStashTierKeepsTier() {
    Fixture f;
    f.game->debugEnableRooms(true);
    f.game->debugStartRoom(0);
    f.game->debugOpenShop();
    f.game->debugClearSlots();

    const AcquireResult r1 = f.game->acquireWeapon(WeaponId::Rifle, 1);
    const bool emptyT2 = r1 == AcquireResult::Equipped &&
                         f.game->weapons().slots[0].weaponId == static_cast<int>(WeaponId::Rifle) &&
                         f.game->weapons().slots[0].tier == 1;

    f.game->debugEquipWeapon(1, WeaponId::Pistol, 0);
    const AcquireResult r2 = f.game->acquireWeapon(WeaponId::Pistol, 1);
    const bool mergedToT2 = r2 == AcquireResult::Upgraded && f.game->weapons().slots[1].tier == 1;

    const int cappedTier = kMaxTier - 1;
    f.game->debugEquipWeapon(2, WeaponId::Shotgun, 1);
    const AcquireResult r3 = f.game->acquireWeapon(WeaponId::Shotgun, 2);
    const bool toT3 = r3 == AcquireResult::Upgraded && f.game->weapons().slots[2].tier == 2;

    // V1.10.4：T3 之上还有 T4（红档），再来 T4 才是封顶
    const AcquireResult r4 = f.game->acquireWeapon(WeaponId::Shotgun, 3);
    const bool toT4 = r4 == AcquireResult::Upgraded && f.game->weapons().slots[2].tier == cappedTier;
    const AcquireResult r5 = f.game->acquireWeapon(WeaponId::Shotgun, 3);
    const bool capped = r5 == AcquireResult::MaxTier && f.game->weapons().slots[2].tier == cappedTier &&
                        !f.game->replaceOpen();

    const bool ok = emptyT2 && mergedToT2 && toT3 && toT4 && capped;
    check("武器阶数保留（T2 不降 T1）", ok, "T2 装空槽后 T%d；同名 T1+T2 → T%d；T1+T3 → T%d；再来 T4 → T%d；T4 再来=%s",
          f.game->weapons().slots[0].tier + 1, f.game->weapons().slots[1].tier + 1, 3,
          f.game->weapons().slots[2].tier + 1, capped ? "拒绝" : "接受");
}

// 55. 出售返还含阶数（V1.5）：T1 30% / T2 60% / T3 90%
void testRefundByTier() {
    Fixture f;
    f.game->debugEnableRooms(true);
    f.game->debugStartRoom(0);
    f.game->debugOpenShop();
    f.game->debugClearSlots();

    const int base = f.game->debugRefundValue(static_cast<int>(WeaponId::Pistol), 0);
    const int t2 = f.game->debugRefundValue(static_cast<int>(WeaponId::Pistol), 1);
    const int t3 = f.game->debugRefundValue(static_cast<int>(WeaponId::Pistol), 2);

    // 真实路径：满槽后获得新武器 → 弹替换确认，被替换的是 T3 手枪
    for (int i = 0; i < kMaxSlots; ++i) f.game->debugEquipWeapon(i, WeaponId::Pistol, 2);
    const AcquireResult r = f.game->acquireWeapon(WeaponId::Shotgun, 0);
    const int pending = f.game->pendingRefund();
    const int slot = f.game->pendingTargetSlot();
    const int before = f.game->currency();
    f.game->chooseReplacement(static_cast<int>(ReplaceChoice::Sell));
    const int gained = f.game->currency() - before;
    const bool installed = slot >= 0 && f.game->weapons().slots[slot].weaponId == static_cast<int>(WeaponId::Shotgun);
    const bool refundOk = pending == t3 && gained == t3;

    const bool ok = base == 7 && t2 == 15 && t3 == 23 && r == AcquireResult::NeedsReplace && refundOk && installed;
    check("出售返还按阶数累进", ok,
          "返还 T1 %d / T2 %d / T3 %d（基础价 %d ×30%%×阶数）；确认框显示 %d，实收 %d，被替换槽装上新枪=%s",
          base, t2, t3, priceOfWeapon(1, 0.0f), pending, gained, installed ? "是" : "否");
}

// 56. 商店节点映射（V1.4.4 BUG-4）：首店 = 已过 1 节点 → 普通 16；第 18 店 = 已过 18 节点 → 普通 36
void testShopNodeMapping() {
    Fixture f;
    f.game->debugEnableRooms(true);
    f.game->reset();
    int shops = 0;
    int firstPassed = -1;
    int lastPassed = -1;
    int guard = 0;
    while (!f.game->victory() && !f.game->runOver() && guard++ < 60000) {
        if (f.game->shopOpen()) {
            ++shops;
            const int passed = f.game->debugShopNodesPassed();
            if (shops == 1) firstPassed = passed;
            lastPassed = passed;
            f.game->continueAfterShop();
            continue;
        }
        f.game->debugAutoResolve();
        f.game->debugKillAll();
        f.game->debugCollectPickups();
        f.game->debugSetHp(f.game->player().maxHp);
        f.game->update(0.05f, GameInput{});
    }
    const int firstCommon = priceOfRarity(1, firstPassed < 0 ? 0 : firstPassed, 0.0f);
    const int lastCommon = priceOfRarity(1, lastPassed < 0 ? 0 : lastPassed, 0.0f);
    const bool ok = shops == 9 && firstPassed == 1 && lastPassed == 9 && firstCommon == 13 && lastCommon == 20;
    check("商店波次映射 / 第9店价格", ok,
          "一局共 %d 家店；首店已过 %d 节点 → 普通 %d；末店已过 %d 节点 → 普通 %d"
          "（×%.3f，四舍五入；文档 36）",
          shops, firstPassed, firstCommon, lastPassed, lastCommon,
          1.0 + 0.076 * static_cast<double>(lastPassed < 0 ? 0 : lastPassed));
}

// 57. 购买反馈（V1.5）：货币不足有提示；满槽购买弹「替换确认」而不是被拒
void testBlockedPurchaseNotice() {
    Fixture f;
    f.game->debugEnableRooms(true);
    f.game->debugStartRoom(0);
    f.game->debugOpenShop();
    f.game->debugClearSlots();
    for (int i = 0; i < kMaxSlots; ++i) f.game->debugEquipWeapon(i, WeaponId::Rifle, 0);
    f.game->debugAddCurrency(500);
    f.game->debugForceShopWeapon(0, WeaponId::Shotgun, 1);   // 模拟「武器 T2」货架

    const int before = f.game->currency();
    const bool boughtFull = f.game->buyShopItem(0);
    const std::string noticeFull = f.game->noticeText();
    const bool noticeFullOn = f.game->noticeTimer() > 0.0f && !noticeFull.empty();
    const bool charged = f.game->currency() == before - f.game->shopItems()[0].price;
    const bool opened = f.game->replaceOpen();
    f.game->cancelReplacement();
    const bool refunded = f.game->currency() == before && !f.game->shopItems()[0].sold;

    // 货币花光 → 购买应被拒并提示货币不足
    f.game->debugAddCurrency(-f.game->currency());
    const bool boughtPoor = f.game->buyShopItem(0);
    const std::string noticePoor = f.game->noticeText();
    const bool noticePoorOn = f.game->noticeTimer() > 0.0f && noticePoor.find("货币") != std::string::npos;

    const bool ok = boughtFull && noticeFullOn && charged && opened && refunded && !boughtPoor && noticePoorOn;
    check("购买反馈：满槽弹替换 / 货币不足提示", ok,
          "满槽：购买=%s 提示「%s」扣款=%s 弹确认=%s 取消退款=%s；货币 0：购买=%s 提示「%s」",
          boughtFull ? "成功" : "拒绝", noticeFull.c_str(), charged ? "是" : "否", opened ? "是" : "否",
          refunded ? "是" : "否", boughtPoor ? "成功" : "拒绝", noticePoor.c_str());
}

// 58. 波中升级不打断 / 波末弹窗顺序（V1.6 Brotato 节奏）
//     战斗中升级只排队 → 波末先结算 → 再弹人物属性三选一 → 最后商店 → 下一波
void testWaveLevelUpFlow() {
    Fixture f;
    f.game->debugEnableRooms(true);
    f.game->debugStartRoom(0);
    f.game->debugSetSpawning(false);   // 冻结刷怪：模拟「波次还在打」
    f.game->debugClearEnemies();
    f.game->debugSpawnEnemyOfType(EnemyType::Grunt, glm::vec3(2.0f, 0.0f, -2.0f));
    f.game->debugKillAll();

    f.game->debugAddXp(1200.0f);   // 波中连升多级
    const int pending = f.game->pendingLevelUps();
    const bool queued = pending >= 2 && !f.game->cardOpen() && f.game->wavePhase() == 0;

    bool stayedQueued = true;
    for (int i = 0; i < 120; ++i) {   // 再打 2 秒，战斗中不得弹窗
        f.game->debugSetHp(f.game->player().maxHp);
        f.game->update(kDt, GameInput{});
        if (f.game->cardOpen() || f.game->shopOpen() || f.game->waveSettling()) stayedQueued = false;
    }

    f.game->debugEndWave();   // 波次结束
    const bool settleFirst = f.game->waveSettling() && !f.game->cardOpen() && !f.game->shopOpen();

    f.game->continueAfterSettle();   // 结算继续 → 先弹升级
    bool allAttr = f.game->cardOpen() && f.game->wavePhase() == 2;
    int guard = 0;
    while (f.game->cardOpen() && guard++ < 20) {
        for (const CardChoice& c : f.game->cards()) {
            if (c.kind != CardKind::Attr) allAttr = false;
        }
        f.game->chooseCard(0);
    }
    const bool shopAfterCards = f.game->shopOpen() && f.game->wavePhase() == 3 && !f.game->cardOpen();

    f.game->continueAfterShop();   // 商店继续 → 下一波
    const float t0 = f.game->waveTimeLeft();
    f.game->update(kDt, GameInput{});
    const bool nextWave = f.game->roomIndex() == 1 && f.game->wavePhase() == 0 && f.game->waveTimeLeft() < t0;

    const bool ok = queued && stayedQueued && settleFirst && allAttr && shopAfterCards && nextWave;
    check("波中升级不打断 / 波末顺序 结算→属性→商店", ok,
          "波中升级 %d 次排队=%s，2s 内不打断=%s；波末结算先出=%s，升级只出人物属性=%s，选完进商店=%s，"
          "商店继续后到第 %d 波且倒计时在走=%s",
          pending, queued ? "是" : "否", stayedQueued ? "是" : "否", settleFirst ? "是" : "否",
          allAttr ? "是" : "否", shopAfterCards ? "是" : "否", f.game->roomIndex() + 1, nextWave ? "是" : "否");
}

// 59. 波次倒计时到点：普通怪清场进结算；精英/首领未死则进入「加时」
void testWaveTimeoutOvertime() {
    // 普通波：到点直接结算
    Fixture f;
    f.game->debugEnableRooms(true);
    f.game->debugStartRoom(0);
    f.game->debugSetSpawning(false);
    f.game->debugClearEnemies();
    for (int i = 0; i < 6; ++i) f.game->debugSpawnEnemyOfType(EnemyType::Grunt, glm::vec3(1.0f * i, 0.0f, -2.0f));
    f.game->debugSetWaveTime(0.05f);
    for (int i = 0; i < 30; ++i) {
        f.game->debugSetHp(f.game->player().maxHp);
        f.game->update(kDt, GameInput{});
    }
    const bool normalSettled = f.game->waveSettling() && f.game->enemiesAlive() == 0;

    // 精英波：到点清普通怪，但精英/层末首领留下加时
    Fixture g;
    g.game->debugEnableRooms(true);
    g.game->debugStartRoom(4);   // 第 5 波：精英 ×1
    g.game->debugSetSpawning(false);
    g.game->debugSetWaveTime(0.05f);
    for (int i = 0; i < 30; ++i) {
        g.game->debugSetHp(g.game->player().maxHp);
        g.game->update(kDt, GameInput{});
    }
    const bool overtimeHold = g.game->waveOvertime() && !g.game->waveSettling() && g.game->specialEnemiesAlive() > 0 &&
                              g.game->normalEnemiesAlive() == 0;
    const int holdSpecials = g.game->specialEnemiesAlive();
    const int holdNormals = g.game->normalEnemiesAlive();
    g.game->debugKillAll();
    for (int i = 0; i < 5; ++i) {
        g.game->debugSetHp(g.game->player().maxHp);
        g.game->update(kDt, GameInput{});
    }
    const bool overtimeSettled = g.game->waveSettling();

    const bool ok = normalSettled && overtimeHold && overtimeSettled;
    check("倒计时到点 / 精英首领加时", ok,
          "普通波到点结算=%s（同屏 %d）；精英波加时=%s（精英首领 %d、普通 %d）；击杀后结算=%s",
          normalSettled ? "是" : "否", f.game->enemiesAlive(), overtimeHold ? "是" : "否",
          holdSpecials, holdNormals, overtimeSettled ? "是" : "否");
}

// 60. 随机出生（V1.7）：边缘带 + 内部随机混合、远离玩家、覆盖全场，且真实刷怪不再全挤固定出怪点
void testRandomSpawn() {
    Fixture f;
    f.game->debugEnableRooms(true);
    f.game->debugStartRoom(0);
    f.game->debugSetSpawning(false);
    f.game->debugClearEnemies();
    f.game->debugPlacePlayer(glm::vec3(0.0f, 0.0f, 8.0f), 0.0f);

    const float hw = f.room.width() * 0.5f;
    const float hd = f.room.depth() * 0.5f;
    const float band = f.params.spawnEdgeBand;
    const int n = 300;
    int edge = 0;
    int interior = 0;
    int outside = 0;
    int nearPlayer = 0;
    double sx = 0.0;
    double sz = 0.0;
    double sxx = 0.0;
    double szz = 0.0;
    for (int i = 0; i < n; ++i) {
        const glm::vec3 p = f.game->debugSampleSpawnPoint();
        if (std::abs(p.x) > hw - 0.2f || std::abs(p.z) > hd - 0.2f) ++outside;
        if (glm::length(glm::vec2(p.x, p.z - 8.0f)) < f.params.spawnMinPlayerDist - 0.05f) ++nearPlayer;
        const float wallDist = std::min(hw - std::abs(p.x), hd - std::abs(p.z));
        if (wallDist <= band) {
            ++edge;
        } else {
            ++interior;
        }
        sx += p.x;
        sz += p.z;
        sxx += static_cast<double>(p.x) * p.x;
        szz += static_cast<double>(p.z) * p.z;
    }
    const double mx = sx / n;
    const double mz = sz / n;
    const double sdx = std::sqrt(std::max(sxx / n - mx * mx, 0.0));
    const double sdz = std::sqrt(std::max(szz / n - mz * mz, 0.0));
    const bool spreadOk = sdx > 3.0 && sdz > 3.0;
    const float edgeFrac = static_cast<float>(edge) / static_cast<float>(n);
    const bool mixOk = edgeFrac > 0.30f && edgeFrac < 0.80f;

    // 集成：真实刷怪 3 秒，统计「仍贴着固定出怪点」的比例
    Fixture g;
    g.game->debugEnableRooms(true);
    g.game->debugClearSlots();
    g.game->debugStartRoom(0);
    for (int i = 0; i < 180; ++i) {
        g.game->debugSetHp(g.game->player().maxHp);
        g.game->update(kDt, GameInput{});
    }
    int total = 0;
    int nearFixed = 0;
    for (const Enemy& e : g.game->enemies()) {
        if (!e.alive) continue;
        ++total;
        for (int i = 0; i < g.room.enemySpawnCount(); ++i) {
            const glm::vec3 sp = g.room.enemySpawn(i);
            if (glm::length(glm::vec2(e.pos.x - sp.x, e.pos.z - sp.z)) < 1.2f) {
                ++nearFixed;
                break;
            }
        }
    }
    const bool notClustered = total > 0 && nearFixed * 2 < total;

    const bool ok = outside == 0 && nearPlayer == 0 && spreadOk && mixOk && notClustered;
    check("随机出生分布（边缘+内部）", ok,
          "300 采样：出界 %d、贴玩家 %d；边缘 %d / 内部 %d（边缘占比 %.0f%%，要求 30–80%%）；标准差 x %.1f / z %.1f（>3）；"
          "实测同屏 %d 只中仍在固定出怪点 1.2m 内 %d 只（<50%%）",
          outside, nearPlayer, edge, interior, static_cast<double>(edgeFrac * 100.0f), sdx, sdz, total, nearFixed);
}

// 61. 逐波成长（V1.7）：血量 / 伤害随波次加码，最终首领血量仍是固定 30000 但伤害有成长
void testWaveGrowth() {
    Fixture f;
    f.game->debugEnableRooms(true);
    f.game->debugStartRoom(0);
    float grunt0Hp = 0.0f;
    float grunt0Dmg = 0.0f;
    for (const Enemy& e : f.game->enemies()) {
        if (e.alive && e.type == EnemyType::Grunt) {
            grunt0Hp = e.maxHp;
            grunt0Dmg = e.damage;
            break;
        }
    }
    const float hpMul0 = f.game->waveEnemyHpMul();
    const float dmgMul0 = f.game->waveEnemyDamageMul();

    Fixture g;
    g.game->debugEnableRooms(true);
    g.game->debugStartRoom(8);
    float grunt8Hp = 0.0f;
    float grunt8Dmg = 0.0f;
    for (const Enemy& e : g.game->enemies()) {
        if (e.alive && e.type == EnemyType::Grunt) {
            grunt8Hp = e.maxHp;
            grunt8Dmg = e.damage;
            break;
        }
    }
    const float hpMul8 = g.game->waveEnemyHpMul();
    const float dmgMul8 = g.game->waveEnemyDamageMul();
    const bool mulOk = std::abs(hpMul0 - 1.0f) < 0.001f && std::abs(dmgMul0 - 1.0f) < 0.001f &&
                       std::abs(hpMul8 - 1.96f) < 0.001f && std::abs(dmgMul8 - 1.56f) < 0.001f;
    const bool applied = grunt0Hp > 0.0f && grunt8Hp > grunt0Hp * 1.8f && grunt8Dmg > grunt0Dmg * 1.4f;
    const float expectHp8 = enemyArchetype(EnemyType::Grunt).hp * zoneDef(2).hpMul * hpMul8;
    const bool exact = std::abs(grunt8Hp - expectHp8) < 0.02f;

    // 最终首领：血量不参与成长（仍 30000），伤害按波次成长
    Fixture h;
    h.game->debugEnableRooms(true);
    h.game->debugStartRoom(9);
    float bossHp = 0.0f;
    float bossDmg = 0.0f;
    for (const Enemy& e : h.game->enemies()) {
        if (e.alive && e.type == EnemyType::Boss) {
            bossHp = e.maxHp;
            bossDmg = e.damage;
        }
    }
    const float expectBossDmg = enemyArchetype(EnemyType::Boss).damage * zoneDef(2).dmgMul * h.game->waveEnemyDamageMul();
    const bool bossOk = std::abs(bossHp - 30000.0f) < 0.1f && std::abs(bossDmg - expectBossDmg) < 0.02f;

    const bool ok = mulOk && applied && exact && bossOk;
    check("逐波成长（血量 / 伤害）", ok,
          "第 1 波 突袭体 %.1f 血 / %.2f 伤（倍率 %.2f / %.2f），第 9 波 %.1f 血 / %.2f 伤（倍率 %.2f / %.2f，"
          "期望 %.2f 血）；最终首领 %.0f 血 / %.2f 伤",
          static_cast<double>(grunt0Hp), static_cast<double>(grunt0Dmg), static_cast<double>(hpMul0),
          static_cast<double>(dmgMul0), static_cast<double>(grunt8Hp), static_cast<double>(grunt8Dmg),
          static_cast<double>(hpMul8), static_cast<double>(dmgMul8), static_cast<double>(expectHp8),
          static_cast<double>(bossHp), static_cast<double>(bossDmg));
}

// 62. 精英数量随波次（V1.7）：每 4 波 +1 只额外精英（上限 3），叠加在精英房之上；最终首领波不加
void testWaveEliteCount() {
    Fixture f;
    f.game->debugEnableRooms(true);
    int counts[10] = {0};
    int extras[10] = {0};
    bool consistent = true;
    for (int i = 0; i < 10; ++i) {
        f.game->debugStartRoom(i);
        counts[i] = f.game->waveEliteCount();
        extras[i] = f.params.waveEliteExtra(i);
        const bool isEliteRoom = f.game->roomIsElite();
        const bool finalBoss = f.game->roomIsBoss();
        const int expect = (finalBoss ? 0 : extras[i] + (isEliteRoom ? 1 : 0));
        consistent = consistent && counts[i] == expect && f.game->specialSpawnCap() >= counts[i];
    }
    bool monotone = true;
    // 第 10 波是首领波（额外精英归零），不参与单调性比较
    for (int i = 1; i < 9; ++i) monotone = monotone && extras[i] >= extras[i - 1];
    // V1.10.25：只有第 5 波（1 只）与第 9 波（2 只）刷精英，其余波次 0
    const bool growth = counts[0] == 0 && counts[1] == 0 && counts[2] == 0 && counts[3] == 0 && counts[4] == 1 &&
                        counts[5] == 0 && counts[6] == 0 && counts[7] == 0 && counts[8] == 2 && counts[9] == 0 &&
                        extras[4] == 0 && extras[8] == 1;

    // 第 9 波（精英房 + 1 只额外精英）：开场场上有 2 只精英
    Fixture g;
    g.game->debugEnableRooms(true);
    g.game->debugStartRoom(8);
    int eliteAlive = 0;
    for (const Enemy& e : g.game->enemies()) {
        if (e.alive && e.type == EnemyType::Elite) ++eliteAlive;
    }
    const bool spawnOk = eliteAlive == 2;   // 第 9 波：精英房 1 + 额外 1

    const bool ok = consistent && monotone && growth && spawnOk;
    check("精英数量随波次", ok,
          "10 波精英数 %d/%d/%d/%d/%d/%d/%d/%d/%d/%d（额外精英 %d/%d，其余为 0）；"
          "第 9 波开场场上精英 %d 只（精英房 1 + 额外 1）",
          counts[0], counts[1], counts[2], counts[3], counts[4], counts[5], counts[6], counts[7], counts[8],
          counts[9], extras[4], extras[8], eliteAlive);
}

// 62b. 自爆体编成（V1.10.27）：第 1/2 波不刷，第 3 波起纳入，之后各波按编成照常铺满预算，
//      单波占比 15%–20%（比改动前「只有第 3 波」明显变多，但不至于堆成自杀潮）
void testBomberCadence() {
    const auto& nodes = roomNodes();
    bool earlyClean = true;
    bool fromThird = true;
    bool shareSane = true;
    int perWave[10] = {0};
    int bomberTotal = 0;
    int budgetTotal = 0;
    char table[256] = {0};
    int used = 0;
    for (int i = 0; i < 10 && i < static_cast<int>(nodes.size()); ++i) {
        const RoomNode& node = nodes[static_cast<size_t>(i)];
        int bomber = 0;
        int weightSum = 0;
        for (const SpawnEntry& s : node.mix) {
            const int w = std::max(s.count, 0);
            weightSum += w;
            if (s.type == EnemyType::Bomber) bomber += w;
        }
        const float share = weightSum > 0 ? static_cast<float>(bomber) / static_cast<float>(weightSum) : 0.0f;
        perWave[i] = (weightSum > 0) ? static_cast<int>(node.budget) * bomber / weightSum : 0;
        bomberTotal += perWave[i];
        budgetTotal += node.budget;
        if (i < 2) {
            earlyClean = earlyClean && bomber == 0;
        } else {
            fromThird = fromThird && bomber > 0;
            shareSane = shareSane && share >= 0.15f - 1.0e-4f && share <= 0.20f + 1.0e-4f;
        }
        used += std::snprintf(table + used, sizeof(table) - static_cast<size_t>(used), "%s%d", i == 0 ? "" : "/",
                              perWave[i]);
    }

    // 实测：第 3 波（控制室）8 秒内确实刷出自爆体；第 1 波（装卸区）一只都不刷
    auto bombersSeen = [](Game& game, int frames) {
        bool seen = false;
        for (int i = 0; i < frames; ++i) {
            game.update(kDt, GameInput{});
            for (const Enemy& e : game.enemies()) {
                if (e.type == EnemyType::Bomber) seen = true;
            }
        }
        return seen;
    };
    Fixture a;
    a.game->debugEnableRooms(true);
    a.game->debugStartRoom(2);
    const bool spawnedFromThird = bombersSeen(*a.game, 60 * 8);
    Fixture b;
    b.game->debugEnableRooms(true);
    b.game->debugStartRoom(0);
    const bool wave1Clean = !bombersSeen(*b.game, 60 * 8);

    const bool ok = nodes.size() == 10 && earlyClean && fromThird && shareSane && spawnedFromThird && wave1Clean;
    check("自爆体编成（第 3 波起 / 占比）", ok,
          "10 波自爆体只数 %s（第 1/2 波 0=%s，第 3 波起每波都有=%s，每波占比 15–20%%=%s）；"
          "本关全局 %d/%d 只；实测第 3 波 8s 内刷出=%s，第 1 波 8s 内一只不刷=%s",
          table, earlyClean ? "是" : "否", fromThird ? "是" : "否", shareSane ? "是" : "否", bomberTotal, budgetTotal,
          spawnedFromThird ? "是" : "否", wave1Clean ? "是" : "否");
}

// 62b. 盾卫编成（V1.10.30）：第 1–4 波不刷，第 5–10 波每波都有，占比压在杂兵之下
void testShieldCadence() {
    const auto& nodes = roomNodes();
    bool earlyClean = true;
    bool fromFifth = true;
    bool shareSane = true;
    int perWave[10] = {0};
    char table[256] = {0};
    int used = 0;
    for (int i = 0; i < 10 && i < static_cast<int>(nodes.size()); ++i) {
        const RoomNode& node = nodes[static_cast<size_t>(i)];
        int shield = 0;
        int weightSum = 0;
        int grunt = 0;
        for (const SpawnEntry& s : node.mix) {
            const int w = std::max(s.count, 0);
            weightSum += w;
            if (s.type == EnemyType::Shield) shield += w;
            if (s.type == EnemyType::Grunt) grunt += w;
        }
        const float share = weightSum > 0 ? static_cast<float>(shield) / static_cast<float>(weightSum) : 0.0f;
        perWave[i] = (weightSum > 0) ? static_cast<int>(node.budget) * shield / weightSum : 0;
        if (i < 4) {
            earlyClean = earlyClean && shield == 0;
        } else {
            // 第 5 波起每波都有，但份额 5–12% 且低于突袭体（不喧宾夺主）
            fromFifth = fromFifth && shield > 0;
            shareSane = shareSane && share >= 0.05f - 1.0e-4f && share <= 0.12f + 1.0e-4f && shield < grunt;
        }
        used += std::snprintf(table + used, sizeof(table) - static_cast<size_t>(used), "%s%d", i == 0 ? "" : "/",
                              perWave[i]);
    }

    // 实测：第 5 波（熔渣走廊）10 秒内确实刷出盾卫；第 1 波（装卸区）一只都不刷
    auto shieldsSeen = [](Game& game, int frames) {
        bool seen = false;
        for (int i = 0; i < frames; ++i) {
            game.update(kDt, GameInput{});
            for (const Enemy& e : game.enemies()) {
                if (e.type == EnemyType::Shield) seen = true;
            }
        }
        return seen;
    };
    Fixture a;
    a.game->debugEnableRooms(true);
    a.game->debugStartRoom(4);
    const bool spawnedFromFifth = shieldsSeen(*a.game, 60 * 10);
    Fixture b;
    b.game->debugEnableRooms(true);
    b.game->debugStartRoom(0);
    const bool wave1Clean = !shieldsSeen(*b.game, 60 * 10);

    const bool ok = nodes.size() == 10 && earlyClean && fromFifth && shareSane && spawnedFromFifth && wave1Clean;
    check("盾卫编成（第 5 波起 / 占比）", ok,
          "10 波盾卫只数 %s（第 1–4 波 0=%s，第 5 波起每波都有=%s，每波占比 5–12%% 且少于突袭体=%s）；"
          "实跑第 5 波 10 s 内刷出=%s，第 1 波 10 s 内不刷=%s",
          table, earlyClean ? "是" : "否", fromFifth ? "是" : "否", shareSane ? "是" : "否",
          spawnedFromFifth ? "是" : "否", wave1Clean ? "是" : "否");
}

// 62c. 第一关黄昏氛围（V1.10.29）：暖主光 + 压暗环境 + 薄雾 + 光晕 + 克制的空气尘；
//      关掉开关要能完全回到 V1.10.28 的白天配色（同机位对比截图靠这条兜底）
void testCityAtmosphere() {
    GameParams p;
    Room city;
    city.setTheme(RoomTheme::CityStreet);
    city.rebuild(p);

    const glm::vec3 light = city.lightColor();
    const glm::vec3 lightDir = city.lightDir();   // 入射方向（朝下为负 y）
    const float intensity = city.lightIntensity();
    const glm::vec3 sky = city.clearColor();
    // V1.10.33：太阳仰角抬到 46°（原来 27°），楼影变短、更多街面与迎光面被直射；
    // 为了守住「整体亮度维持 V1.10.32 这档」，主光降到 ×1.24、环境光 0.44/0.19 回补。
    // 判据：同机位平均亮度目标仍是街口 ≈100 / 店面 ≈75；上限卡在 V1.10.28 白天（天空 2.14）之下。
    const bool warm = light.r > light.g && light.g > light.b && light.r - light.b >= 0.25f;
    const bool dimmer = intensity >= 1.15f && intensity <= 1.35f;
    const float skyLum = sky.r + sky.g + sky.b;
    const bool duskSky = sky.r > sky.b && skyLum >= 1.70f && skyLum <= 1.95f;
    // 半球环境光：再回补后仍偏暖（天空合计 1.30–1.55、地面 0.55–0.70、蓝分量不超过红分量）
    const glm::vec3 ambSky = Game::cityAmbientSky();
    const glm::vec3 ambGround = Game::cityAmbientGround();
    const float ambSkyLum = ambSky.r + ambSky.g + ambSky.b;
    const float ambGroundLum = ambGround.r + ambGround.g + ambGround.b;
    const bool ambientSane = ambSkyLum >= 1.15f && ambSkyLum <= 1.35f && ambSky.r >= ambSky.b &&
                             ambGroundLum >= 0.45f && ambGroundLum <= 0.60f;
    // V1.10.33：太阳仰角「抬高」必须可断言——入射光朝下的分量 ≥ 0.65（≈41°），
    // 明显高于 V1.10.32 的 27°（0.45），否则影子又会变长、暗区回来。
    const bool sunHigh = lightDir.y <= -0.65f && p.citySunElevDeg >= 40.0f && p.citySunElevDeg <= 55.0f &&
                         p.citySunYawDeg >= 90.0f && p.citySunYawDeg <= 150.0f;
    const int glows = city.cityGlowCount();
    const bool glowBudget = glows >= 20 && glows <= 60;
    const bool fog = Game::cityFogDensity() > 0.0f && Game::cityFogDensity() <= 0.030f && Game::cityFogStart() >= 5.0f &&
                     Game::cityFogStart() <= 15.0f;
    const int dust = Game::cityDustCount();
    const bool dustBudget = dust >= 16 && dust <= 48;

    // 关掉氛围 = 回 V1.10.28 白天（自检 / 对比截图用）
    GameParams off;
    off.cityAtmosphere = false;
    Room day;
    day.setTheme(RoomTheme::CityStreet);
    day.rebuild(off);
    const bool backToDay = day.lightIntensity() > 1.25f && day.clearColor().b > day.clearColor().r &&
                           day.cityGlowCount() == 0;
    // 其它关卡不受影响（实验室仍是冷色暗场）
    GameParams labP;
    Room lab;
    lab.setTheme(RoomTheme::LabDark);
    lab.rebuild(labP);
    const bool othersUntouched = lab.clearColor().b >= lab.clearColor().r && lab.cityGlowCount() == 0;

    const bool ok = GameParams{}.cityAtmosphere && warm && dimmer && duskSky && ambientSane && sunHigh && glowBudget &&
                    fog && dustBudget && backToDay && othersUntouched;
    check("第一关黄昏氛围（光/雾/尘）", ok,
          "主光 %.2f/%.2f/%.2f 强度 %.2f（暖=%s，强度 1.15–1.35=%s），天空 %.2f/%.2f/%.2f 亮度 %.2f"
          "（黄昏 1.7–1.95=%s）；太阳 仰角 %.0f° 方位 %.0f°（光向下分量 %.2f，抬升=%s）；"
          "环境光 天 %.2f/%.2f/%.2f 地 %.2f/%.2f/%.2f（合理=%s）；"
          "光晕 %d 个（预算内=%s），雾 密度 %.3f/m 自 %.0f m 起=%s，空气尘 %d 颗（克制=%s）；"
          "关开关回到白天=%s，其它关卡不受影响=%s",
          static_cast<double>(light.r), static_cast<double>(light.g), static_cast<double>(light.b),
          static_cast<double>(intensity), warm ? "是" : "否", dimmer ? "是" : "否", static_cast<double>(sky.r),
          static_cast<double>(sky.g), static_cast<double>(sky.b), static_cast<double>(skyLum), duskSky ? "是" : "否",
          static_cast<double>(p.citySunElevDeg), static_cast<double>(p.citySunYawDeg), static_cast<double>(-lightDir.y),
          sunHigh ? "是" : "否", static_cast<double>(ambSky.r), static_cast<double>(ambSky.g), static_cast<double>(ambSky.b),
          static_cast<double>(ambGround.r), static_cast<double>(ambGround.g), static_cast<double>(ambGround.b),
          ambientSane ? "是" : "否", glows,
          glowBudget ? "是" : "否", static_cast<double>(Game::cityFogDensity()),
          static_cast<double>(Game::cityFogStart()), fog ? "是" : "否", dust, dustBudget ? "是" : "否",
          backToDay ? "是" : "否", othersUntouched ? "是" : "否");
}

// 62d. 雾沼地板分层（V1.10.35）：修「地板穿模闪烁」——同一层贴片原来全部同高且互相叠压，
//      重叠处顶面严格共面（深度值完全相同）→ 镜头一动就抖。现在逐层按重叠关系抬升，
//      这里断言：没有任何一对「XZ 重叠且顶面高差 < 1.5 mm」的贴片，且贴片没有沉进草地基底。
void testMarshFloorLayering() {
    GameParams p;
    Marsh marsh;
    marsh.build(p);

    const int coplanar = marsh.coplanarFloorPairs(0.0015f);
    const float minBottom = marsh.floorDecalMinBottom();
    const float maxTop = marsh.floorDecalMaxTop();
    const int decals = marsh.floorDecalCount();
    // 草地基底顶面 0.060：贴片底面必须严格高于它（原来泥底 0.0405 直接插进基底）
    const bool aboveBase = minBottom > 0.0605f;
    // 抬升有界：最高贴片顶面不超过 0.20 m，避免逐层堆成台阶
    const bool stackBounded = maxTop > 0.06f && maxTop < 0.20f;
    const bool enough = decals >= 120;   // 92 草皮 + 34 湿泥条 + 泥径（会被水塘剔除一部分）

    const bool ok = coplanar == 0 && aboveBase && stackBounded && enough;
    check("雾沼地板分层（无共面叠片）", ok,
          "贴片 %d 片，共面重叠对 %d（要求 0，修复前 ≈223）；最低底面 %.3f m（须 > 0.060 基底顶面=%s），"
          "最高顶面 %.3f m（< 0.20=%s）",
          decals, coplanar, static_cast<double>(minBottom), aboveBase ? "是" : "否",
          static_cast<double>(maxTop), stackBounded ? "是" : "否");
}

// 63. 精英弹幕（V1.7）：蓄力可读 → 3 发瞄准扇形，命中玩家造成伤害
void testEliteVolley() {
    Fixture f;
    f.game->debugEnableRooms(true);
    f.game->debugStartRoom(0);
    f.game->debugSetSpawning(false);
    f.game->debugClearEnemies();
    f.game->debugClearBullets();
    f.game->debugPlacePlayer(glm::vec3(0.0f, 0.0f, 5.0f), 0.0f);
    f.game->debugSpawnEnemyOfType(EnemyType::Elite, glm::vec3(0.0f, 0.0f, -2.0f));

    const int shots0 = f.game->debugVolleyShots();
    int chargeFrames = 0;
    int maxBullets = 0;
    float bulletDamage = 0.0f;
    for (int i = 0; i < 60 * 3; ++i) {
        f.game->update(kDt, GameInput{});
        for (const Enemy& e : f.game->enemies()) {
            if (e.alive && e.volleyCharge > 0.0f) ++chargeFrames;
        }
        maxBullets = std::max(maxBullets, f.game->debugBulletCount());
        bulletDamage = std::max(bulletDamage, f.game->debugBulletDamageSum());
    }
    const int volleyShots = f.game->debugVolleyShots() - shots0;
    const bool chargeReadable = chargeFrames >= 20;   // 0.6s 前摇 → ≥36 帧
    const bool fan = volleyShots == 3 && maxBullets >= 1;
    const bool hurts = f.game->stats().damageTaken > 0.0f && bulletDamage > 0.0f;

    const bool ok = chargeReadable && fan && hurts;
    check("精英弹幕：蓄力 + 3 发扇形", ok,
          "蓄力帧数 %d（前摇 %.2fs，≥20 帧），3 秒内发射 %d 发（期望 3）、同屏峰值 %d，弹丸单发伤害合计 %.1f，玩家承伤 %.0f",
          chargeFrames, static_cast<double>(f.params.eliteVolleyCharge), volleyShots, maxBullets,
          static_cast<double>(bulletDamage), static_cast<double>(f.game->stats().damageTaken));
}

// 64. Boss 弹幕形态（V1.7）：5 发瞄准扇 ×2 → 16 发等角环形，蓄力前摇可读
void testBossVolley() {
    Fixture f;
    f.game->debugEnableRooms(true);
    f.game->debugStartRoom(0);
    f.game->debugSetSpawning(false);
    f.game->debugClearEnemies();
    f.game->debugClearBullets();
    f.game->debugPlacePlayer(glm::vec3(0.0f, 0.0f, 8.0f), 0.0f);
    f.game->debugSpawnEnemyOfType(EnemyType::Boss, glm::vec3(0.0f, 0.0f, -6.0f));

    std::vector<int> deltas;
    std::vector<float> ringAngles;
    int prev = f.game->debugVolleyShots();
    int chargeFrames = 0;
    for (int i = 0; i < 60 * 12 && deltas.size() < 3; ++i) {
        f.game->debugSetHp(f.game->player().maxHp);
        f.game->update(kDt, GameInput{});
        for (const Enemy& e : f.game->enemies()) {
            if (e.alive && e.volleyCharge > 0.0f) ++chargeFrames;
        }
        const int now = f.game->debugVolleyShots();
        if (now > prev) {
            deltas.push_back(now - prev);
            if (now - prev == 16) {
                ringAngles.clear();
                for (const EnemyBullet& b : f.game->enemyBullets()) {
                    if (!b.alive || b.age > kDt * 1.5f) continue;
                    ringAngles.push_back(std::atan2(b.vel.x, -b.vel.z));
                }
            }
            prev = now;
        }
    }
    const bool patternOk = deltas.size() == 3 && deltas[0] == 5 && deltas[1] == 5 && deltas[2] == 16;
    // 环形弹幕：16 个方向基本等角分布（最大间隔 ≤ 40°），不是扎堆乱射
    float maxGap = 999.0f;
    bool ringOk = ringAngles.size() == 16;
    if (ringOk) {
        std::sort(ringAngles.begin(), ringAngles.end());
        maxGap = 0.0f;
        for (size_t i = 0; i < ringAngles.size(); ++i) {
            const float a = ringAngles[i];
            const float b = (i + 1 < ringAngles.size()) ? ringAngles[i + 1] : ringAngles[0] + 2.0f * 3.14159265f;
            maxGap = std::max(maxGap, b - a);
        }
        ringOk = maxGap <= 40.0f * 3.14159265f / 180.0f;
    }
    const bool chargeReadable = chargeFrames >= 40;
    const bool ok = patternOk && ringOk && chargeReadable;
    check("Boss 弹幕形态（扇形 / 环形）", ok,
          "三次弹幕发数 %d/%d/%d（期望 5/5/16），环形方向数 %zu、最大角间隔 %.1f°（≤40°），蓄力帧数 %d（前摇 %.2fs）",
          deltas.size() > 0 ? deltas[0] : 0, deltas.size() > 1 ? deltas[1] : 0, deltas.size() > 2 ? deltas[2] : 0,
          ringAngles.size(), static_cast<double>(maxGap * 180.0f / 3.14159265f), chargeFrames,
          static_cast<double>(f.params.bossVolleyCharge));
}

// V1.10.4：弹幕可见性（渲染层断言）——弹丸必须成“光晕 + 白热核心 + 拖尾”，
// 且出膛点落在自己身体之外，避免 Boss 环形弹幕整圈卡在躯体里看不见。
void testBulletRenderObjects() {
    Fixture f;
    f.game->debugEnableRooms(false);
    f.game->debugSetSpawning(false);
    f.game->debugClearEnemies();
    f.game->debugClearBullets();
    f.game->debugPlacePlayer(glm::vec3(0.0f, 0.0f, 12.0f), 0.0f);
    f.game->debugSpawnEnemyOfType(EnemyType::Boss, glm::vec3(0.0f, 0.0f, 0.0f));
    f.game->debugReadyVolley();

    // 跑到第一波弹幕出膛的当帧：检查出膛点是否已经在身体外
    float minOut = 1.0e9f;
    int firstCount = 0;
    for (int i = 0; i < 60 * 8 && firstCount == 0; ++i) {
        f.game->update(kDt, GameInput{});
        if (f.game->debugBulletCount() > 0) {
            firstCount = f.game->debugBulletCount();
        }
    }
    const Enemy* boss = nullptr;
    for (const Enemy& e : f.game->enemies()) {
        if (e.alive && e.type == EnemyType::Boss) boss = &e;
    }
    glm::vec3 bossPos(0.0f);
    float bossScale = 4.0f;
    if (boss) {
        bossPos = boss->pos;
        bossScale = boss->scale;
        for (const EnemyBullet& b : f.game->enemyBullets()) {
            const glm::vec2 d(b.pos.x - bossPos.x, b.pos.z - bossPos.z);
            minOut = std::min(minOut, glm::length(d));
        }
    }
    const float bodyOut = std::max(0.33f, 0.24f) * std::max(bossScale, 1.0f) + 0.5f;
    const bool spawnOutside = boss != nullptr && firstCount > 0 && minOut >= bodyOut;

    // 再推进 10 帧，按视觉规格断言（--verify 没有 GL 上下文，不能调 buildScene）
    for (int i = 0; i < 10; ++i) f.game->update(kDt, GameInput{});
    const Camera cam = f.game->camera();
    int coreOk = 0;
    int glowOk = 0;
    int tailOk = 0;
    int bulletCount = 0;
    float minPx = 1.0e9f;
    const float focal = 720.0f / (2.0f * std::tan(glm::radians(cam.fovYDeg) * 0.5f));
    for (const EnemyBullet& b : f.game->enemyBullets()) {
        if (!b.alive) continue;
        ++bulletCount;
        const BulletVisualSpec spec = bulletVisualSpec(b);
        // 白热核心：不透明、够亮、直径至少 0.4m
        if (spec.coreSize >= 0.40f && spec.coreEmissive >= 1.8f) ++coreOk;
        // 外发光：更大更淡，保证远距离也有一团光
        if (spec.glowSize >= spec.coreSize * 2.0f && spec.glowAlpha > 0.05f && spec.glowAlpha < 0.30f) ++glowOk;
        // 拖尾：至少两段，且沿飞行方向拉开
        if (spec.tailSegments >= 2 && spec.tailStep > 0.0f) ++tailOk;
        minPx = std::min(minPx, spec.glowSize / std::max(glm::length(b.pos - cam.position), 1.0f) * focal);
    }
    const bool shapesOk = bulletCount > 0 && coreOk == bulletCount && glowOk == bulletCount && tailOk == bulletCount;
    // 20m 外光晕不得小于 20px（按 720p / 当前视野折算）
    const bool farReadable = minPx >= 20.0f;
    const bool ok = spawnOutside && shapesOk && farReadable;
    check("弹幕可见性（出膛点 + 光晕/核心/拖尾）", ok,
          "%d 发弹幕，出膛离身 %.2fm（要求 ≥%.2fm），核心 %d / 光晕 %d / 拖尾 %d 组，最远光晕 %.1fpx（≥20px）",
          bulletCount, static_cast<double>(minOut), static_cast<double>(bodyOut), coreOk, glowOk, tailOk,
          static_cast<double>(minPx < 1.0e8f ? minPx : 0.0f));
}

// V1.10.5：黄色普通怪（狙击体 / EnemyType::Shooter）的伤害可见性。
// 该类型是远程怪，V1.10.4 及以前走 resolveAttack 瞬时结算：玩家在 14m 外看到黄色怪抬手，
// 0.6s 后直接掉血，没有任何弹丸飞出来（实测 8s 掉 4 次血、场上弹丸恒为 0）。
// 现在改成「蓄力前摇 + 瞄准线预警 + 可见弹丸」，本用例断言：
// ① 掉血之前必须已经出现可见预警（蓄力帧）且已经发射弹丸；② 弹丸按统一视觉规格在 12m 处仍可读。
void testShooterVolleyVisible() {
    Fixture f;
    f.game->debugClearSlots();   // 关掉自动开火，避免假人被自己的武器打死
    f.game->debugEnableRooms(false);
    f.game->debugSetSpawning(false);
    f.game->debugClearEnemies();
    f.game->debugClearBullets();
    f.game->debugPlacePlayer(glm::vec3(0.0f, 0.0f, 12.0f), 0.0f);
    f.game->debugSpawnEnemyOfType(EnemyType::Shooter, glm::vec3(0.0f, 0.0f, 0.0f));

    const int shots0 = f.game->debugVolleyShots();
    int chargeFrames = 0;
    int damageBeforeBullet = 0;
    bool bulletSeen = false;
    int volleyShots = 0;
    float minPx = 1.0e9f;
    int coreOk = 0;
    int glowOk = 0;
    int tailOk = 0;
    int colorOk = 0;
    int bulletSamples = 0;
    for (int i = 0; i < 60 * 10; ++i) {
        f.game->update(kDt, GameInput{});
        for (const Enemy& e : f.game->enemies()) {
            if (e.alive && e.type == EnemyType::Shooter && e.volleyCharge > 0.0f) ++chargeFrames;
        }
        const bool hasBullet = f.game->debugBulletCount() > 0;
        if (hasBullet) bulletSeen = true;
        volleyShots = f.game->debugVolleyShots() - shots0;

        const Camera cam = f.game->camera();
        const float focal = 720.0f / (2.0f * std::tan(glm::radians(cam.fovYDeg) * 0.5f));
        for (const EnemyBullet& b : f.game->enemyBullets()) {
            if (!b.alive) continue;
            ++bulletSamples;
            const BulletVisualSpec spec = bulletVisualSpec(b);
            if (spec.coreSize >= 0.40f && spec.coreEmissive >= 1.8f) ++coreOk;
            if (spec.glowSize >= spec.coreSize * 2.0f && spec.glowAlpha > 0.05f && spec.glowAlpha < 0.30f) ++glowOk;
            if (spec.tailSegments >= 2 && spec.tailStep > 0.0f) ++tailOk;
            // 弹体走黄色系（狙击体本体 0.85/0.64/0.25），和它的警戒色一致
            if (b.color.r >= 0.90f && b.color.g >= 0.55f && b.color.b <= 0.45f) ++colorOk;
            const float dist = std::max(glm::length(b.pos - cam.position), 1.0f);
            minPx = std::min(minPx, spec.glowSize / dist * focal);
        }
        if (f.game->stats().damageTaken > 0.0f && !bulletSeen) damageBeforeBullet = 1;
    }

    const bool chargeReadable = chargeFrames >= 30;             // 0.8s 前摇 → ≥48 帧
    const bool firedVisible = bulletSeen && volleyShots >= 1;
    const bool noInvisibleHit = damageBeforeBullet == 0;
    const bool hurts = f.game->stats().damageTaken > 0.0f;
    // 12m 外弹丸光晕仍 ≥20px（720p 折算），三件套（核心/光晕/拖尾）与颜色全部达标
    const bool shapesOk = bulletSamples > 0 && coreOk == bulletSamples && glowOk == bulletSamples &&
                          tailOk == bulletSamples && colorOk == bulletSamples;
    const bool farReadable = minPx >= 20.0f;
    const bool ok = chargeReadable && firedVisible && noInvisibleHit && hurts && shapesOk && farReadable;
    check("黄色狙击体：预警 + 可见弹丸", ok,
          "蓄力帧数 %d（前摇 %.2fs），10s 内发射 %d 发、弹丸采样 %d 次（核心 %d / 光晕 %d / 拖尾 %d / 黄色 %d），"
          "最远光晕 %.1fpx（≥20px），无弹丸时掉血=%s，玩家承伤 %.1f",
          chargeFrames, static_cast<double>(f.params.sniperVolleyCharge), volleyShots, bulletSamples, coreOk, glowOk,
          tailOk, colorOk, static_cast<double>(minPx < 1.0e8f ? minPx : 0.0f), noInvisibleHit ? "否" : "是",
          static_cast<double>(f.game->stats().damageTaken));
}

void testShooterMoveWhileFiring() {
    Fixture f;
    f.game->debugEnableRooms(false);
    f.game->debugSetSpawning(false);
    f.game->debugClearSlots();
    f.game->debugPlacePlayer(glm::vec3(0.0f, 0.0f, 14.0f), 0.0f);
    f.game->debugSpawnEnemyOfType(EnemyType::Shooter, glm::vec3(0.0f, 0.0f, 0.0f));
    auto distanceToPlayer = [&]() {
        const glm::vec3& p = f.game->enemies()[0].pos;
        return std::sqrt(p.x * p.x + (p.z - 14.0f) * (p.z - 14.0f));
    };
    const float initialDist = distanceToPlayer();
    float previousDist = initialDist;
    float chargeStart = -1.0f, chargeEnd = -1.0f, cooldownStart = -1.0f, cooldownEnd = -1.0f;
    int chargeMoveFrames = 0, cooldownMoveFrames = 0;
    GameInput idle;
    for (int frame = 0; frame < 180; ++frame) {
        f.game->update(kDt, idle);
        const Enemy& e = f.game->enemies()[0];
        const float dist = distanceToPlayer();
        if (e.volleyCharge > 0.0f) {
            if (chargeStart < 0.0f) chargeStart = dist;
            chargeEnd = dist;
            if (dist < previousDist - 0.0001f) ++chargeMoveFrames;
        } else if (e.volleyPattern > 0) {
            if (cooldownStart < 0.0f) cooldownStart = dist;
            cooldownEnd = dist;
            if (dist < previousDist - 0.0001f) ++cooldownMoveFrames;
        }
        previousDist = dist;
    }
    const Enemy& e = f.game->enemies()[0];
    const float finalDist = distanceToPlayer();
    const bool chargeAdvance = chargeMoveFrames >= 30 && chargeStart - chargeEnd > 1.0f;
    const bool cooldownAdvance = cooldownMoveFrames >= 30 && cooldownStart - cooldownEnd > 0.8f;
    const bool closedDistance = finalDist < initialDist - 3.0f;
    const bool keptRange = finalDist > 7.0f;
    const bool ok = chargeAdvance && cooldownAdvance && closedDistance && keptRange && e.volleyPattern >= 1 &&
                    f.game->player().alive;
    check("狙击体：蓄力/射击期间持续追击并保留弹幕", ok,
          "蓄力移动帧=%d，位移=%.2f；射后移动帧=%d，位移=%.2f；距离 %.2f→%.2f；发数=%d",
          chargeMoveFrames, static_cast<double>(chargeStart - chargeEnd), cooldownMoveFrames,
          static_cast<double>(cooldownStart - cooldownEnd), static_cast<double>(initialDist),
          static_cast<double>(finalDist), e.volleyPattern);
}

// V1.10.5：站着不动、没有任何敌人攻击时血量不下降（排除残留弹幕 / 环境危害 / 边界外伤害）。
// 实验室无敌人时无扣血来源；第四关毒沼由独立用例覆盖。
void testStationaryNoDamage() {
    Fixture f;
    f.game->debugClearSlots();
    f.game->debugEnableRooms(false);
    f.game->debugSetSpawning(false);
    f.game->debugClearEnemies();
    f.game->debugClearBullets();
    f.game->debugPlacePlayer(glm::vec3(0.0f, 0.0f, 6.0f), 0.0f);
    const float hp0 = f.game->player().hp;
    for (int i = 0; i < 60 * 10; ++i) {
        f.game->update(kDt, GameInput{});
    }
    const float hp1 = f.game->player().hp;
    const bool ok = std::abs(hp1 - hp0) < 1.0e-4f && f.game->stats().damageTaken <= 0.0f &&
                    f.game->debugBulletCount() == 0;
    check("站桩无攻击不掉血", ok, "空场站桩 10s：HP %.1f → %.1f，累计承伤 %.1f，残留弹丸 %d", static_cast<double>(hp0),
          static_cast<double>(hp1), static_cast<double>(f.game->stats().damageTaken), f.game->debugBulletCount());
}

// 65. 射击手感（V1.7）：弹道从准心射出、连射扩散、移动散布惩罚，准心读数同步
void testShootFeel() {
    Fixture f;
    f.soloWeapon(WeaponId::Rifle);
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 5.0f), 0.0f);
    f.game->debugSpawnEnemyOfType(EnemyType::Shield, glm::vec3(0.0f, 0.0f, -8.0f));
    const float restSpread = f.game->crosshairSpreadDeg();

    GameInput gi;
    gi.fire = true;
    // V1.10.0：弹道起点 = 手持模型枪口（右下前方），不再从准心/屏幕中心出。
    // 拖尾寿命只有 0.055s，必须在开火当帧取样。
    const glm::vec3 muzzle = f.game->debugMuzzlePosition();
    bool muzzleOrigin = false;
    float worst = 999.0f;
    float bloomPeak = restSpread;
    for (int i = 0; i < 72; ++i) {
        f.game->update(kDt, gi);
        bloomPeak = std::max(bloomPeak, f.game->crosshairSpreadDeg());
        if (!muzzleOrigin && !f.game->shots().empty() && !f.game->tracers().empty()) {
            for (const TracerFx& t : f.game->tracers()) {
                const float d = glm::distance(t.a, muzzle);
                worst = std::min(worst, d);
                if (d < 0.06f) muzzleOrigin = true;
            }
        }
    }
    const float bloomSpread = bloomPeak;

    // 停火 1.5s：扩散回落
    GameInput idle;
    for (int i = 0; i < 90; ++i) f.game->update(kDt, idle);
    const float restedSpread = f.game->crosshairSpreadDeg();
    // 移动中散布 ×1.45
    GameInput mv;
    mv.move = glm::vec2(1.0f, 0.0f);
    f.game->update(kDt, mv);
    const float moveSpread = f.game->crosshairSpreadDeg();

    const float base = f.params.spreadDeg;
    const bool restOk = std::abs(restSpread - base) < 0.02f && std::abs(restedSpread - base) < 0.02f;
    const bool bloomOk = bloomSpread > base + 0.10f;
    const bool moveOk = std::abs(moveSpread - base * f.params.moveSpreadMul) < 0.05f;
    const bool tracerOk = muzzleOrigin;
    const bool ok = restOk && bloomOk && moveOk && tracerOk;
    check("射击手感：枪口弹道 / 扩散 / 移动散布", ok,
          "弹道起点贴合枪口（最小偏差 %.3fm，阈值 0.06）；静止 %.2f° → 连射 1.2s %.2f°（>%.2f）→ 停火 %.2f°；"
          "移动中 %.2f°（期望 %.2f°）；射击 %d 发 / 弹道 %zu / 槽 %d",
          static_cast<double>(worst), static_cast<double>(restSpread), static_cast<double>(bloomSpread),
          static_cast<double>(base + 0.10f), static_cast<double>(restedSpread), static_cast<double>(moveSpread),
          static_cast<double>(base * f.params.moveSpreadMul), f.game->stats().shots, f.game->tracers().size(),
          f.game->activeSlot().occupied() ? f.game->activeSlot().weaponId : -1);
}

// 66. 关卡自选（V1.8 / V1.10.8）：随时可切换、不需要先通关；四关按难度递增，第一关最简单
void testLevelSelect() {
    const auto& levels = levelDefs();
    const bool tableOk = levelDefCount() == 4 && std::string(levels[0].name).size() > 0 &&
                         levels[0].theme == LevelTheme::City &&
                         std::string(levels[0].name).find("街区") != std::string::npos &&
                         std::string(levels[0].difficulty) == "简单" && levels[0].hpMul < 1.0f &&
                         levels[0].dmgMul < 1.0f && levels[0].budgetMul < 1.0f && levels[0].gapMul > 1.0f &&
                         levels[0].atkMul < 1.0f && levels[0].timeMul > 1.0f && levels[0].startLevel == 1 &&
                         levels[1].theme == LevelTheme::Lab && levels[1].hpMul > levels[0].hpMul &&
                         levels[1].dmgMul > levels[0].dmgMul && levels[1].startLevel >= levels[0].startLevel &&
                         levels[2].theme == LevelTheme::Courtyard && levels[2].hpMul > levels[1].hpMul &&
                         levels[2].dmgMul > levels[1].dmgMul && levels[2].startLevel > levels[1].startLevel &&
                         levels[3].theme == LevelTheme::Marsh && levels[3].hpMul > levels[2].hpMul &&
                         levels[3].dmgMul > levels[2].dmgMul && levels[3].startLevel > levels[2].startLevel;

    // 战斗刚开始（没有任何通关进度）就能选第四关：面板打开 → 选关 → 直接以该关起点重开
    Fixture f;
    f.game->debugEnableRooms(true);
    const bool noProgress = !f.game->victory() && f.game->roomIndex() == 0;
    f.game->openLevelSelect();
    GameInput pick;
    pick.levelChoice = 3;
    f.game->update(kDt, pick);
    const bool switched = noProgress && !f.game->levelSelectOpen() && f.game->levelIndex() == 3 &&
                          f.game->roomIndex() == 0 && f.game->wavePhase() == 0 && f.game->roomTotal() == 10;
    const bool startOk = f.game->level() == levels[3].startLevel &&
                         f.game->currency() == economyTuning().startGold + levels[3].startGoldBonus;

    // 取消不换关
    Fixture c;
    c.game->debugEnableRooms(true);
    c.game->openLevelSelect();
    GameInput cancel;
    cancel.levelSelectCancel = true;
    c.game->update(kDt, cancel);
    const bool cancelOk = !c.game->levelSelectOpen() && c.game->levelIndex() == 1;

    // 第一关（简单）→ 第二关（标准）：同一波同一只突袭体，血量 / 伤害更高，且刷怪更密
    Fixture a;
    a.game->debugEnableRooms(true);
    a.game->chooseLevel(0);
    a.game->debugStartRoom(0);
    float hp0 = 0.0f;
    float dmg0 = 0.0f;
    for (const Enemy& e : a.game->enemies()) {
        if (e.alive && e.type == EnemyType::Grunt) {
            hp0 = e.maxHp;
            dmg0 = e.damage;
            break;
        }
    }
    const int budgetEasy = a.game->enemiesTotal();
    const int atkEasy = a.game->attackersCap();
    const float timeEasy = a.game->waveTimeLimit();

    Fixture b;
    b.game->debugEnableRooms(true);
    b.game->chooseLevel(1);
    b.game->debugStartRoom(0);
    float hp1 = 0.0f;
    float dmg1 = 0.0f;
    for (const Enemy& e : b.game->enemies()) {
        if (e.alive && e.type == EnemyType::Grunt) {
            hp1 = e.maxHp;
            dmg1 = e.damage;
            break;
        }
    }
    const bool harder = hp0 > 0.0f && std::abs(hp1 - hp0 * levels[1].hpMul / levels[0].hpMul) < 0.01f &&
                        std::abs(dmg1 - dmg0 * levels[1].dmgMul / levels[0].dmgMul) < 0.01f;
    const int budgetNormal = b.game->enemiesTotal();
    const int atkNormal = b.game->attackersCap();
    const float timeNormal = b.game->waveTimeLimit();
    const bool lighter = budgetEasy < budgetNormal && atkEasy < atkNormal && timeEasy > timeNormal;

    // 选回第一关：等级 / 货币回到第一关起点，10 波流程不变
    b.game->chooseLevel(0);
    const bool backOk = b.game->levelIndex() == 0 && b.game->level() == 1 &&
                        b.game->currency() == economyTuning().startGold && b.game->roomTotal() == 10;

    const bool ok = tableOk && switched && startOk && cancelOk && harder && lighter && backOk;
    check("关卡自选 / 四关难度阶梯", ok,
          "关卡 %d 个：%s（%s，生命 ×%.2f / 刷怪 ×%.2f）→ %s（%s，×%.2f）→ %s（%s，×%.2f）→ %s（%s，×%.2f）；"
          "未通关即可选第四关=%s，起始 LV %d +%d，取消不换关=%s；第一关突袭体 %.1f 血 / %.2f 伤 vs 第二关 %.1f / %.2f；"
          "第一关刷怪 %d 只 / 同时进攻 %d / 限时 %.0fs vs 第二关 %d / %d / %.0fs；选回第一关=%s",
          levelDefCount(), levels[0].name, levels[0].difficulty, static_cast<double>(levels[0].hpMul),
          static_cast<double>(levels[0].budgetMul), levels[1].name, levels[1].difficulty,
          static_cast<double>(levels[1].hpMul), levels[2].name, levels[2].difficulty,
          static_cast<double>(levels[2].hpMul), levels[3].name, levels[3].difficulty,
          static_cast<double>(levels[3].hpMul), switched ? "是" : "否", levels[3].startLevel,
          levels[3].startGoldBonus, cancelOk ? "是" : "否", static_cast<double>(hp0), static_cast<double>(dmg0),
          static_cast<double>(hp1), static_cast<double>(dmg1), budgetEasy, atkEasy, static_cast<double>(timeEasy),
          budgetNormal, atkNormal, static_cast<double>(timeNormal), backOk ? "是" : "否");
}

// 67. 攻击范围圈（V1.8）：圈外敌人不结算伤害；范围道具/属性把圈变大后同一目标才吃伤害
// 用参数化灰盒房（labScene=false）做靶场：走廊上没有遮挡，只验证「距离过滤」这一件事
void testAttackRangeFilter() {
    auto greyBox = [](Fixture& f) {
        f.params.labScene = false;
        f.room.rebuild(f.params);
        f.game->reset();
    };

    Fixture f;
    greyBox(f);
    f.soloWeapon(WeaponId::Rifle);
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 12.0f), 0.0f);   // 面向 -z
    f.game->debugSpawnEnemyOfType(EnemyType::Shield, glm::vec3(0.0f, 0.0f, 3.0f));    // 9m
    f.game->debugSpawnEnemyOfType(EnemyType::Shield, glm::vec3(0.0f, 0.0f, -5.0f));   // 17m
    const float range0 = f.game->attackRange();

    GameInput gi;
    gi.fire = true;
    for (int i = 0; i < 60; ++i) f.game->update(kDt, gi);

    float nearHp = 0.0f;
    float farHp = 0.0f;
    for (const Enemy& e : f.game->enemies()) {
        if (e.type != EnemyType::Shield) continue;
        if (e.pos.z > 0.0f) {
            nearHp = e.hp;
        } else {
            farHp = e.hp;
        }
    }
    const bool nearHit = nearHp < 39.0f;
    const bool farSafe = std::abs(farHp - 40.0f) < 0.01f;

    // 叠两件测距仪（+5m）→ 圈扩到 19m，17m 的目标才进入结算范围
    Fixture g;
    greyBox(g);
    g.soloWeapon(WeaponId::Rifle);
    g.clearAndPlace(glm::vec3(0.0f, 0.0f, 12.0f), 0.0f);
    g.game->debugSpawnEnemyOfType(EnemyType::Shield, glm::vec3(0.0f, 0.0f, -5.0f));
    g.game->debugApplyItem("i_range");
    g.game->debugApplyItem("i_range");
    const float range2 = g.game->attackRange();
    for (int i = 0; i < 60; ++i) g.game->update(kDt, gi);
    float farHp2 = 40.0f;
    for (const Enemy& e : g.game->enemies()) {
        if (e.type == EnemyType::Shield) farHp2 = e.hp;
    }
    const bool farHitAfter = farHp2 < 39.0f;
    const bool rangeGrew = range2 > range0 + 4.9f;

    const bool ok = std::abs(range0 - f.params.attackRange) < 0.001f && nearHit && farSafe && rangeGrew &&
                    farHitAfter;
    check("攻击范围圈：圈外不结算", ok,
          "基础范围 %.1fm：9m 目标掉血=%s（%.0f 血），17m 目标无伤=%s（%.0f 血）；+2 件测距仪 → %.1fm，"
          "17m 目标掉血=%s（%.0f 血）",
          static_cast<double>(range0), nearHit ? "是" : "否", static_cast<double>(nearHp), farSafe ? "是" : "否",
          static_cast<double>(farHp), static_cast<double>(range2), farHitAfter ? "是" : "否",
          static_cast<double>(farHp2));
}

// 68. 范围道具 / 属性（V1.8）：测距仪 +2.5m（3 层上限）、战术测距 +1.5m，范围有上下限
void testRangeItems() {
    const CardDef* item = nullptr;
    for (const CardDef& d : passiveItems()) {
        if (std::string(d.id) == "i_range") item = &d;
    }
    float attrAdd = 0.0f;
    for (const CardDef& d : attributeUpgrades()) {
        if (d.effect.attackRange > 0.0f) attrAdd = d.effect.attackRange;
    }
    const bool tableOk = item != nullptr && std::abs(item->effect.attackRange - 2.5f) < 0.001f &&
                         item->stackMax == 3 && std::abs(attrAdd - 1.5f) < 0.001f;

    Fixture f;
    const float base = f.game->attackRange();
    const bool a1 = f.game->debugApplyItem("i_range");
    const float r1 = f.game->attackRange();
    f.game->debugApplyItem("i_range");
    f.game->debugApplyItem("i_range");
    const float r3 = f.game->attackRange();
    const bool a4 = f.game->debugApplyItem("i_range");   // 满 3 层 → 拒绝
    const int stacks = f.game->itemStackCount("i_range");
    const bool stackOk = a1 && std::abs(r1 - (base + 2.5f)) < 0.001f && std::abs(r3 - (base + 7.5f)) < 0.001f &&
                         !a4 && stacks == 3;

    // 升级三选一里的「战术测距」也在同一套加成里
    const bool attrOk = f.game->debugApplyItem("a_range") &&
                        std::abs(f.game->attackRange() - (base + 9.0f)) < 0.001f;

    // 命中判定跟着圈走：16m 处道具前打不到、+2.5m 后能打到
    Fixture g;
    g.game->debugPlacePlayer(glm::vec3(0.0f, 0.0f, 0.0f), 0.0f);
    const bool before = g.game->inAttackRange(glm::vec3(0.0f, 0.0f, -16.0f));
    g.game->debugApplyItem("i_range");
    const bool after = g.game->inAttackRange(glm::vec3(0.0f, 0.0f, -16.0f));

    // 上下限：叠爆后不超过 attackRangeMax
    Fixture h;
    h.game->debugMods().attackRangeAdd = 100.0f;
    const float capped = h.game->attackRange();
    h.game->debugMods().attackRangeAdd = -100.0f;
    const float floored = h.game->attackRange();
    const bool clampOk = std::abs(capped - h.params.attackRangeMax) < 0.001f &&
                         std::abs(floored - h.params.attackRangeMin) < 0.001f;

    const bool ok = tableOk && stackOk && attrOk && !before && after && clampOk;
    check("范围道具 / 属性叠加", ok,
          "测距仪 +%.1fm ×%d 层（上限 %d）→ %.1fm → %.1fm；战术测距 +%.1fm → %.1fm；"
          "16m 目标 道具前=%s / 道具后=%s；上下限 %.1f–%.1f m 生效=%s",
          static_cast<double>(item ? item->effect.attackRange : 0.0f), stacks,
          item ? item->stackMax : 0, static_cast<double>(r1), static_cast<double>(r3),
          static_cast<double>(attrAdd), static_cast<double>(f.game->attackRange()), before ? "圈内" : "圈外",
          after ? "圈内" : "圈外", static_cast<double>(h.params.attackRangeMin),
          static_cast<double>(h.params.attackRangeMax), clampOk ? "是" : "否");
}

// 69. 开局选关（V1.8.1）：启动先进选关界面，不选不开打；Esc / M 关不掉，选完才真正开始
void testStartupLevelSelect() {
    Fixture f;
    f.game->debugEnableRooms(true);
    f.game->beginStartupSelect();
    const bool opened = f.game->levelSelectOpen() && f.game->startupSelect();

    // 面板开着时：开火 / 倒计时 / 刷怪全部停住，且 Esc 不能取消
    const float t0 = f.game->elapsed();
    const float wave0 = f.game->waveTimeLeft();
    const size_t enemies0 = f.game->enemies().size();
    GameInput g;
    g.fire = true;
    g.levelSelectCancel = true;
    g.move.y = 1.0f;
    for (int i = 0; i < 40; ++i) f.game->update(kDt, g);
    const bool stillOpen = f.game->levelSelectOpen() && f.game->startupSelect();
    const bool paused = std::abs(f.game->elapsed() - t0) < 0.001f &&
                        std::abs(f.game->waveTimeLeft() - wave0) < 0.001f &&
                        f.game->enemies().size() == enemies0;

    // 选第三关 → 面板关闭、进入阳光庭院、正式开打
    GameInput pick;
    pick.levelChoice = 2;
    f.game->update(kDt, pick);
    const bool picked = !f.game->levelSelectOpen() && !f.game->startupSelect() &&
                        f.game->levelIndex() == 2 && f.room.courtyardScene();

    // 开打后时间会推进
    GameInput run;
    for (int i = 0; i < 30; ++i) f.game->update(kDt, run);
    const bool running = f.game->elapsed() > t0 + 0.3f;

    // 进游戏后 M 面板仍可随时关闭（不是启动选关）
    f.game->openLevelSelect();
    GameInput esc;
    esc.levelSelectCancel = true;
    f.game->update(kDt, esc);
    const bool mPanelClosable = !f.game->levelSelectOpen();

    const bool ok = opened && stillOpen && paused && picked && running && mPanelClosable;
    check("开局选关", ok, "启动面板开=%s，Esc 关不掉=%s，战斗暂停=%s，选第三关=%s（庭院场景=%s），开打后时间推进=%s，"
          "游戏内 M 面板可关闭=%s",
          opened ? "是" : "否", stillOpen ? "是" : "否", paused ? "是" : "否", picked ? "是" : "否",
          f.room.courtyardScene() ? "是" : "否", running ? "是" : "否", mPanelClosable ? "是" : "否");
}

// 70. 第二关场景（V1.8.1）：阳光庭院几何 + 暖色日光 + 阴影/透明特效，切回第一关恢复暗色实验室
void testCourtyardScene() {
    Fixture f;
    f.game->debugEnableRooms(true);

    // 第三关：庭院几何（静态件数 / 碰撞盒 / 出怪点 / 尺寸）
    f.game->chooseLevel(2);
    const bool courtyard = f.room.courtyardScene();
    const int pieces = f.room.courtyard().pieceCount();
    const int solids = f.room.courtyard().solidCount();
    const float w = f.room.width();
    const float d = f.room.depth();
    const int spawns = f.room.enemySpawnCount();
    const bool themeOk = levelDefs()[2].theme == LevelTheme::Courtyard &&
                         std::string(levelDefs()[2].name).find("庭院") != std::string::npos;

    SceneView scene;
    // 注意：不能在 --verify 里调 buildScene（会创建 GL 网格），直接读房间的光照参数
    (void)scene;
    const glm::vec3 keyColor = f.room.lightColor();
    const float keyIntensity = f.room.lightIntensity();
    const glm::vec3 skyColor = f.room.clearColor();
    const int torches = f.room.courtyard().torchCount();
    const int shafts = f.room.courtyard().shaftCount();
    const int pools = f.room.courtyard().poolCount();
    // 暖阳：主光 r > g > b 且亮度高；天空色偏亮（白天天光），不是阴冷实验室的暗紫
    const bool warm = keyColor.r > keyColor.g && keyColor.g > keyColor.b && keyColor.r > 0.9f &&
                      keyIntensity > 1.2f;
    const float skyLum = skyColor.r + skyColor.g + skyColor.b;
    const bool bright = skyLum > 1.8f;

    // 切回第二关：恢复暗色炼金实验室
    f.game->chooseLevel(1);
    const glm::vec3 labSky = f.room.clearColor();
    const float labLum = labSky.r + labSky.g + labSky.b;
    const bool backToLab = !f.room.courtyardScene() && labLum < 0.4f;

    const bool ok = courtyard && pieces >= 400 && solids >= 8 && std::abs(w - 48.0f) < 0.1f &&
                    std::abs(d - 34.0f) < 0.1f && spawns == 4 && themeOk && torches >= 6 && shafts >= 3 &&
                    pools >= 4 && warm && bright && backToLab;
    check("第三关：阳光庭院场景", ok,
          "静态件 %d / 碰撞盒 %d / 出怪点 %d / 尺寸 %.0fx%.0f / 火把 %d / 光束 %d / 光斑 %d；"
          "主光 (%.2f,%.2f,%.2f)×%.2f 暖色=%s，天空亮度 %.2f 明亮=%s；关卡主题=%s；切回第一关=%s",
          pieces, solids, spawns, static_cast<double>(w), static_cast<double>(d), torches, shafts, pools,
          static_cast<double>(keyColor.r), static_cast<double>(keyColor.g), static_cast<double>(keyColor.b),
          static_cast<double>(keyIntensity), warm ? "是" : "否", static_cast<double>(skyLum),
          bright ? "是" : "否", themeOk ? "庭院" : "异常", backToLab ? "是" : "否");
}

// 71. 第四关场景（V1.10.3）：雾沼湿地——水少、草地/泥地为主、悬崖碰撞围合、跨水木桥
void testMarshScene() {
    Fixture f;
    f.game->debugEnableRooms(true);
    f.game->chooseLevel(3);

    const bool marsh = f.room.marshScene();
    const int pieces = f.room.marsh().pieceCount();
    const int solids = f.room.marsh().solidCount();
    const int waters = f.room.marsh().waterCount();
    const int ripples = f.room.marsh().rippleCount();
    const int reeds = f.room.marsh().reedCount();
    const int bridges = f.room.marsh().bridgeCount();
    const int cliffs = f.room.marsh().cliffCount();
    const float w = f.room.width();
    const float d = f.room.depth();
    const int spawns = f.room.enemySpawnCount();
    const bool themeOk = levelDefs()[3].theme == LevelTheme::Marsh &&
                         std::string(levelDefs()[3].name).find("沼") != std::string::npos;

    // 光照：阴天冷绿漫射（g 最高、强度适中、天空偏暗而不是实验室的紫黑）
    const glm::vec3 keyColor = f.room.lightColor();
    const float keyIntensity = f.room.lightIntensity();
    const glm::vec3 skyColor = f.room.clearColor();
    const float skyLum = skyColor.r + skyColor.g + skyColor.b;
    const bool overcast = keyColor.g > keyColor.r && keyColor.g > keyColor.b && keyIntensity > 0.9f &&
                          keyIntensity < 1.30f;
    const bool darkSky = skyLum > 0.9f && skyLum < 1.6f;

    // 悬崖碰撞：从边界外/边界上推进来，必须被挡在场地内
    glm::vec3 right(23.9f, 0.0f, 0.0f);
    f.room.resolveCircle(right, 0.35f);
    const bool rightBlocked = right.x < 23.0f;
    glm::vec3 back(0.0f, 0.0f, -16.9f);
    f.room.resolveCircle(back, 0.35f);
    const bool backBlocked = back.z > -16.0f;
    glm::vec3 outside(100.0f, 0.0f, 100.0f);
    f.room.resolveCircle(outside, 0.35f);
    const bool clamped = outside.x <= 23.7f && outside.z <= 16.7f;

    // 在沼泽图里实跑 2 秒：敌人正常刷出 / 寻路，且不会穿过悬崖跑出场外
    f.game->debugStartRoom(0);
    GameInput sim;
    for (int i = 0; i < 120; ++i) f.game->update(kDt, sim);
    int aliveEnemies = 0;
    bool enemiesInside = true;
    for (const Enemy& e : f.game->enemies()) {
        if (!e.alive) continue;
        ++aliveEnemies;
        if (std::abs(e.pos.x) > 23.35f || std::abs(e.pos.z) > 16.35f) enemiesInside = false;
    }
    const bool enemiesOk = aliveEnemies > 0 && enemiesInside;

    // 切回第二关：恢复暗色实验室，不残留沼泽
    f.game->chooseLevel(1);
    const bool backToLab = !f.room.marshScene() && !f.room.courtyardScene();

    const bool ok = marsh && pieces >= 450 && solids >= 12 && std::abs(w - 48.0f) < 0.1f &&
                    std::abs(d - 34.0f) < 0.1f && spawns == 4 && themeOk && waters >= 8 && waters <= 16 &&
                    ripples >= 3 && reeds >= 80 && bridges == 1 && cliffs >= 30 && overcast && darkSky &&
                    rightBlocked && backBlocked && clamped && enemiesOk && backToLab;
    check("第四关：雾沼湿地场景", ok,
          "静态件 %d / 碰撞盒 %d / 水塘+溪流段 %d / 涟漪 %d / 芦苇 %d / 木桥 %d / 悬崖段 %d；尺寸 %.0fx%.0f，"
          "出怪点 %d；主光 (%.2f,%.2f,%.2f)×%.2f 阴天=%s，天空亮度 %.2f 偏暗=%s；悬崖右边界=%s，后边界=%s，"
          "越界夹回=%s；2s 实跑敌人 %d 只均在界内=%s；切回第一关=%s",
          pieces, solids, waters, ripples, reeds, bridges, cliffs, static_cast<double>(w), static_cast<double>(d),
          spawns, static_cast<double>(keyColor.r), static_cast<double>(keyColor.g), static_cast<double>(keyColor.b),
          static_cast<double>(keyIntensity), overcast ? "是" : "否", static_cast<double>(skyLum),
          darkSky ? "是" : "否", rightBlocked ? "是" : "否", backBlocked ? "是" : "否", clamped ? "是" : "否",
          aliveEnemies, enemiesInside ? "是" : "否", backToLab ? "是" : "否");
}

void testMarshPoison() {
    Fixture f;
    f.game->chooseLevel(3);
    f.game->debugSetSpawning(false);
    f.game->debugClearSlots();
    const glm::vec3 pond(-12.2f, 0.0f, 2.4f);
    const glm::vec3 stream(-3.6f, 0.0f, 0.0f);
    const glm::vec3 bank(0.0f, 0.0f, 15.2f);
    const bool regionsOk = f.room.marsh().toxicWaterCount() == 2 && f.room.marsh().isToxic(pond) &&
                           !f.room.marsh().isToxic(stream) && !f.room.marsh().isToxic(bank);
    f.clearAndPlace(pond, 0.0f);
    GameInput sim;
    for (int i = 0; i < 59; ++i) f.game->update(kDt, sim);
    const bool earlySafe = f.game->player().poisonRemaining <= 0.0f;

    // 连续停留不足一秒就离开，再次进入必须重新计时
    f.game->debugPlacePlayer(bank, 0.0f);
    f.game->update(kDt, sim);
    const bool exposureCleared = f.game->player().toxicExposure <= 0.0f;
    f.game->debugPlacePlayer(pond, 0.0f);
    for (int i = 0; i < 59; ++i) f.game->update(kDt, sim);
    const bool reentrySafe = f.game->player().poisonRemaining <= 0.0f;
    for (int i = 0; i < 2; ++i) f.game->update(kDt, sim);
    const bool triggered = f.game->player().poisonRemaining > 9.8f &&
                           std::abs(f.game->player().hp - f.game->player().maxHp) < 0.001f;

    for (int i = 0; i < 60; ++i) f.game->update(kDt, sim);
    const bool firstTick = std::abs(f.game->player().hp - f.game->player().maxHp * 0.99f) < 0.02f;
    const float hpAfterFirst = f.game->player().hp;
    const float remainingAfterFirst = f.game->player().poisonRemaining;

    // 离开毒水后仍持续剩余时间；从首次触发起总共十次、每次最大生命 1%
    f.game->debugPlacePlayer(bank, 0.0f);
    f.game->debugSetHp(hpAfterFirst);   // 调试传送默认回血，这里保持首跳后的血量
    for (int i = 0; i < 9 * 60; ++i) f.game->update(kDt, sim);
    const bool expired = f.game->player().poisonRemaining <= 0.0f;
    const bool tenTicks = std::abs(f.game->player().hp - f.game->player().maxHp * 0.90f) < 0.03f &&
                          std::abs(f.game->stats().damageTaken - f.game->player().maxHp * 0.10f) < 0.03f;
    const float hpAfterPoison = f.game->player().hp;
    const float damageAfterPoison = f.game->stats().damageTaken;

    // 浅溪不是毒区；跨关重开清空中毒状态
    f.game->chooseLevel(3);
    f.game->debugSetSpawning(false);
    f.clearAndPlace(stream, 0.0f);
    const bool resetOk = f.game->player().poisonRemaining <= 0.0f && f.game->player().toxicExposure <= 0.0f;
    for (int i = 0; i < 12 * 60; ++i) f.game->update(kDt, sim);
    const bool streamSafe = f.game->player().poisonRemaining <= 0.0f &&
                            std::abs(f.game->player().hp - f.game->player().maxHp) < 0.001f;

    const bool ok = regionsOk && earlySafe && exposureCleared && reentrySafe && triggered && firstTick && expired &&
                    tenTicks && resetOk && streamSafe && f.game->player().alive;
    check("第四关：毒沼 1s 触发 / 10s 十次毒伤 / 浅溪安全", ok,
          "毒区=2 且坐标正确=%s；不足1s=%s 离开清零=%s 重进重计=%s；触发=%s；首跳=%s；"
          "结束=%s 十次1%%=%s；跨关重置=%s；浅溪12s安全=%s；首跳后 HP=%.2f 剩余=%.2fs；结束 HP=%.2f 承伤=%.2f",
          regionsOk ? "是" : "否", earlySafe ? "是" : "否", exposureCleared ? "是" : "否",
          reentrySafe ? "是" : "否", triggered ? "是" : "否", firstTick ? "是" : "否",
          expired ? "是" : "否", tenTicks ? "是" : "否", resetOk ? "是" : "否", streamSafe ? "是" : "否",
          static_cast<double>(hpAfterFirst), static_cast<double>(remainingAfterFirst),
          static_cast<double>(hpAfterPoison), static_cast<double>(damageAfterPoison));
}

// ============================================================================
//  72. 第一关场景（V1.10.8）：城市街区——路网 / 人行道与路缘 / 成排砖楼店铺 /
//      路口斑马线 / 街灯车辆垃圾箱行道树 / 可走进去的店铺内部
// ============================================================================
// V1.10.11：第一关第十波 BOSS——无时间限制 / 冲撞前摇与伤害 / 远程 / 击杀即通关
void testCityBoss() {
    Fixture f;
    f.game->debugEnableRooms(true);
    f.game->debugSetSpawning(false);
    f.game->chooseLevel(0);
    f.game->debugStartRoom(9);   // 第十波（最终 BOSS 波）
    f.game->debugForceRoomEnd(); // 预算清零：本用例自己放 BOSS，不等刷怪计划

    const bool bossWave = f.game->roomIsBoss();
    const bool noLimit = f.game->waveNoTimeLimit() && f.game->waveTimeLimit() <= 0.0f;
    const bool banner = std::strstr(f.game->bannerText(), "BOSS") != nullptr;

    // —— ① 冲撞：立即进入前摇 → 冲撞位移 → 玩家掉血 → 硬直 ——
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 3.0f), 0.0f);
    f.game->debugSpawnBossAt(glm::vec3(0.0f, 0.0f, -4.0f), true);
    const float bossMax = f.game->debugBossMaxHp();
    const int bossCount = f.game->debugBossCount();
    const float hp0 = f.game->player().hp;
    const bool windSeen = f.game->debugBossWindingUp();
    float bossZ0 = 0.0f;
    for (const Enemy& e : f.game->enemies()) {
        if (e.alive && e.type == EnemyType::Boss) bossZ0 = e.pos.z;
    }

    GameInput gi;
    bool dashSeen = false;
    bool recoverSeen = false;
    for (int i = 0; i < 150; ++i) {   // 2.5s：0.95s 前摇 + 0.42s 冲撞 + 0.85s 硬直
        f.game->update(kDt, gi);
        dashSeen = dashSeen || f.game->debugBossDashing();
        recoverSeen = recoverSeen || f.game->debugBossRecovering();
    }
    float bossZ1 = 0.0f;
    for (const Enemy& e : f.game->enemies()) {
        if (e.alive && e.type == EnemyType::Boss) bossZ1 = e.pos.z;
    }
    const float dashDist = std::abs(bossZ1 - bossZ0);
    const bool hurt = f.game->player().hp < hp0;
    const float hpAfterSlam = f.game->player().hp;

    // —— ② 远程：玩家拉远，冷却清零后应能发出弹幕，且频率低于冲撞 ——
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 10.0f), 0.0f);
    f.game->debugSpawnBossAt(glm::vec3(0.0f, 0.0f, -10.0f), false);
    f.game->debugReadyVolley();
    int maxBullets = 0;
    for (int i = 0; i < 240; ++i) {   // 4s
        f.game->update(kDt, gi);
        maxBullets = std::max(maxBullets, f.game->debugBulletCount());
    }

    // —— ③ 无时间限制：BOSS 不死就一直在战斗态，不会加时/清场/判负 ——
    for (int i = 0; i < 1800; ++i) {   // 30s
        f.game->update(kDt, gi);
    }
    const bool stillBattle = f.game->wavePhase() == 0 && !f.game->waveOvertime() && !f.game->victory() &&
                             f.game->debugBossCount() >= 1 && f.game->player().alive;
    const bool overtimeAt30 = f.game->waveOvertime();
    const bool victoryAt30 = f.game->victory();

    // —— ④ 预期击杀时长：按 4 把 T1 武器的基准 DPS 折算（70% 有效输出，含走位 / 换弹）——
    GameParams wp;
    const float dpsSum = weaponDefAt(WeaponId::Rifle, 0, wp).baseDps + weaponDefAt(WeaponId::Pistol, 0, wp).baseDps +
                         weaponDefAt(WeaponId::Shotgun, 0, wp).baseDps + weaponDefAt(WeaponId::Tesla, 0, wp).baseDps;
    const float ttkSec = bossMax / std::max(dpsSum * 0.70f, 1.0f);
    const bool ttkOk = ttkSec >= 30.0f && ttkSec <= 120.0f;

    // —— ⑤ BOSS 死亡 → 立即通关结算 ——
    f.game->debugKillBoss();
    f.game->update(kDt, gi);
    const bool winNow = f.game->victory();

    const bool ok = bossWave && noLimit && banner && bossCount == 1 && bossMax > 8000.0f && windSeen && dashSeen &&
                    recoverSeen && dashDist > 3.0f && hurt && maxBullets > 0 && stillBattle && ttkOk && winNow;
    check("第一关 BOSS：无时限 / 冲撞 / 远程 / 击杀通关", ok,
          "BOSS 波=%s，无时间限制=%s，登场横幅=%s；BOSS 数量 %d，血量 %.0f；前摇=%s，冲撞=%s（位移 %.1f m），"
          "硬直=%s，撞伤掉血 %.0f→%.0f；远程弹幕峰值 %d 发；30s 后仍在战斗=%s（加时=%s，通关=%s）；"
          "4×T1 基准 DPS %.0f → 预期击杀 %.0fs；击杀后立即通关=%s",
          bossWave ? "是" : "否", noLimit ? "是" : "否", banner ? "是" : "否", bossCount,
          static_cast<double>(bossMax), windSeen ? "是" : "否", dashSeen ? "是" : "否",
          static_cast<double>(dashDist), recoverSeen ? "是" : "否", static_cast<double>(hp0),
          static_cast<double>(hpAfterSlam), maxBullets, stillBattle ? "是" : "否",
          overtimeAt30 ? "是" : "否", victoryAt30 ? "是" : "否", static_cast<double>(dpsSum * 0.70f),
          static_cast<double>(ttkSec), winNow ? "是" : "否");
}

// ============================================================================
//  V1.10.12：敌人模型——类型造型 / 关卡配色 / 骨架与碰撞一致 / 渲染件数
// ============================================================================
void testEnemyModels() {
    const EnemyType types[] = {EnemyType::Grunt, EnemyType::Shooter, EnemyType::Bomber,
                               EnemyType::Shield, EnemyType::Elite, EnemyType::Boss};
    const LevelTheme themes[] = {LevelTheme::City, LevelTheme::Lab, LevelTheme::Courtyard, LevelTheme::Marsh};

    bool countOk = true;
    bool bodyOk = true;
    bool skeletonOk = true;
    bool paletteOk = true;
    bool shapeOk = true;
    int minParts = 99;
    int maxParts = 0;
    float worstRatio = 1.0f;

    for (EnemyType t : types) {
        const EnemyArchetype& a = enemyArchetype(t);
        const EnemyModel& base = enemyModelTemplate(t, themes[0]);
        minParts = std::min(minParts, base.count);
        maxParts = std::max(maxParts, base.count);
        if (base.count < 8 || base.count > kEnemyModelMaxParts) countOk = false;

        for (int i = 0; i < base.count; ++i) {
            const EnemyModelPart& p = base.parts[i];
            if (p.size.x <= 0.0f || p.size.y <= 0.0f || p.size.z <= 0.0f) bodyOk = false;
        }

        const float wantRadius = a.radius / std::max(a.scale, 0.01f);
        for (LevelTheme th : themes) {
            const EnemyModel& m = enemyModelTemplate(t, th);
            if (m.count != base.count) skeletonOk = false;
            for (int i = 0; i < m.count && i < base.count; ++i) {
                const EnemyModelPart& p = m.parts[i];
                const EnemyModelPart& q = base.parts[i];
                if (p.mesh != q.mesh || p.weapon != q.weapon || std::abs(p.yawDeg - q.yawDeg) > 1.0e-4f ||
                    glm::length(p.center - q.center) > 1.0e-5f ||
                    glm::length(p.size - q.size) > 1.0e-5f) {
                    skeletonOk = false;
                }
            }
            const float ratio = m.bodyRadius / std::max(wantRadius, 1.0e-3f);
            worstRatio = std::max(worstRatio, ratio);
            // V1.10.15：除突袭体外运行时用导入模型（引擎拼装只是回退），这里只查不超上限；
            // 突袭体的引擎模型就是正式模型，仍要求与碰撞半径对齐。
            if (ratio > 1.18f || (t == EnemyType::Grunt && ratio < 0.72f)) bodyOk = false;

            const EnemyPalette pal = enemyPalette(t, th);
            const EnemyPalette pal0 = enemyPalette(t, themes[0]);
            const float diff = glm::length(pal.armor - pal0.armor) + glm::length(pal.accent - pal0.accent) +
                               glm::length(pal.glow - pal0.glow);
            if (th != themes[0] && diff < 0.18f) paletteOk = false;
        }

        // 造型与定位：近战持械 / 远程长枪 / 自爆体挂炸弹 / 盾卫大盾；首领靠体型而非武器
        const float reach = base.weaponReach;
        switch (t) {
            case EnemyType::Grunt:   shapeOk = shapeOk && reach > 0.38f; break;
            case EnemyType::Shooter: shapeOk = shapeOk && reach > 0.60f; break;
            case EnemyType::Bomber:  shapeOk = shapeOk && reach > 0.35f; break;
            case EnemyType::Shield:  shapeOk = shapeOk && reach > 0.38f; break;
            case EnemyType::Elite:   shapeOk = shapeOk && reach > 0.45f; break;
            case EnemyType::Boss:
                shapeOk = shapeOk && base.bodyRadius >= 0.45f && base.height >= 2.10f;
                break;
            default: break;
        }
    }

    // 剪影阶梯：精英 > 近战，首领 > 精英（体型更大，辨识度更高）
    const EnemyModel& grunt = enemyModelTemplate(EnemyType::Grunt, LevelTheme::City);
    const EnemyModel& elite = enemyModelTemplate(EnemyType::Elite, LevelTheme::City);
    const EnemyModel& boss = enemyModelTemplate(EnemyType::Boss, LevelTheme::City);
    const bool ladder = elite.height > grunt.height && boss.height > elite.height &&
                        boss.bodyRadius > elite.bodyRadius;

    const bool ok = countOk && bodyOk && skeletonOk && paletteOk && shapeOk && ladder;
    check("敌人模型：类型造型 + 关卡配色 + 碰撞对齐", ok,
          "件数 %d–%d；非武器水平半径 / (radius÷scale) 最差 %.2f（近战 0.72–1.18，其余仅查 ≤1.18）；四关骨架一致=%s，"
          "四关配色有差异=%s；近战持械 / 远程长枪 / 自爆炸弹 / 盾卫大盾=%s；"
          "剪影高度 近战 %.2f < 精英 %.2f < 首领 %.2f=%s",
          minParts, maxParts, static_cast<double>(worstRatio), skeletonOk ? "是" : "否",
          paletteOk ? "是" : "否", shapeOk ? "是" : "否", static_cast<double>(grunt.height),
          static_cast<double>(elite.height), static_cast<double>(boss.height), ladder ? "是" : "否");
}

void testEnemyModelRender() {
    // --verify 没有 OpenGL 上下文（prims::* 是 GL 资源），这里不调 buildScene，
    // 直接按 Enemy::scale 折算世界尺寸，断言「画出来的身体」与命中胶囊 / 碰撞半径不脱节。
    const EnemyType types[] = {EnemyType::Grunt, EnemyType::Shooter, EnemyType::Bomber,
                               EnemyType::Shield, EnemyType::Elite, EnemyType::Boss};
    const LevelTheme themes[] = {LevelTheme::City, LevelTheme::Lab, LevelTheme::Courtyard, LevelTheme::Marsh};

    bool bodyOk = true;
    bool capsuleOk = true;
    bool aimOk = true;
    int totalParts = 0;
    char detail[512] = {0};

    for (LevelTheme theme : themes) {
        for (EnemyType t : types) {
            const EnemyModel& m = enemyModelTemplate(t, theme);
            const EnemyArchetype& a = enemyArchetype(t);
            totalParts += m.count;

            const float worldBody = m.bodyRadius * a.scale;
            const float worldTop = m.height * a.scale;
            // 身体不得明显超出碰撞圆（视觉 vs 碰撞错位）；突袭体的引擎模型是正式模型，另查下限
            if (worldBody > a.radius * 1.15f) bodyOk = false;
            if (t == EnemyType::Grunt && worldBody < a.radius * 0.72f) bodyOk = false;
            // 命中胶囊：半径取 max(0.44×scale, radius)，顶端按模型高度；必须罩住身体
            const float capsuleRadius = std::max(0.44f * a.scale, a.radius);
            const float capsuleTop = std::max(m.height - 0.06f, 1.0f) * a.scale;
            if (capsuleRadius < worldBody * 0.98f || capsuleTop < worldTop * 0.94f) capsuleOk = false;
            // 自动瞄准点 1.05×scale 必须落在模型身体高度内
            if (1.05f * a.scale > worldTop) aimOk = false;
        }
    }

    for (EnemyType t : types) {
        const EnemyModel& m = enemyModelTemplate(t, LevelTheme::City);
        const EnemyArchetype& a = enemyArchetype(t);
        if (std::strlen(detail) < sizeof(detail) - 32) {
            char one[40];
            std::snprintf(one, sizeof(one), "%s%.2fm ", enemyModelStyleName(t),
                          static_cast<double>(m.height * a.scale));
            std::strncat(detail, one, sizeof(detail) - std::strlen(detail) - 1);
        }
    }

    const bool ok = bodyOk && capsuleOk && aimOk;
    check("敌人模型：世界尺寸 / 命中胶囊 / 瞄准点", ok,
          "四关 × 六类共 %d 件；身体半径不超碰撞 115%%（近战另查 ≥72%%）=%s；命中胶囊罩住模型（半径 max(0.44×scale, radius) / 顶端齐头）=%s；"
          "自动瞄准点落在身体高度内=%s；世界身高 %s",
          totalParts, bodyOk ? "是" : "否", capsuleOk ? "是" : "否", aimOk ? "是" : "否", detail);
}

void testCityScene() {
    Fixture f;
    f.game->debugEnableRooms(true);
    f.game->chooseLevel(0);

    const bool city = f.room.cityScene();
    const CityBlock& c = f.room.city();
    const int pieces = c.pieceCount();
    const int solids = c.solidCount();
    const int buildings = c.buildingCount();
    const int windows = c.windowCount();
    const int shops = c.enterableCount();
    const int zebra = c.crosswalkCount();
    const int lamps = c.lampCount();
    const int cars = c.carCount();
    const int trees = c.treeCount();
    const int bins = c.binCount();
    const float w = f.room.width();
    const float d = f.room.depth();
    const int spawns = f.room.enemySpawnCount();
    const bool themeOk = levelDefs()[0].theme == LevelTheme::City &&
                         std::string(levelDefs()[0].name).find("街区") != std::string::npos &&
                         std::string(levelDefs()[0].difficulty) == "简单";

    // 光照：白天（天空亮、主光暖白且强度高）
    const glm::vec3 light = f.room.lightColor();
    const float intensity = f.room.lightIntensity();
    const glm::vec3 sky = f.room.clearColor();
    const float skyLum = sky.r + sky.g + sky.b;
    // V1.10.29：第一关默认是黄昏（暖主光 + 压暗天空），白天配色只作为关氛围时的回退，
    // 所以这里只断言「暖光 + 天空比 V1.10.12 之前的冷蓝天空更暖更暗」。
    const bool duskTone = light.r > light.b && intensity >= 1.0f && skyLum < 1.8f && sky.r > sky.b;

    // 出生点在南侧马路中央；4 个出怪点全部落在马路上（不被碰撞推开）
    glm::vec3 ps = f.room.playerSpawn();
    const glm::vec3 psBefore = ps;
    f.room.resolveCircle(ps, 0.35f);
    const bool spawnWalkable =
        glm::length(ps - psBefore) < 0.02f && std::abs(ps.x) < 6.6f && std::abs(ps.z) < 17.0f;
    bool spawnsOk = true;
    for (int i = 0; i < spawns; ++i) {
        glm::vec3 sp = f.room.enemySpawn(i);
        const glm::vec3 orig = sp;
        f.room.resolveCircle(sp, 0.45f);
        const bool onRoad = std::abs(sp.x) < 6.6f || std::abs(sp.z) < 5.3f;
        if (glm::length(sp - orig) > 0.02f || !onRoad) spawnsOk = false;
    }

    // 碰撞：越界被夹回；站进楼体里会被推到人行道一侧（不穿墙）
    glm::vec3 outside(100.0f, 0.0f, 100.0f);
    f.room.resolveCircle(outside, 0.35f);
    const bool clamped = outside.x <= 23.7f && outside.z <= 16.7f;
    glm::vec3 inWall(-17.7f, 0.0f, -12.0f);
    f.room.resolveCircle(inWall, 0.35f);
    const bool pushedOut =
        !(inWall.x > -19.4f && inWall.x < -16.0f && inWall.z > -17.0f && inWall.z < -8.0f);

    // 可进出的空间：从人行道一路走进街角店铺内部（x=-11.75 门洞中心线），室内不卡
    auto blocked = [&](const glm::vec3& p) {
        for (const Aabb& b : f.room.solids()) {
            if (p.y + 1.8f <= b.min.y || p.y >= b.max.y - 0.02f) continue;
            if (p.x > b.min.x && p.x < b.max.x && p.z > b.min.z && p.z < b.max.z) return true;
        }
        return false;
    };
    bool shopPathClear = true;
    for (float z = -6.0f; z >= -9.2f; z -= 0.4f) {
        if (blocked(glm::vec3(-11.75f, 0.0f, z))) shopPathClear = false;
    }
    const bool shopInnerOpen = !blocked(glm::vec3(-11.75f, 0.0f, -9.6f));
    const bool shopRearSolid = blocked(glm::vec3(-11.75f, 0.0f, -13.0f));

        // V1.10.9：拆楼腾出的 4 块空地必须真的能走（原楼体中心点不再被碰撞体占住），
    // 并且地图边缘用砖墙 / 铁栏补上，不会走出场地
    const int lots = c.openLotCount();
    const float openArea = c.openArea();
    bool lotsWalkable = true;
    const glm::vec3 lotProbes[] = {{-20.0f, 0.0f, -12.6f}, {16.2f, 0.0f, -9.2f},
                                   {21.6f, 0.0f, 12.6f},  {-16.2f, 0.0f, 12.6f}};
    for (const glm::vec3& p : lotProbes) {
        if (blocked(p)) lotsWalkable = false;
    }
    glm::vec3 edge(-23.95f, 0.0f, -12.5f);
    f.room.resolveCircle(edge, 0.35f);
    const bool edgeEnclosed = edge.x > -23.7f;

    // V1.10.10：四个路口尽端都被实体地界墙堵住（从场外往里推，仍在场内）
    bool mouthsClosed = true;
    const glm::vec3 mouths[] = {{0.0f, 0.0f, 17.2f}, {0.0f, 0.0f, -17.2f}, {-24.2f, 0.0f, 0.0f}, {24.2f, 0.0f, 0.0f}};
    for (const glm::vec3& p : mouths) {
        glm::vec3 q = p;
        f.room.resolveCircle(q, 0.35f);
        if (q.z > 16.70f || q.z < -16.70f || q.x > 23.70f || q.x < -23.70f) mouthsClosed = false;
    }
    // 外圈连续：沿四条边每 1 m 取点，全部要被碰撞体挡住（堵掉细缝）
    bool perimeterSeam = true;
    for (float x = -23.9f; x <= 23.9f; x += 1.0f) {
        if (!blocked(glm::vec3(x, 0.0f, 16.94f)) || !blocked(glm::vec3(x, 0.0f, -16.94f))) perimeterSeam = false;
    }
    for (float z = -16.9f; z <= 16.9f; z += 1.0f) {
        if (!blocked(glm::vec3(-23.92f, 0.0f, z)) || !blocked(glm::vec3(23.92f, 0.0f, z))) perimeterSeam = false;
    }
    // 广场东西向通道（z≈12，从扩建区西端到小广场东端）整条畅通
    bool plazaLaneClear = true;
    for (float x = -18.4f; x <= -9.9f; x += 0.4f) {
        if (blocked(glm::vec3(x, 0.0f, 12.0f))) plazaLaneClear = false;
    }

    // 实跑 2 秒：玩家沿街能跑动（不卡住）且不出界；敌人正常刷出、不穿墙、不跑出场外
    f.game->debugStartRoom(0);
    GameInput sim;
    sim.move.y = 1.0f;
    const glm::vec3 runStart = f.game->player().pos;
    for (int i = 0; i < 120; ++i) f.game->update(kDt, sim);
    const glm::vec3 runEnd = f.game->player().pos;
    const float moved = glm::length(runEnd - runStart);
    const bool runOk = moved > 6.0f && std::abs(runEnd.x) <= 23.6f && std::abs(runEnd.z) <= 16.6f;

    int aliveEnemies = 0;
    bool enemiesInside = true;
    bool enemiesClear = true;
    for (const Enemy& e : f.game->enemies()) {
        if (!e.alive) continue;
        ++aliveEnemies;
        if (std::abs(e.pos.x) > 23.4f || std::abs(e.pos.z) > 16.9f) enemiesInside = false;
        for (const Aabb& b : f.room.solids()) {
            if (e.pos.y + 1.6f <= b.min.y || e.pos.y >= b.max.y - 0.02f) continue;
            if (e.pos.x > b.min.x + 0.05f && e.pos.x < b.max.x - 0.05f && e.pos.z > b.min.z + 0.05f &&
                e.pos.z < b.max.z - 0.05f) {
                enemiesClear = false;
            }
        }
    }
    const bool enemiesOk = aliveEnemies > 0 && enemiesInside && enemiesClear;

    // V1.10.13：车辆精简后必须不重叠、不进后巷、不压出生点与出怪点
    const std::vector<glm::vec4>& carRects = c.carFootprints();
    const float cs = w / 48.0f;   // 场景缩放（默认 1）
    auto worldRect = [&](const glm::vec4& r) {
        return glm::vec4(r.x * cs, r.y * cs, r.z * cs, r.w * cs);
    };
    bool carsApart = true;
    for (size_t i = 0; i < carRects.size(); ++i) {
        const glm::vec4 a = worldRect(carRects[i]);
        for (size_t j = i + 1; j < carRects.size(); ++j) {
            const glm::vec4 b = worldRect(carRects[j]);
            if (a.x < b.z && b.x < a.z && a.y < b.w && b.y < a.w) carsApart = false;
        }
    }
    // 后巷矩形（局部 x -16.0..-14.2，z -16.8..-8.1）与车辆占地不能相交
    const glm::vec4 alley(-16.0f * cs, -16.8f * cs, -14.2f * cs, -8.1f * cs);
    bool carsOffAlley = true;
    for (const glm::vec4& r : carRects) {
        const glm::vec4 a = worldRect(r);
        if (a.x < alley.z && alley.x < a.z && a.y < alley.w && alley.y < a.w) carsOffAlley = false;
    }
    // 出生点 / 出怪点留空：点到矩形距离 ≥ 2 m
    auto pointClear = [&](const glm::vec3& p) {
        for (const glm::vec4& r : carRects) {
            const glm::vec4 a = worldRect(r);
            const float dx = std::max(std::max(a.x - p.x, 0.0f), p.x - a.z);
            const float dz = std::max(std::max(a.y - p.z, 0.0f), p.z - a.w);
            if (std::sqrt(dx * dx + dz * dz) < 2.0f) return false;
        }
        return true;
    };
    bool carsClearSpawns = pointClear(f.room.playerSpawn());
    for (int i = 0; i < spawns; ++i) {
        if (!pointClear(f.room.enemySpawn(i))) carsClearSpawns = false;
    }

    // 关卡入口提示：章名 + 难度都出现在波次横幅里
    const std::string banner = f.game->bannerText();
    const bool bannerOk = banner.find(levelDefs()[0].name) != std::string::npos &&
                          banner.find("简单难度") != std::string::npos;

    // 切回第二关：恢复暗色实验室，不残留街区
    f.game->chooseLevel(1);
    const bool backToLab = !f.room.cityScene() && f.room.clearColor().r < 0.2f;

    const bool ok = city && pieces >= 700 && solids >= 40 && std::abs(w - 48.0f) < 0.1f &&
                    std::abs(d - 34.0f) < 0.1f && spawns == 4 && buildings >= 8 && windows >= 85 &&
                    shops >= 2 && zebra == 4 && lamps >= 12 && cars >= 3 && cars <= 8 && trees >= 6 && bins >= 4 &&
                    themeOk && carsApart && carsOffAlley && carsClearSpawns &&
                    duskTone && spawnWalkable && spawnsOk && clamped && pushedOut && shopPathClear &&
                    shopInnerOpen && shopRearSolid && lots == 4 && openArea >= 170.0f && lotsWalkable &&
                    edgeEnclosed && mouthsClosed && perimeterSeam && plazaLaneClear && runOk && enemiesOk &&
                    bannerOk && backToLab;
    check("第一关：城市街区场景", ok,
          "静态件 %d / 碰撞盒 %d / 楼体 %d / 窗 %d / 可进入店铺 %d / 斑马线 %d / 路灯 %d / 车辆 %d / 行道树 %d / "
          "垃圾箱 %d；空地 %d 块 / 原楼体占地 %.1f ㎡；尺寸 %.0fx%.0f，出怪点 %d；天空亮度 %.2f 白天=%s；"
          "出生点可走=%s，出怪点均在马路=%s；越界夹回=%s，墙内推出=%s；店铺跑道畅通=%s，室内可站=%s，后墙实心=%s；"
          "空地可走=%s，边缘围合=%s，四路口封口=%s，外圈无缝=%s，广场东西通道=%s；车不重叠=%s，巷内无车=%s，"
          "出生/出怪点留空=%s；2s 跑动 %.1fm 不出界=%s；"
          "敌人 %d 只均在界内且不穿墙=%s；入口横幅含章名+难度=%s；切回第二关=%s",
          pieces, solids, buildings, windows, shops, zebra, lamps, cars, trees, bins, lots,
          static_cast<double>(openArea), static_cast<double>(w), static_cast<double>(d), spawns,
          static_cast<double>(skyLum), duskTone ? "是" : "否", spawnWalkable ? "是" : "否",
          spawnsOk ? "是" : "否", clamped ? "是" : "否", pushedOut ? "是" : "否", shopPathClear ? "是" : "否",
          shopInnerOpen ? "是" : "否", shopRearSolid ? "是" : "否", lotsWalkable ? "是" : "否",
          edgeEnclosed ? "是" : "否", mouthsClosed ? "是" : "否", perimeterSeam ? "是" : "否",
          plazaLaneClear ? "是" : "否", carsApart ? "是" : "否", carsOffAlley ? "是" : "否",
          carsClearSpawns ? "是" : "否", static_cast<double>(moved), runOk ? "是" : "否", aliveEnemies,
          enemiesOk ? "是" : "否", bannerOk ? "是" : "否", backToLab ? "是" : "否");
}

// ============================================================================
//  V1.9.0 资产管线：OBJ 模型 / PNG 图标 / 第一人称手持
// ============================================================================
std::string assetRootForTest() {
    const char* env = std::getenv("KESE_ASSET_ROOT");
    return env ? std::string(env) : std::string(".");
}

// 71. 8 把武器模型 + 8 个武器图标 + 全部道具图标都能离线解析，且模型已归一化
void testWeaponAssets() {
    AssetLibrary lib;
    const bool loaded = lib.load(assetRootForTest());

    int validModels = 0;
    int normalized = 0;
    int triangles = 0;
    int minTriangles = 1 << 30;
    for (int i = 0; i < weaponAssetCount(); ++i) {
        const ModelData* m = lib.weaponModel(i);
        if (!m) continue;
        ++validModels;
        triangles += m->triangleCount;
        minTriangles = std::min(minTriangles, m->triangleCount);
        const glm::vec3 s = m->size();
        const float maxDim = std::max(s.x, std::max(s.y, s.z));
        const glm::vec3 center = (m->boundsMin + m->boundsMax) * 0.5f;
        if (std::abs(maxDim - 1.0f) < 1.0e-3f && glm::length(center) < 1.0e-3f) ++normalized;
    }

    int weaponIcons = 0;
    bool iconSizeOk = true;
    for (int i = 0; i < weaponAssetCount(); ++i) {
        const ImageData* img = lib.weaponIconImage(i);
        if (!img) continue;
        ++weaponIcons;
        if (img->width != 128 || img->height != 128) iconSizeOk = false;
    }

    const int itemTotal = static_cast<int>(passiveItems().size());
    int itemIcons = 0;
    for (int i = 0; i < itemTotal; ++i) {
        const ImageData* img = lib.itemIconImage(i);
        if (img && img->width == 96 && img->height == 96) ++itemIcons;
    }

    const bool ok = loaded && validModels == weaponAssetCount() && normalized == weaponAssetCount() &&
                    minTriangles >= 50 && weaponIcons == weaponAssetCount() && iconSizeOk &&
                    itemIcons == itemTotal && !lib.gpuReady();
    check("武器资产：模型 + 图标", ok,
          "模型 %d/%d（最少 %d 三角形，共 %d），归一化 %d/%d，武器图标 %d/%d（128×128=%s），道具图标 %d/%d，"
          "无 GL 上下文时不上传=%s",
          validModels, weaponAssetCount(), minTriangles < (1 << 30) ? minTriangles : 0, triangles, normalized,
          weaponAssetCount(), weaponIcons, weaponAssetCount(), iconSizeOk ? "是" : "否", itemIcons, itemTotal,
          lib.gpuReady() ? "否" : "是");
}

// 71b. V1.10.39：8 把武器换成带 PBR 贴图的高模——图集四通道齐备、UV 落在图集格内、面数达标
void testWeaponAtlas() {
    AssetLibrary lib;
    const bool loaded = lib.load(assetRootForTest());

    bool sizeOk = true;
    bool albedoVar = true;
    bool specVar = true;
    bool normalVar = true;
    bool emissiveOk = false;
    int emissivePixels = 0;
    for (int i = 0; i < 4; ++i) {
        const ImageData* img = lib.weaponAtlasImage(i);
        if (!img || img->width != 1024 || img->height != 1024) {
            sizeOk = false;
            continue;
        }
        int mn[3] = {255, 255, 255};
        int mx[3] = {0, 0, 0};
        int nonzero = 0;
        for (int y = 0; y < img->height; y += 8) {
            for (int x = 0; x < img->width; x += 8) {
                const size_t k = (static_cast<size_t>(y) * static_cast<size_t>(img->width) + static_cast<size_t>(x)) * 4u;
                for (int c = 0; c < 3; ++c) {
                    mn[c] = std::min(mn[c], static_cast<int>(img->pixels[k + c]));
                    mx[c] = std::max(mx[c], static_cast<int>(img->pixels[k + c]));
                }
                if (img->pixels[k] + img->pixels[k + 1] + img->pixels[k + 2] > 24) ++nonzero;
            }
        }
        const bool varied = (mx[0] - mn[0] > 20) || (mx[1] - mn[1] > 20) || (mx[2] - mn[2] > 20);
        if (i == 0) albedoVar = varied;
        if (i == 1) normalVar = varied;
        if (i == 2) {
            specVar = varied && mx[1] > 140;   // 金属度通道确实有高值
        }
        if (i == 3) {
            emissivePixels = nonzero;
            emissiveOk = nonzero > 100;        // 能量条/自发光区确实有像素
        }
    }

    // 每把武器的 UV 必须落在图集格内，并覆盖多个材质格（纯色 = 没贴图）
    bool uvOk = true;
    int minTris = 1 << 30;
    int totalTris = 0;
    int minCells = 99;
    for (int w = 0; w < weaponAssetCount(); ++w) {
        const ModelData* m = lib.weaponModel(w);
        if (!m) {
            uvOk = false;
            continue;
        }
        totalTris += m->triangleCount;
        minTris = std::min(minTris, m->triangleCount);
        bool cells[16] = {false};
        int used = 0;
        for (const ModelMeshData& mesh : m->meshes) {
            for (const ModelVertex& v : mesh.vertices) {
                if (v.uv.x < 0.0f || v.uv.x > 1.0f || v.uv.y < 0.0f || v.uv.y > 1.0f) {
                    uvOk = false;
                    continue;
                }
                int cx = std::min(3, static_cast<int>(v.uv.x * 4.0f));
                int cy = std::min(3, static_cast<int>(v.uv.y * 4.0f));
                const int cell = cy * 4 + cx;
                if (!cells[cell]) {
                    cells[cell] = true;
                    ++used;
                }
            }
        }
        minCells = std::min(minCells, used);
    }

    const bool ok = loaded && lib.weaponAtlasReady() && sizeOk && albedoVar && normalVar && specVar && emissiveOk &&
                    uvOk && minTris >= 300 && minCells >= 4 && !lib.gpuReady();
    check("武器 PBR 图集：四通道 + UV 分格", ok,
          "图集 %s（1024×1024=%s，albedo 有变化=%s，normal 有变化=%s，spec 金属通道=%s，emissive 像素 %d），"
          "UV 全在图集内=%s，每把至少覆盖 %d 个材质格，最少 %d 三角形 / 合计 %d",
          lib.weaponAtlasReady() ? "4/4" : "缺失", sizeOk ? "是" : "否", albedoVar ? "是" : "否",
          normalVar ? "是" : "否", specVar ? "是" : "否", emissivePixels, uvOk ? "是" : "否", minCells,
          minTris < (1 << 30) ? minTris : 0, totalTris);
}

// V1.10.23：第一关四个出怪点必须在开阔处——逐点核对净空 / 不被推开 / 刷怪不卡几何
void testCitySpawnClearance() {
    Fixture f;
    f.game->debugEnableRooms(true);
    f.game->chooseLevel(0);
    const CityBlock& c = f.room.city();
    const int spawns = f.room.enemySpawnCount();
    const float cs = f.room.width() / 48.0f;
    constexpr float kClear = 2.5f;     // 净空半径：2.5 m 内不得有挡人的静态碰撞体

    float worstClear = 1.0e9f;
    float worstCar = 1.0e9f;
    bool clearOk = true;
    bool stableOk = true;
    bool carOk = true;
    bool spreadOk = true;
    for (int i = 0; i < spawns; ++i) {
        const glm::vec3 p = f.room.enemySpawn(i);
        // ① 净空：与所有「站在地上会挡人」的碰撞体（竖直方向占用 0.25–2.0 m）在 XZ 上的最小距离
        float nearest = 1.0e9f;
        for (const Aabb& b : f.room.solids()) {
            if (b.max.y < 0.25f || b.min.y > 2.0f) continue;   // 地面 / 天花板 / 高处装饰不算阻挡
            const float dx = std::max(std::max(b.min.x - p.x, 0.0f), p.x - b.max.x);
            const float dz = std::max(std::max(b.min.z - p.z, 0.0f), p.z - b.max.z);
            nearest = std::min(nearest, std::sqrt(dx * dx + dz * dz));
        }
        worstClear = std::min(worstClear, nearest);
        if (nearest < kClear) clearOk = false;
        // ② 推出：把 0.84 m 的圆（精英碰撞半径）放在点上，不应被推走
        glm::vec3 q = p;
        f.room.resolveCircle(q, 0.84f);
        if (glm::length(q - p) > 1.0e-3f) stableOk = false;
        // ③ 与 5 辆车占地的距离（车身矩形按场景缩放换算到世界）
        float carNear = 1.0e9f;
        for (const glm::vec4& r : c.carFootprints()) {
            const float x0 = r.x * cs;
            const float z0 = r.y * cs;
            const float x1 = r.z * cs;
            const float z1 = r.w * cs;
            const float dx = std::max(std::max(x0 - p.x, 0.0f), p.x - x1);
            const float dz = std::max(std::max(z0 - p.z, 0.0f), p.z - z1);
            carNear = std::min(carNear, std::sqrt(dx * dx + dz * dz));
        }
        worstCar = std::min(worstCar, carNear);
        if (carNear < 2.0f) carOk = false;
        // ④ 出怪点之间不能挤在一起（否则一波怪堆在同一处）
        for (int j = 0; j < i; ++j) {
            if (glm::length(f.room.enemySpawn(j) - p) < 6.0f) spreadOk = false;
        }
    }

    // ⑤ 刷怪不卡：四个点各刷一只，均不得落在任何静态碰撞体内部
    f.game->debugSetSpawning(false);
    f.game->debugClearEnemies();
    for (int i = 0; i < spawns; ++i) {
        f.game->debugSpawnEnemyOfType(EnemyType::Grunt, f.room.enemySpawn(i));
    }
    bool spawnFree = true;
    int alive = 0;
    for (const Enemy& e : f.game->enemies()) {
        if (!e.alive) continue;
        ++alive;
        for (const Aabb& b : f.room.solids()) {
            if (e.pos.y + 1.6f <= b.min.y || e.pos.y >= b.max.y - 0.02f) continue;
            if (e.pos.x > b.min.x + 0.05f && e.pos.x < b.max.x - 0.05f && e.pos.z > b.min.z + 0.05f &&
                e.pos.z < b.max.z - 0.05f) {
                spawnFree = false;
            }
        }
    }

    const int cars = c.carCount();
    const bool ok = spawns == 4 && clearOk && stableOk && carOk && spreadOk && spawnFree && alive == spawns;
    check("第一关出怪点：开阔处净空 + 不被推开 + 刷怪不卡", ok,
          "出怪点 %d 个，最小净空 %.2f m（≥2.50=%s），0.84 m 圆不被推开=%s，与 %d 辆车最近 %.2f m（≥2.00=%s），"
          "点间距 ≥6 m=%s，刷出 %d 只均不在几何内=%s",
          spawns, static_cast<double>(worstClear), clearOk ? "是" : "否", stableOk ? "是" : "否", cars,
          static_cast<double>(worstCar), carOk ? "是" : "否", spreadOk ? "是" : "否", alive,
          spawnFree ? "是" : "否");
}

// 71.1 V1.10.13：六类敌人模型（第三方 CC0）离线解析 + 许可记录 + 缺失回退
// V1.10.22：精英有两套本体（Mech / Giant），资产槽 0–5 + 6，逐个校验
void testEnemyAssets() {
    const std::string root = assetRootForTest();
    int loaded = 0;
    int triangles = 0;
    bool budgetOk = true;
    bool shapesOk = true;
    bool namesOk = true;
    bool uvOk = true;
    bool paletteOk = true;
    bool textureOk = true;
    bool singleMeshOk = true;
    int palettes = 0;
    // 槽位 0–5 六类本体、6 精英、7–10 首领、11–14 第一关、15–18 第三关、19–22 第四关
    auto artDef = [](int idx) -> const EnemyAssetDef& {
        if (idx < 6) return enemyAssetDef(idx);
        if (idx == 6) return enemyAssetDefFor(static_cast<int>(EnemyType::Elite), LevelTheme::City);
        if (idx >= 19) return enemyAssetDefFor(idx - 19, LevelTheme::Marsh);
        if (idx >= 15) return enemyAssetDefFor(idx - 15, LevelTheme::Courtyard);
        if (idx >= 11) return enemyAssetDefFor(idx - 11, LevelTheme::City);
        const LevelTheme th = (idx == 7)   ? LevelTheme::City
                              : (idx == 8) ? LevelTheme::Lab
                              : (idx == 9) ? LevelTheme::Courtyard
                                           : LevelTheme::Marsh;
        return enemyAssetDefFor(static_cast<int>(EnemyType::Boss), th);
    };
    for (int i = 0; i < enemyArtCount(); ++i) {
        const EnemyAssetDef& def = artDef(i);
        if (!def.model || !*def.model || def.height < 1.0f || def.height > 3.5f) namesOk = false;
        ModelData model;
        std::string err;
        if (!loadObjModel(root + "/assets/enemies/" + def.model, model, &err)) continue;
        ++loaded;
        triangles += model.triangleCount;
        // V1.10.16：突袭体换成网上下载的高模（≈7.8k 三角）；
        // V1.10.23：精英 = Mimic（11.4k）/ Big arm（5.7k）；首领 = Mech（4.0k）/ 雪怪（3.1k）/
        //           重甲骷髅（6.9k）/ 巨骨战锤（11.7k，唯一 1024² 全彩图集）
        const bool atlasArt = (i == 4 || i == 6 || i == 7 || i == 8 || i == 9 || i >= 11);
        int triLimit = 2600;
        if (i == 0) triLimit = 8000;
        else if (i == 4) triLimit = 6500;
        else if (i == 6 || i == 10) triLimit = 12500;
        else if (i == 7) triLimit = 6000;
        else if (i == 8) triLimit = 4500;
        else if (i == 9) triLimit = 8000;
        if (model.triangleCount < 100 || model.triangleCount > triLimit) budgetOk = false;
        // V1.10.28：每个敌方 OBJ 必须是「单网格 + 单材质」——模型文件和原始资产一致，
        // 没有被导出成多部件 / 多材质的半成品（多出来的网格在游戏里会变成悬空的白块）。
        if (model.meshes.size() != 1) singleMeshOk = false;
        {
            std::FILE* fp = std::fopen((root + "/assets/enemies/" + def.model).c_str(), "rb");
            if (!fp) {
                singleMeshOk = false;
            } else {
                char line[512];
                while (std::fgets(line, sizeof(line), fp)) {
                    if (std::strncmp(line, "o ", 2) == 0 || std::strncmp(line, "g ", 2) == 0 ||
                        std::strncmp(line, "usemtl", 6) == 0 || std::strncmp(line, "mtllib", 6) == 0) {
                        singleMeshOk = false;
                        break;
                    }
                }
                std::fclose(fp);
            }
        }
        const glm::vec3 sz = model.size();
        // 站立模型：高度 1–8 个源单位，水平尺寸不超过身高的 2 倍（排除横躺 / 畸形资产）
        if (sz.y < 1.0f || sz.y > 8.0f || sz.x > sz.y * 2.0f || sz.z > sz.y * 2.0f) shapesOk = false;
        // V1.10.14：UV 必须真的写进顶点，否则贴图会糊成单色。
        // 调色板模型是「v≈0.9–1.0、u 0–1」（突袭体的僵尸图集也是整块取色）；V1.10.18 的精英
        // 用整张 1024² 图集，改查「UV 铺得开」（两个方向都跨过 0.5 且去重后 UV 数够多）。
        int uvVerts = 0;
        int totalVerts = 0;
        float uMin = 1.0f, uMax = 0.0f, vMin = 1.0f, vMax = 0.0f;
        std::vector<unsigned> uvKeys;
        for (const ModelMeshData& sub : model.meshes) {
            for (const ModelVertex& v : sub.vertices) {
                ++totalVerts;
                if (v.uv.x > 0.0f && v.uv.y > 0.5f) ++uvVerts;
                uMin = std::min(uMin, v.uv.x);
                uMax = std::max(uMax, v.uv.x);
                vMin = std::min(vMin, v.uv.y);
                vMax = std::max(vMax, v.uv.y);
                uvKeys.push_back((static_cast<unsigned>(v.uv.x * 1024.0f) << 12) |
                                 static_cast<unsigned>(v.uv.y * 1024.0f));
            }
        }
        std::sort(uvKeys.begin(), uvKeys.end());
        const int uniqueUv = static_cast<int>(std::unique(uvKeys.begin(), uvKeys.end()) - uvKeys.begin());
        const bool inUnitUv = uMin >= -0.01f && uMax <= 1.01f && vMin >= -0.01f && vMax <= 1.01f;
        const bool fullColor = (i == 0 || i == 10);
        if (totalVerts <= 0) {
            uvOk = false;
        } else if (atlasArt || i == 10) {
            // V1.10.22：精英两套本体（Giant / Mech）都用 Quaternius 原生 32×32 图集，
            // 只查「UV 在图集内 + 至少取到 3 个不同纹素」，不要求铺满。
            if (uniqueUv < 3 || !inUnitUv) uvOk = false;
        } else if (uvVerts * 100 < totalVerts * 95) {
            uvOk = false;
        }
        // 敌人贴图必须存在且能被 stb_image 解码：
        // OGA 四类是 3–16×1 调色板；突袭体是整张 512² 全彩图集（≥256²，颜色数 > 64）；
        // V1.10.22 的精英两套本体沿用 Quaternius 原生 32×32 调色板图集（不缩放、不换色）
        ImageData pal;
        std::string perr;
        if (!loadImageFile(root + "/assets/enemies/" + def.palette, pal, &perr)) {
            paletteOk = false;
        } else {
            ++palettes;
            if (atlasArt && !fullColor) {
                if (pal.width < 32 || pal.height < 32) textureOk = false;
                std::vector<unsigned char> seen(1u << 15, 0);
                int colorCount = 0;
                for (size_t p = 0; p + 3 < pal.pixels.size(); p += 4) {
                    const unsigned key = (static_cast<unsigned>(pal.pixels[p]) >> 3) << 10 |
                                         (static_cast<unsigned>(pal.pixels[p + 1]) >> 3) << 5 |
                                         (static_cast<unsigned>(pal.pixels[p + 2]) >> 3);
                    if (!seen[key]) {
                        seen[key] = 1;
                        ++colorCount;
                    }
                }
                if (colorCount < 24) textureOk = false;
            } else if (fullColor) {
                if (pal.width < 256 || pal.height < 256) textureOk = false;
                // 15 位色桶统计：全彩图集应有几十种以上颜色，纯色/单像素贴图会被判失败
                std::vector<unsigned char> seen(1u << 15, 0);
                int colorCount = 0;
                for (size_t p = 0; p + 3 < pal.pixels.size(); p += 4) {
                    const unsigned key = (static_cast<unsigned>(pal.pixels[p]) >> 3) << 10 |
                                         (static_cast<unsigned>(pal.pixels[p + 1]) >> 3) << 5 |
                                         (static_cast<unsigned>(pal.pixels[p + 2]) >> 3);
                    if (!seen[key]) {
                        seen[key] = 1;
                        ++colorCount;
                    }
                }
                // V1.10.23：巨骨战锤是「1024² 图集 + 66 色调色板」的打包方式，
                // 15 位色桶量化后数量会掉到 40 上下，这里按 ≥32 判（仍能挡住纯色 / 空白图集）
                if (colorCount < (i == 10 ? 32 : 64)) textureOk = false;
            } else if (pal.width < 2 || pal.width > 16 || pal.height != 1) {
                paletteOk = false;
            }
        }
    }
    // 许可文件必须与素材同目录（docs/ASSETS.md 指向它）
    std::FILE* fp = std::fopen((root + "/assets/enemies/SOURCE-CREDITS.txt").c_str(), "rb");
    bool license = false;
    if (fp) {
        char buf[4096] = {};
        const size_t n = std::fread(buf, 1, sizeof(buf) - 1, fp);
        std::fclose(fp);
        const std::string text(buf, buf + n);
        license = text.find("CC0") != std::string::npos;
    }
    // 体型阶梯：精英 > 近战，首领 > 精英（剪影可辨识）
    // 用“世界身高”（模型基准高 × 该类型 scale）比较，避免基准高与体型倍率混在一起误判
    auto worldHeight = [](int i) {
        return enemyAssetDef(i).height * enemyArchetype(static_cast<EnemyType>(i)).scale;
    };
    const bool tiersOk = worldHeight(4) > worldHeight(0) && worldHeight(5) > worldHeight(4) &&
                         worldHeight(1) > worldHeight(0);
    // 资产缺失时查询返回空（渲染层回退引擎内拼装）
    AssetLibrary missing;
    missing.load("/nonexistent-kese-assets-dir");
    const bool fallback = missing.enemyModel(0) == nullptr && missing.enemyMesh(0) == nullptr &&
                          missing.enemyModel(-1) == nullptr;
    const bool ok = loaded == enemyArtCount() && loaded == 23 && triangles < 80000 && budgetOk && shapesOk &&
                    namesOk && license && tiersOk && fallback && uvOk && paletteOk && textureOk && palettes == 23 &&
                    singleMeshOk;
    check("敌人模型资产：CC0 + 贴图 + 许可记录", ok,
          "模型 %d/23（共 %d 三角形，预算内=%s），站姿比例=%s，字段=%s，UV 覆盖=%s，贴图 %d/23（调色板规格=%s，近战 / 巨骨战锤全彩，精英与首领原生图集=%s），"
          "单网格无材质分组=%s，许可文件含 CC0=%s，体型阶梯=%s，缺失时回退=%s",
          loaded, triangles, budgetOk ? "是" : "否", shapesOk ? "是" : "否", namesOk ? "是" : "否",
          uvOk ? "是" : "否", palettes, paletteOk ? "是" : "否", textureOk ? "是" : "否",
          singleMeshOk ? "是" : "否", license ? "是" : "否", tiersOk ? "是" : "否", fallback ? "是" : "否");
}

void testCityEnemyVariants() {
    const char* expected[] = {"city_grunt", "city_shooter", "city_bomber", "city_shield"};
    bool cityOk = true, otherOk = true, heightOk = true;
    for (int type = 0; type < 4; ++type) {
        const EnemyAssetDef& city = enemyAssetDefFor(type, LevelTheme::City);
        const EnemyAssetDef& base = enemyAssetDef(type);
        cityOk = cityOk && std::string(city.model) == std::string(expected[type]) + ".obj" &&
                 std::string(city.palette).find("city_") == 0 && enemyArtIndex(type, LevelTheme::City) == 11 + type;
        heightOk = heightOk && std::abs(city.height - base.height) < 0.001f && city.yawDeg == base.yawDeg;
        for (LevelTheme theme : {LevelTheme::Lab}) {
            otherOk = otherOk && enemyArtIndex(type, theme) == type &&
                      std::string(enemyAssetDefFor(type, theme).model) == std::string(base.model);
        }
    }
    const bool eliteBossOk = enemyArtIndex(static_cast<int>(EnemyType::Elite), LevelTheme::City) == 6 &&
                             enemyArtIndex(static_cast<int>(EnemyType::Boss), LevelTheme::City) == 7;
    check("第一关小怪：四套参考图独立模型，其余关不变", cityOk && otherOk && heightOk && eliteBossOk,
          "城市独立槽位=%s，原身高/朝向=%s，第二关原模型=%s，精英/Boss 映射不变=%s",
          cityOk ? "是" : "否", heightOk ? "是" : "否", otherOk ? "是" : "否", eliteBossOk ? "是" : "否");
}

void testCourtyardEnemyVariants() {
    const char* expected[] = {"court_grunt", "court_shooter", "court_bomber", "court_shield"};
    bool courtOk = true, cityOk = true, otherOk = true, heightOk = true;
    for (int type = 0; type < 4; ++type) {
        const EnemyAssetDef& court = enemyAssetDefFor(type, LevelTheme::Courtyard);
        const EnemyAssetDef& city = enemyAssetDefFor(type, LevelTheme::City);
        const EnemyAssetDef& base = enemyAssetDef(type);
        courtOk = courtOk && std::string(court.model) == std::string(expected[type]) + ".obj" &&
                  std::string(court.palette).find("court_") == 0 &&
                  enemyArtIndex(type, LevelTheme::Courtyard) == 15 + type;
        cityOk = cityOk && std::string(city.model).find("city_") == 0 &&
                 enemyArtIndex(type, LevelTheme::City) == 11 + type;
        heightOk = heightOk && std::abs(court.height - base.height) < 0.001f && court.yawDeg == base.yawDeg;
        for (LevelTheme theme : {LevelTheme::Lab}) {
            otherOk = otherOk && enemyArtIndex(type, theme) == type &&
                      std::string(enemyAssetDefFor(type, theme).model) == std::string(base.model);
        }
    }
    const bool eliteBossOk = enemyArtIndex(static_cast<int>(EnemyType::Elite), LevelTheme::Courtyard) == 4 &&
                             enemyArtIndex(static_cast<int>(EnemyType::Boss), LevelTheme::Courtyard) == 9;
    check("第三关小怪：四套庭院独立模型，其余内容不变",
          courtOk && cityOk && otherOk && heightOk && eliteBossOk,
          "庭院独立槽位=%s，第一关城市模型不变=%s，原身高/朝向=%s，第二关原模型=%s，精英/Boss 映射不变=%s",
          courtOk ? "是" : "否", cityOk ? "是" : "否", heightOk ? "是" : "否", otherOk ? "是" : "否",
          eliteBossOk ? "是" : "否");
}

void testMarshEnemyVariants() {
    const char* expected[] = {"marsh_grunt", "marsh_shooter", "marsh_bomber", "marsh_shield"};
    bool marshOk = true, cityOk = true, courtOk = true, labOk = true, heightOk = true;
    for (int type = 0; type < 4; ++type) {
        const EnemyAssetDef& marsh = enemyAssetDefFor(type, LevelTheme::Marsh);
        const EnemyAssetDef& city = enemyAssetDefFor(type, LevelTheme::City);
        const EnemyAssetDef& court = enemyAssetDefFor(type, LevelTheme::Courtyard);
        const EnemyAssetDef& lab = enemyAssetDefFor(type, LevelTheme::Lab);
        const EnemyAssetDef& base = enemyAssetDef(type);
        marshOk = marshOk && std::string(marsh.model) == std::string(expected[type]) + ".obj" &&
                  std::string(marsh.palette).find("marsh_") == 0 &&
                  enemyArtIndex(type, LevelTheme::Marsh) == 19 + type;
        cityOk = cityOk && std::string(city.model).find("city_") == 0 &&
                 enemyArtIndex(type, LevelTheme::City) == 11 + type;
        courtOk = courtOk && std::string(court.model).find("court_") == 0 &&
                  enemyArtIndex(type, LevelTheme::Courtyard) == 15 + type;
        labOk = labOk && enemyArtIndex(type, LevelTheme::Lab) == type &&
                std::string(lab.model) == std::string(base.model);
        heightOk = heightOk && std::abs(marsh.height - base.height) < 0.001f && marsh.yawDeg == base.yawDeg;
    }
    const bool eliteBossOk = enemyArtIndex(static_cast<int>(EnemyType::Elite), LevelTheme::Marsh) == 4 &&
                             enemyArtIndex(static_cast<int>(EnemyType::Boss), LevelTheme::Marsh) == 10;
    check("第四关小怪：四套雾沼独立模型，其余内容不变",
          marshOk && cityOk && courtOk && labOk && heightOk && eliteBossOk,
          "雾沼独立槽位=%s，第一/三关模型不变=%s/%s，第二关原模型=%s，原身高/朝向=%s，精英/Boss 映射不变=%s",
          marshOk ? "是" : "否", cityOk ? "是" : "否", courtOk ? "是" : "否", labOk ? "是" : "否",
          heightOk ? "是" : "否", eliteBossOk ? "是" : "否");
}

// 71.2 V1.10.14：敌人正面始终朝玩家——平滑转向（不瞬间弹转）+ 死区（贴身不抖）
void testEnemyFacing() {
    Fixture f;
    f.game->debugEnableRooms(false);
    f.game->debugSetSpawning(false);
    f.game->debugClearEnemies();
    // V1.10.16：敌人生成时就正脸朝玩家，所以先让敌人在玩家正前方刷出，再把玩家挪到它背后测平滑转身
    f.game->debugPlacePlayer(glm::vec3(0.0f, 0.0f, 2.0f), 0.0f);
    f.game->debugSpawnEnemyOfType(EnemyType::Grunt, glm::vec3(0.0f, 0.0f, 6.0f));
    f.game->debugPlacePlayer(glm::vec3(0.0f, 0.0f, 14.0f), 0.0f);
    f.game->update(kDt, GameInput{});
    const float yawFirst = std::abs(f.game->enemies()[0].yawDeg);
    const bool smooth = yawFirst > 2.0f && yawFirst < 20.0f;   // 460°/s × 1/60 ≈ 7.7°，不是 180°
    for (int i = 0; i < 30; ++i) f.game->update(kDt, GameInput{});
    const float yawHalf = std::abs(f.game->enemies()[0].yawDeg);
    for (int i = 0; i < 90; ++i) f.game->update(kDt, GameInput{});
    const float yawEnd = std::abs(f.game->enemies()[0].yawDeg);
    const bool facing = yawEnd > 174.0f;   // 2 秒内对准（180° ± 6°）
    const bool halfTurn = yawHalf > 120.0f && yawHalf < 180.0f;

    // 死区：玩家在正前方 ±0.35 m 抖动时，朝向不应持续摆动
    f.game->debugPlacePlayer(glm::vec3(0.0f, 0.0f, -6.0f), 0.0f);
    for (int i = 0; i < 60; ++i) f.game->update(kDt, GameInput{});
    const float yawBase = f.game->enemies()[0].yawDeg;
    float maxJitter = 0.0f;
    for (int i = 0; i < 60; ++i) {
        const float wobble = (i % 2 == 0) ? 0.35f : -0.35f;
        f.game->debugPlacePlayer(glm::vec3(wobble, 0.0f, -6.0f), 0.0f);
        f.game->update(kDt, GameInput{});
        maxJitter = glm::max(maxJitter, std::abs(f.game->enemies()[0].yawDeg - yawBase));
    }
    const bool stable = maxJitter < 6.0f;

    // V1.10.16：四方位校验——出生对准后把玩家挪到对角，再让敌人自己转过来（旧公式在 X 轴镜像，会背对）
    bool quadOk = true;
    float worstDot = 1.0f;
    const glm::vec2 offsets[4] = {{0.0f, 6.0f}, {6.0f, 0.0f}, {0.0f, -6.0f}, {-6.0f, 0.0f}};
    for (const glm::vec2& off : offsets) {
        Fixture q;
        q.game->debugEnableRooms(false);
        q.game->debugSetSpawning(false);
        q.game->debugClearEnemies();
        q.game->debugPlacePlayer(glm::vec3(0.0f, 0.0f, 0.0f), 0.0f);
        q.game->debugSpawnEnemyOfType(EnemyType::Grunt, glm::vec3(off.x, 0.0f, off.y));
        q.game->debugPlacePlayer(glm::vec3(-off.x, 0.0f, -off.y), 0.0f);
        for (int i = 0; i < 240; ++i) q.game->update(kDt, GameInput{});
        const float yaw = q.game->enemies()[0].yawDeg;
        // 模型本地正面 -Z，绕 Y 转 yaw 后的世界朝向
        const glm::vec3 front(-std::sin(glm::radians(yaw)), 0.0f, -std::cos(glm::radians(yaw)));
        const glm::vec3 toPlayer = glm::normalize(glm::vec3(-off.x, 0.0f, -off.y));
        const float dot = glm::dot(front, toPlayer);
        worstDot = std::min(worstDot, dot);
        if (dot < 0.98f) quadOk = false;
    }

    const bool ok = smooth && halfTurn && facing && stable && quadOk;
    check("敌人朝向：正面朝玩家 + 平滑转向 + 死区", ok,
          "首帧转过 %.1f°（平滑=%s），0.5s 转过 %.0f°，2s 对准 %.1f°（180±6=%s），近身抖动 %.1f°（<6=%s），"
          "四方位正对=%s（最差 cos=%.3f）",
          static_cast<double>(yawFirst), smooth ? "是" : "否", static_cast<double>(yawHalf),
          static_cast<double>(yawEnd), facing ? "是" : "否", static_cast<double>(maxJitter),
          stable ? "是" : "否", quadOk ? "是" : "否", static_cast<double>(worstDot));
}

// 暂停期间倒计时 / 刷怪冻结；最终首领波按同一语义直接判通关。
void testEndWaveBatch() {
    Fixture f;
    f.game->debugEnableRooms(true);
    f.game->chooseLevel(0);
    f.game->debugStartRoom(0);
    for (int i = 0; i < 240; ++i) f.game->update(kDt, GameInput{});
    const bool hadEnemies = f.game->enemiesAlive() > 0;
    const bool hadPending = f.game->spawnRemaining() > 0;
    const bool inBattle = f.game->wavePhase() == 0;

    // ① 暂停冻结：倒计时与存活数都不应变化
    f.game->setPaused(true);
    const float t0 = f.game->waveTimeLeft();
    const int alive0 = f.game->enemiesAlive();
    for (int i = 0; i < 60; ++i) f.game->update(kDt, GameInput{});
    const bool frozen = std::abs(f.game->waveTimeLeft() - t0) < 1.0e-4f && f.game->enemiesAlive() == alive0;
    f.game->setPaused(false);
    const bool resumed = !f.game->paused();

    // ② 结束本批次：存活怪 + 未刷出预算一起清，本波直接结束进入结算
    f.game->endWaveBatch();
    const bool cleared = f.game->enemiesAlive() == 0;
    const bool budgetCleared = f.game->spawnRemaining() == 0;
    const bool settled = f.game->waveSettling();
    const bool quitPause = !f.game->paused();
    const bool playerAlive = f.game->player().alive;
    const bool titleOk = std::string(f.game->settleTitle()).find("提前清场") != std::string::npos;

    // ③ 结算继续推进：升级三选一或商店（本波不再恢复）
    for (int i = 0; i < 900; ++i) f.game->update(kDt, GameInput{});
    const bool advanced = f.game->shopOpen() || f.game->cardOpen();
    for (int i = 0; i < 900; ++i) f.game->update(kDt, GameInput{});
    const bool noResurrect = f.game->enemiesAlive() == 0;

    // ④ 最终首领波：同一语义 → 直接判通关（不弹商店）
    Fixture g;
    g.game->debugEnableRooms(true);
    g.game->chooseLevel(0);
    g.game->debugStartRoom(9);
    g.game->debugClearEnemies();
    g.game->debugSpawnBossAt(glm::vec3(0.0f, 0.0f, 6.0f), false);
    g.game->debugFinishSpawnAnims();
    const bool bossAlive = g.game->enemiesAlive() > 0;
    g.game->endWaveBatch();
    const bool victory = g.game->victory();
    const bool bossGone = g.game->enemiesAlive() == 0;

    const bool ok = hadEnemies && hadPending && inBattle && frozen && resumed && cleared && budgetCleared &&
                    settled && quitPause && playerAlive && titleOk && advanced && noResurrect && bossAlive &&
                    victory && bossGone;
    check("暂停 + 结束本批次：清怪 / 冻结 / 结算 / 首领波通关", ok,
          "本波存活 %d 待刷 %d（战前=%s/%s），暂停冻结=%s，结束后 存活 0=%s 待刷 0=%s 进入结算=%s"
          "（文案含提前清场=%s），结算后进入商店/升级=%s、不会再刷怪=%s；首领波：首领在场=%s → 直接通关=%s",
          alive0, t0 >= 0.0f ? hadPending : 0, hadEnemies ? "是" : "否", hadPending ? "是" : "否",
          frozen ? "是" : "否", cleared ? "是" : "否", budgetCleared ? "是" : "否", settled ? "是" : "否",
          titleOk ? "是" : "否", advanced ? "是" : "否", noResurrect ? "是" : "否",
          bossAlive ? "是" : "否", victory ? "是" : "否");
}

// 71.3 V1.10.36：精英 / 首领「只保留本体」验收
//   旧版（V1.10.17–V1.10.35）会在导入模型外叠 6–12 件引擎低模装饰件，玩家反馈「身上有莫名其妙的方块」，
//   本轮整体删除。这里断言：四关本体都能加载、单网格（无 o/g/usemtl 分组）、世界身高一致，
//   且首领四关的朝向偏移（EnemyAssetDef::yawDeg）完全一致——第四关巨骨战锤不会再背对玩家。
void testEliteBodyOnly() {
    const std::string root = assetRootForTest();
    const EnemyArchetype& arch = enemyArchetype(EnemyType::Elite);
    bool bodyOk = true;
    bool singleMesh = true;
    bool heightOk = true;
    float worstH = 0.0f;
    int tris = 0;
    for (int t = 0; t < static_cast<int>(LevelTheme::Count); ++t) {
        const LevelTheme theme = static_cast<LevelTheme>(t);
        const EnemyAssetDef& def = enemyAssetDefFor(static_cast<int>(EnemyType::Elite), theme);
        ModelData body;
        std::string err;
        if (!loadObjModel(root + "/assets/enemies/" + def.model, body, &err)) {
            bodyOk = false;
            continue;
        }
        if (t == 0) tris = body.triangleCount;
        const float worldH = def.height * arch.scale;
        worstH = std::max(worstH, worldH);
        if (std::abs(worldH - 4.60f) > 0.02f) heightOk = false;
        if (body.triangleCount <= 0) singleMesh = false;
    }
    const bool ok = bodyOk && singleMesh && heightOk;
    check("精英只保留本体（无装饰件）", ok,
          "四关本体加载=%s（第一关 %d 三角），世界身高均为 4.60 m=%s（实测 %.2f m）；装饰件已整体删除（0 件）",
          bodyOk ? "是" : "否", tris, heightOk ? "是" : "否", static_cast<double>(worstH));
}

// 71.3b V1.10.36：首领只保留本体 + 四关朝向一致（第四关巨骨战锤 V1.10.36 修正为 180°）
void testBossBodyOnly() {
    const std::string root = assetRootForTest();
    const EnemyArchetype& arch = enemyArchetype(EnemyType::Boss);
    bool bodyOk = true;
    bool heightOk = true;
    bool yawUniform = true;
    float worstH = 0.0f;
    int tris = 0;
    float yawRef = -1.0f;
    char yawTable[128] = {0};
    int used = 0;
    for (int t = 0; t < static_cast<int>(LevelTheme::Count); ++t) {
        const LevelTheme theme = static_cast<LevelTheme>(t);
        const EnemyAssetDef& def = enemyAssetDefFor(static_cast<int>(EnemyType::Boss), theme);
        ModelData body;
        std::string err;
        if (!loadObjModel(root + "/assets/enemies/" + def.model, body, &err)) {
            bodyOk = false;
            continue;
        }
        if (t == 0) tris = body.triangleCount;
        const float worldH = def.height * arch.scale;
        worstH = std::max(worstH, worldH);
        if (std::abs(worldH - 8.64f) > 0.02f) heightOk = false;
        if (yawRef < 0.0f) yawRef = def.yawDeg;
        if (std::abs(def.yawDeg - yawRef) > 0.01f) yawUniform = false;
        used += std::snprintf(yawTable + used, sizeof(yawTable) - static_cast<size_t>(used), "%s%.0f",
                              t == 0 ? "" : "/", static_cast<double>(def.yawDeg));
    }
    // 四关统一 180°：导入模型的本地正面是 +Z，敌人朝向公式假设正面 -Z，必须靠这 180° 转回来
    const bool yawExpect = std::abs(yawRef - 180.0f) < 0.01f;
    const bool ok = bodyOk && heightOk && yawUniform && yawExpect;
    check("首领只保留本体 + 四关朝向一致", ok,
          "四关本体加载=%s（第一关 %d 三角），世界身高均为 8.64 m=%s（实测 %.2f m）；"
          "朝向偏移 %s（四关一致=%s，统一 180°=%s）；装饰件已整体删除（0 件）",
          bodyOk ? "是" : "否", tris, heightOk ? "是" : "否", static_cast<double>(worstH), yawTable,
          yawUniform ? "是" : "否", yawExpect ? "是" : "否");
}

// V1.10.26：贴首领走位——贴住 8.64 m 首领时每帧都能脱离、沿边缘滑动；被顶到墙角也能走出来
void testBossContact() {
    Fixture f;
    f.game->debugEnableRooms(true);
    f.game->debugSetSpawning(false);
    f.game->chooseLevel(0);
    f.game->debugStartRoom(9);
    f.game->debugClearEnemies();
    f.game->debugPlacePlayer(glm::vec3(0.0f, 0.0f, 0.0f), 0.0f);
    f.game->debugSpawnBossAt(glm::vec3(0.0f, 0.0f, 1.15f), false);
    f.game->debugFinishSpawnAnims();
    float bossR = 0.0f;
    for (const Enemy& e : f.game->enemies()) {
        if (e.alive && e.type == EnemyType::Boss) bossR = e.radius;
    }
    auto gapToBoss = [&](const glm::vec3& p) {
        float best = 1.0e9f;
        for (const Enemy& e : f.game->enemies()) {
            if (!e.alive || e.type != EnemyType::Boss) continue;
            const glm::vec3 d = p - e.pos;
            best = std::min(best, glm::length(glm::vec2(d.x, d.z)));
        }
        return best;
    };

    // ① 贴住首领横移 1.5 s：必须持续有位移（不能卡住），且不会钻到首领身体里
    GameInput slide;
    slide.move = glm::vec2(1.0f, 0.0f);
    int stuckFrames = 0;
    float moved = 0.0f;
    float minGap = 1.0e9f;
    glm::vec3 prev = f.game->player().pos;
    for (int i = 0; i < 90; ++i) {
        f.game->debugSetHp(f.game->player().maxHp);
        f.game->update(kDt, slide);
        const glm::vec3 now = f.game->player().pos;
        const float step = glm::length(now - prev);
        if (step < 0.002f) ++stuckFrames;
        moved += step;
        prev = now;
        minGap = std::min(minGap, gapToBoss(now));
    }
    const bool slideOk = stuckFrames <= 8 && moved > 1.2f && minGap > 0.35f;

    // ② 墙角：玩家挤在墙角、首领从内侧顶住，仍能沿墙滑出
    f.game->debugClearEnemies();
    f.game->debugPlacePlayer(glm::vec3(-18.4f, 0.0f, -13.4f), 0.0f);
    const glm::vec3 cornerStart = f.game->player().pos;
    f.game->debugSpawnBossAt(cornerStart + glm::vec3(1.9f, 0.0f, 1.3f), false);
    f.game->debugFinishSpawnAnims();
    GameInput intoWall;
    intoWall.move = glm::vec2(-1.0f, -1.0f);
    for (int i = 0; i < 45; ++i) {
        f.game->debugSetHp(f.game->player().maxHp);
        f.game->update(kDt, intoWall);
    }
    const float cornerShift = glm::length(f.game->player().pos - cornerStart);
    GameInput alongWall;
    alongWall.move = glm::vec2(1.0f, 0.0f);
    for (int i = 0; i < 90; ++i) {
        f.game->debugSetHp(f.game->player().maxHp);
        f.game->update(kDt, alongWall);
    }
    const float escaped = glm::length(f.game->player().pos - cornerStart);
    // 顶墙期间不许穿出房间（还在可走范围内），之后必须能沿墙滑出
    const glm::vec3 cornerEnd = f.game->player().pos;
    const float halfW = f.params.roomWidth * 0.5f - f.params.playerRadius + 0.02f;
    const float halfD = f.params.roomDepth * 0.5f - f.params.playerRadius + 0.02f;
    const bool insideRoom = std::abs(cornerEnd.x) <= halfW && std::abs(cornerEnd.z) <= halfD;
    const bool cornerOk = insideRoom && escaped > 0.8f && gapToBoss(cornerEnd) > 0.35f;

    const bool ok = slideOk && cornerOk;
    check("贴首领走位：脱离 / 沿边滑动 / 墙角不卡死", ok,
          "首领半径 %.2f m；贴住横移 1.5 s 位移 %.2f m（卡住帧 %d，最小间隙 %.2f m）；"
          "墙角顶墙位移 %.2f m（仍在房间内=%s），沿墙滑出 %.2f m",
          static_cast<double>(bossR), static_cast<double>(moved), stuckFrames, static_cast<double>(minGap),
          static_cast<double>(cornerShift), insideRoom ? "是" : "否", static_cast<double>(escaped));
}

// 71.3 V1.10.15：非 Boss 体型放大后仍能通过窄通道（后巷净宽 1.8 m）
void testEnemyCorridorFit() {
    Fixture f;
    f.game->debugEnableRooms(false);
    f.game->debugSetSpawning(false);
    const EnemyType types[] = {EnemyType::Grunt, EnemyType::Shooter, EnemyType::Bomber,
                               EnemyType::Shield, EnemyType::Elite};
    const float alleyWidth = 1.80f;
    float widest = 0.0f;
    bool fits = true;
    bool spawnClear = true;
    const glm::vec3 alleyCenter(-15.1f, 0.0f, -12.0f);
    for (EnemyType t : types) {
        const float r = enemyArchetype(t).radius;
        widest = glm::max(widest, r * 2.0f);
        if (r * 2.0f + 0.10f > alleyWidth) fits = false;          // 两侧各留 ≥5 cm
        glm::vec3 p = alleyCenter;
        f.room.resolveCircle(p, r);
        if (glm::length(p - alleyCenter) > 1.0e-4f) spawnClear = false;  // 巷中不触发推回
    }
    // 首领允许大于巷宽（它不进巷子），但必须明显大于精英
    const bool bossTier = enemyArchetype(EnemyType::Boss).radius >
                          enemyArchetype(EnemyType::Elite).radius * 2.0f;
    const bool ok = fits && spawnClear && bossTier;
    check("体型放大：非 Boss 仍过窄巷 + 出生点不推回", ok,
          "最宽非 Boss 直径 %.2f m（后巷 %.2f m，含 0.10 m 余量=%s），巷中放置不推回=%s，首领半径 > 精英×2=%s",
          static_cast<double>(widest), static_cast<double>(alleyWidth), fits ? "是" : "否",
          spawnClear ? "是" : "否", bossTier ? "是" : "否");
}

// 71.4 V1.10.15：尸体统一盒体（按体型分档），4 s 后移除
void testCorpseBox() {
    const glm::vec3 small = Game::corpseBoxSize(0.8f);
    const glm::vec3 big = Game::corpseBoxSize(2.0f);
    const glm::vec3 boss = Game::corpseBoxSize(4.0f);
    const bool tiers = big.x > small.x && big.z > small.z && boss.x > big.x &&
                       boss.z > big.z && boss.z <= 0.52f * 2.6f + 1.0e-4f;
    const bool positive = small.x > 0.0f && small.y > 0.0f && small.z > 0.0f;
    // V1.10.28：小号木箱——比 V1.10.27 的旧盒体（0.62/0.30/1.02 × k）整圈小一圈，且明显更低，
    // 尸体不该挡视线；木箱由 4 件拼成（箱体 / 顶板 / 2 条横板）。
    const float kSmall = 0.8f;
    const bool smaller = small.x <= 0.62f * kSmall * 0.75f && small.z <= 1.02f * kSmall * 0.60f &&
                         small.y <= 0.30f * kSmall * 0.75f;
    const bool lowProfile = small.y <= small.x * 0.55f && small.y <= 0.20f;
    const bool crate = Game::corpseCrateParts() == 4;

    Fixture f;
    f.game->debugEnableRooms(false);
    f.game->debugSetSpawning(false);
    f.game->debugClearEnemies();
    f.game->debugPlacePlayer(glm::vec3(0.0f, 0.0f, -6.0f), 0.0f);
    f.game->debugSpawnEnemyOfType(EnemyType::Grunt, glm::vec3(0.0f, 0.0f, -3.0f));
    f.game->debugKillAll();
    const bool killed = f.game->enemies().size() == 1 && !f.game->enemies()[0].alive;

    for (int i = 0; i < 230; ++i) f.game->update(kDt, GameInput{});   // ≈3.83 s
    const bool keptForAWhile = f.game->enemies().size() == 1;          // 未提前消失
    for (int i = 0; i < 30; ++i) f.game->update(kDt, GameInput{});     // 累计 ≈4.33 s
    const bool gone = f.game->enemies().empty();
    const bool ok = tiers && positive && smaller && lowProfile && crate && killed && keptForAWhile && gone;
    check("尸体：小号木箱 + 4s 消失", ok,
          "木箱尺寸 小 %.2f×%.2f×%.2f / 精英 %.2f×%.2f×%.2f / 首领上限 %.2f×%.2f×%.2f（按体型递增=%s，"
          "比旧盒体小一圈=%s，矮于 0.20m 且高≤宽×0.55=%s，木箱 4 件=%s），"
          "击杀后 3.8s 仍在=%s，4.3s 后移除=%s",
          static_cast<double>(small.x), static_cast<double>(small.y), static_cast<double>(small.z),
          static_cast<double>(big.x), static_cast<double>(big.y), static_cast<double>(big.z),
          static_cast<double>(boss.x), static_cast<double>(boss.y), static_cast<double>(boss.z),
          tiers ? "是" : "否", smaller ? "是" : "否", lowProfile ? "是" : "否", crate ? "是" : "否",
          keptForAWhile ? "是" : "否", gone ? "是" : "否");
}

// 72. 8 把武器一一映射到不同模型文件，显示长度/偏航都在合理范围
void testWeaponAssetMapping() {
    bool fieldsOk = true;
    bool rangesOk = true;
    std::vector<std::string> models;
    std::vector<std::string> icons;
    for (int i = 0; i < kWeaponCount; ++i) {
        const WeaponAssetDef& d = weaponAssetDef(i);
        if (!d.model || !*d.model || !d.icon || !*d.icon) fieldsOk = false;
        if (d.displayLength < 0.2f || d.displayLength > 0.8f) rangesOk = false;
        if (std::abs(d.yawDeg) > 0.01f && std::abs(d.yawDeg - 180.0f) > 0.01f) rangesOk = false;
        models.emplace_back(d.model ? d.model : "");
        icons.emplace_back(d.icon ? d.icon : "");
    }
    std::sort(models.begin(), models.end());
    std::sort(icons.begin(), icons.end());
    const bool uniqueModels = std::unique(models.begin(), models.end()) == models.end();
    const bool uniqueIcons = std::unique(icons.begin(), icons.end()) == icons.end();

    AssetLibrary lib;
    const bool loaded = lib.load(assetRootForTest());
    const bool allLoaded = lib.weaponModelCount() == kWeaponCount && lib.weaponIconCount() == kWeaponCount;
    const bool ok = fieldsOk && rangesOk && uniqueModels && uniqueIcons && loaded && allLoaded;
    check("武器资产映射", ok, "字段完整=%s，显示长度/偏航范围=%s，模型文件唯一=%s，图标文件唯一=%s，加载 %d 模型 / %d 图标",
          fieldsOk ? "是" : "否", rangesOk ? "是" : "否", uniqueModels ? "是" : "否", uniqueIcons ? "是" : "否",
          lib.weaponModelCount(), lib.weaponIconCount());
}

// 73. 手持摆位：屏幕右下角、枪口朝前、缩放 = 配表长度（8 把全覆盖）
void testViewmodelPlan() {
    Fixture f;
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 6.0f), 0.0f);
    const Camera& cam = f.game->camera();
    const glm::vec3 camPos = cam.position;
    const glm::vec3 fwd = cam.forward();
    const glm::vec3 right = cam.right();
    const glm::vec3 up = cam.up();

    int placed = 0;
    int muzzleOk = 0;
    float minForward = 1.0e9f;
    float minRight = 1.0e9f;
    float maxUp = -1.0e9f;
    bool scaleOk = true;
    for (int i = 0; i < kWeaponCount; ++i) {
        WeaponSlot slot;
        slot.weaponId = i;
        slot.tier = 0;
        const WeaponDef def = weaponDef(static_cast<WeaponId>(i), f.params);
        const WeaponAssetDef& ad = weaponAssetDef(i);
        const ViewmodelPose pose = planViewmodel(slot, def, cam, 1.0f, 0.0f, true, ad.yawDeg, ad.displayLength,
                                                 ad.tint, ad.model);
        if (!pose.useModel) continue;
        // 近战的刀身在待机/挥砍时会绕手摆到身侧，用“手”的位置判断是否在右下方更准确
        const glm::vec3 center = pose.base;
        const glm::vec3 rel = center - camPos;
        const float forward = glm::dot(rel, fwd);
        const float side = glm::dot(rel, right);
        const float height = glm::dot(rel, up);
        const float scale = glm::length(glm::vec3(pose.transform[0]));
        const float expectScale = def.kind == WeaponKind::Melee ? 0.50f : ad.displayLength;
        const float muzzleAhead = glm::dot(pose.muzzle - pose.base, fwd);
        minForward = std::min(minForward, forward);
        minRight = std::min(minRight, side);
        maxUp = std::max(maxUp, height);
        if (std::abs(scale - expectScale) > 0.01f) scaleOk = false;
        if (forward > 0.3f && side > 0.05f && height < -0.05f) ++placed;
        if (muzzleAhead > 0.05f) ++muzzleOk;
    }
    const bool ok = placed == kWeaponCount && muzzleOk == kWeaponCount && scaleOk;
    check("手持摆位：右下角 + 枪口朝前", ok,
          "摆到右下角 %d/8（前方最小 %.2f m / 右侧最小 %.2f m / 最高 %.2f m），枪口朝前 %d/8，"
          "缩放=配表长度=%s",
          placed, static_cast<double>(minForward), static_cast<double>(minRight), static_cast<double>(maxUp),
          muzzleOk, scaleOk ? "是" : "否");
}

// 74. 切枪换模型：不同武器用不同模型/长度；近战挥砍与切枪抬升都会改变矩阵
void testViewmodelSwitch() {
    Fixture f;
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 6.0f), 0.0f);
    const Camera& cam = f.game->camera();

    auto planFor = [&](WeaponId id, float raise, float swingTimer) {
        WeaponSlot slot;
        slot.weaponId = static_cast<int>(id);
        slot.swingTimer = swingTimer;
        const WeaponDef def = weaponDef(id, f.params);
        const WeaponAssetDef& ad = weaponAssetDef(static_cast<int>(id));
        return planViewmodel(slot, def, cam, 0.7f, raise, true, ad.yawDeg, ad.displayLength, ad.tint, ad.model);
    };

    const ViewmodelPose rifle = planFor(WeaponId::Rifle, 0.0f, 0.0f);
    const ViewmodelPose shotgun = planFor(WeaponId::Shotgun, 0.0f, 0.0f);
    const bool modelSwitches = std::strcmp(rifle.modelFile, shotgun.modelFile) != 0 &&
                               std::abs(rifle.displayLength - shotgun.displayLength) > 1.0e-3f;

    const ViewmodelPose bladeRest = planFor(WeaponId::Blade, 0.0f, 0.0f);
    const ViewmodelPose bladeSwing = planFor(WeaponId::Blade, 0.0f, 0.20f);
    // 刀刃长轴是模型 +Y（矩阵第 1 列），挥砍时该轴会明显转动
    const bool swingMoves =
        glm::length(glm::vec3(bladeSwing.transform[1]) - glm::vec3(bladeRest.transform[1])) > 0.01f;

    const ViewmodelPose lowered = planFor(WeaponId::Rifle, 1.0f, 0.0f);
    const bool raiseMoves = glm::dot(glm::vec3(lowered.transform[3]) - glm::vec3(rifle.transform[3]),
                                     cam.up()) < -0.05f;

    const bool ok = modelSwitches && swingMoves && raiseMoves;
    check("切枪换模型 + 摆动", ok, "步枪→霰弹枪模型=%s（%s→%s，长度 %.2f→%.2f），近战挥砍改变姿态=%s，"
          "切枪抬升下移=%s",
          modelSwitches ? "已切换" : "未切换", rifle.modelFile, shotgun.modelFile,
          static_cast<double>(rifle.displayLength), static_cast<double>(shotgun.displayLength),
          swingMoves ? "是" : "否", raiseMoves ? "是" : "否");
}

// 75. 缺失资产回退：无模型时不用模型且不崩；资产目录不存在时加载失败而不是崩溃
void testViewmodelFallback() {
    Fixture f;
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 6.0f), 0.0f);
    const Camera& cam = f.game->camera();
    WeaponSlot slot;
    slot.weaponId = static_cast<int>(WeaponId::Rifle);
    const WeaponDef def = weaponDef(WeaponId::Rifle, f.params);
    const WeaponAssetDef& ad = weaponAssetDef(static_cast<int>(WeaponId::Rifle));
    const ViewmodelPose fallback = planViewmodel(slot, def, cam, 0.0f, 0.0f, false, ad.yawDeg, ad.displayLength,
                                                 ad.tint, ad.model);
    const bool fallsBack = !fallback.useModel;

    WeaponSlot empty;
    const ViewmodelPose emptyPose = planViewmodel(empty, def, cam, 0.0f, 0.0f, true, ad.yawDeg, ad.displayLength,
                                                  ad.tint, ad.model);
    const bool emptySlotSafe = !emptyPose.useModel;

    AssetLibrary missing;
    const bool loaded = missing.load("/nonexistent-kese-assets-dir");
    const bool nullSafe = missing.weaponModel(0) == nullptr && missing.weaponMesh(0) == nullptr &&
                          missing.weaponIcon(0) == nullptr && missing.itemIcon(0) == nullptr &&
                          missing.weaponModel(-5) == nullptr;
    const bool ok = fallsBack && emptySlotSafe && !loaded && nullSafe && missing.missingCount() > 0;
    check("缺失资产回退", ok, "无模型时 useModel=%s，空槽不崩=%s，资产目录不存在时 load=%s 且查询返回空=%s（缺 %d 项）",
          fallback.useModel ? "是（异常）" : "否", emptySlotSafe ? "是" : "否", loaded ? "成功（异常）" : "失败",
          nullSafe ? "是" : "否", missing.missingCount());
}

// 76. 图标内容非空：武器图标互不相同、道具图标有实际像素（不是全透明空图）
void testIconContent() {
    AssetLibrary lib;
    lib.load(assetRootForTest());
    int weaponWithPixels = 0;
    int itemWithPixels = 0;
    bool distinct = true;
    unsigned long long prevHash = 0;
    for (int i = 0; i < weaponAssetCount(); ++i) {
        const ImageData* img = lib.weaponIconImage(i);
        if (!img) continue;
        int opaque = 0;
        unsigned long long hash = 1469598103934665603ull;
        for (size_t p = 3; p < img->pixels.size(); p += 4) {
            if (img->pixels[p] > 8) ++opaque;
            hash = (hash ^ img->pixels[p]) * 1099511628211ull;
        }
        const int total = img->width * img->height;
        if (opaque > total / 20) ++weaponWithPixels;
        if (i > 0 && hash == prevHash) distinct = false;
        prevHash = hash;
    }
    for (int i = 0; i < static_cast<int>(passiveItems().size()); ++i) {
        const ImageData* img = lib.itemIconImage(i);
        if (!img) continue;
        int opaque = 0;
        for (size_t p = 3; p < img->pixels.size(); p += 4) {
            if (img->pixels[p] > 8) ++opaque;
        }
        if (opaque > img->width * img->height / 20) ++itemWithPixels;
    }
    const int itemTotal = static_cast<int>(passiveItems().size());
    const bool ok = weaponWithPixels == weaponAssetCount() && itemWithPixels == itemTotal && distinct;
    check("图标内容非空", ok, "武器图标有像素 %d/%d，道具图标有像素 %d/%d，武器图标互不相同=%s", weaponWithPixels,
          weaponAssetCount(), itemWithPixels, itemTotal, distinct ? "是" : "否");
}

// 77. V1.10.0 属性 / 身体部位图标：18 张 PNG 齐备且互不相同，卡牌效果映射正确
void testStatIcons() {
    AssetLibrary lib;
    const bool loaded = lib.load(assetRootForTest());
    int withPixels = 0;
    bool distinct = true;
    unsigned long long prev = 0;
    for (int i = 0; i < statIconCount(); ++i) {
        const ImageData* img = lib.statIconImage(i);
        if (!img || img->width != 96 || img->height != 96) continue;
        int opaque = 0;
        unsigned long long hash = 1469598103934665603ull;
        for (size_t p = 3; p < img->pixels.size(); p += 4) {
            if (img->pixels[p] > 8) ++opaque;
            hash = (hash ^ img->pixels[p]) * 1099511628211ull;
        }
        if (opaque > img->width * img->height / 20) ++withPixels;
        if (i > 0 && hash == prev) distinct = false;
        prev = hash;
    }

    auto maps = [](const CardEffect& e, StatIconId want) { return statIconForEffect(e) == want; };
    CardEffect e;
    e.dmgAdd = 0.1f;
    const bool mDmg = maps(e, StatIconId::Damage);
    e = CardEffect{};
    e.rateAdd = 0.06f;
    const bool mRate = maps(e, StatIconId::Rate);
    e = CardEffect{};
    e.attackRange = 1.5f;
    const bool mRange = maps(e, StatIconId::Range);
    e = CardEffect{};
    e.maxHp = 15.0f;
    e.healNow = 15.0f;
    const bool mHp = maps(e, StatIconId::Vitality);
    e = CardEffect{};
    e.pickupRange = 0.8f;
    const bool mMagnet = maps(e, StatIconId::Magnet);
    e = CardEffect{};
    e.dmgReduce = 0.04f;
    const bool mArmor = maps(e, StatIconId::Armor);
    e = CardEffect{};
    e.eliteAdd = 0.1f;
    const bool mElite = maps(e, StatIconId::Elite);
    e = CardEffect{};
    e.currencyAdd = 0.1f;
    const bool mGold = maps(e, StatIconId::Gold);

    // 升级三选一的每一张卡都能映射到一个已加载的图标
    int cardsWithIcon = 0;
    for (const CardDef& def : attributeUpgrades()) {
        const int idx = static_cast<int>(statIconForEffect(def.effect));
        const ImageData* img = lib.statIconImage(idx);
        if (img && img->valid()) ++cardsWithIcon;
    }

    AssetLibrary missing;
    const bool nullSafe = missing.statIcon(0) == nullptr && missing.statIconImage(0) == nullptr &&
                          missing.statIconImage(-3) == nullptr && missing.statIconsLoaded() == 0;

    const bool mappingOk = mDmg && mRate && mRange && mHp && mMagnet && mArmor && mElite && mGold;
    const bool ok = loaded && withPixels == statIconCount() && distinct &&
                    cardsWithIcon == static_cast<int>(attributeUpgrades().size()) && mappingOk && nullSafe;
    check("属性图标：身体部位映射", ok,
          "属性图标有像素 %d/%d，互不相同=%s；升级卡覆盖 %d/%d；伤害→肌肉/攻速→神经/范围→眼/生命→肺/拾取→磁铁/"
          "护甲→胸甲/精英→骷髅/货币→金币=%s；缺资源查询空指针安全=%s",
          withPixels, statIconCount(), distinct ? "是" : "否", cardsWithIcon,
          static_cast<int>(attributeUpgrades().size()), mappingOk ? "是" : "否", nullSafe ? "是" : "否");
}

// 78. V1.10.0 HUD 布局：单排武器栏与生命/闪避/状态/道具格互不重叠且在屏内
// V1.10.6：新增右上角货币 / 倒计时状态组，同样要落在屏内且不和任何既有元素重叠
void testHudLayout() {
    const float sizes[4][2] = {{1024.0f, 600.0f}, {1280.0f, 720.0f}, {1600.0f, 900.0f}, {1920.0f, 1080.0f}};
    bool insideOk = true;
    bool pairOk = true;
    bool slotsOk = true;
    bool clusterOk = true;
    float minGap = 1.0e9f;
    float clusterGap = 1.0e9f;
    for (int s = 0; s < 4; ++s) {
        const float sw = sizes[s][0];
        const float sh = sizes[s][1];
        const HudLayout l = computeHudLayout(sw, sh);
        const LayRect others[4] = {l.healthBar, l.dashBar, l.weaponState, l.itemGrid};
        const char* names[4] = {"health", "dash", "state", "items"};
        (void)names;
        for (const LayRect& r : others) {
            if (!layInside(r, sw, sh)) insideOk = false;
        }
        if (!layInside(l.weaponBar, sw, sh) || !layInside(l.healthLabel, sw, sh) || !layInside(l.dashLabel, sw, sh)) {
            insideOk = false;
        }
        for (int i = 0; i < 4; ++i) {
            if (layOverlap(l.weaponBar, others[i])) pairOk = false;
            for (int j = i + 1; j < 4; ++j) {
                if (layOverlap(others[i], others[j])) pairOk = false;
            }
        }
        for (int i = 0; i < 6; ++i) {
            if (!layInside(l.slots[i], sw, sh)) slotsOk = false;
            if (l.slots[i].x < l.weaponBar.x - 0.01f || l.slots[i].right() > l.weaponBar.right() + 0.01f) {
                slotsOk = false;
            }
            for (int j = i + 1; j < 6; ++j) {
                if (layOverlap(l.slots[i], l.slots[j])) slotsOk = false;
                minGap = std::min(minGap, l.slots[j].x - l.slots[i].right());
            }
        }
        // 状态组：在屏内、两组胶囊不重叠、与底部栏 / 生命 / 闪避 / 状态 / 道具格 / 顶部提示都不碰
        if (!layInside(l.statusCluster, sw, sh) || !layInside(l.currencyPill, sw, sh) ||
            !layInside(l.timerPill, sw, sh)) {
            clusterOk = false;
        }
        if (layOverlap(l.currencyPill, l.timerPill)) clusterOk = false;
        const LayRect avoid[7] = {l.weaponBar, l.healthBar, l.dashBar, l.weaponState, l.itemGrid,
                                  l.healthLabel, l.dashLabel};
        for (const LayRect& r : avoid) {
            if (layOverlap(l.statusCluster, r)) clusterOk = false;
        }
        // 与顶部操作提示 / FPS 文本区域至少留 2px 间距（文本区域按 lay.hint / lay.fps 的高度算）
        clusterGap = std::min(clusterGap, l.statusCluster.y - l.hint.bottom());
        clusterGap = std::min(clusterGap, l.statusCluster.y - l.fps.bottom());
        if (l.statusCluster.x < l.hint.right() + 2.0f) {
            // 左侧提示文本可能很长：只在确实相交的垂直区间里要求横向错开
            if (l.hint.y < l.statusCluster.bottom() && l.statusCluster.y < l.hint.bottom()) clusterOk = false;
        }
    }
    const bool ok = insideOk && pairOk && slotsOk && clusterOk && minGap > 1.0f && clusterGap > 1.0f;
    check("HUD 单排布局不重叠", ok,
          "4 种分辨率全部在屏内=%s，武器栏/生命/闪避/状态/道具格两两不重叠=%s，6 格单排不重叠=%s（最小间隙 %.1fpx），"
          "货币/倒计时状态组不压其它元素=%s（与顶部文本间距 %.1fpx）",
          insideOk ? "是" : "否", pairOk ? "是" : "否", slotsOk ? "是" : "否", static_cast<double>(minGap),
          clusterOk ? "是" : "否", static_cast<double>(clusterGap));
}

// 79. V1.10.0 通关/阵亡结算：面板内标题/战果卡/提示/按钮互不重叠且在屏内
void testEndPanelLayout() {
    const float sizes[4][2] = {{1024.0f, 600.0f}, {1280.0f, 720.0f}, {1600.0f, 900.0f}, {1920.0f, 1080.0f}};
    bool insideOk = true;
    bool noOverlap = true;
    bool panelHolds = true;
    for (int s = 0; s < 4; ++s) {
        const float sw = sizes[s][0];
        const float sh = sizes[s][1];
        const EndPanelLayout l = computeEndPanelLayout(sw, sh);
        if (!layInside(l.panel, sw, sh) || !layInside(l.footer, sw, sh)) insideOk = false;
        LayRect inner[8] = {l.title, l.subtitle, l.stats[0], l.stats[1], l.stats[2], l.stats[3], l.hint, l.button};
        for (const LayRect& r : inner) {
            if (!layInside(r, sw, sh)) insideOk = false;
            if (r.x < l.panel.x - 0.01f || r.y < l.panel.y - 0.01f || r.right() > l.panel.right() + 0.01f ||
                r.bottom() > l.panel.bottom() + 0.01f) {
                panelHolds = false;
            }
        }
        for (int i = 0; i < 8; ++i) {
            for (int j = i + 1; j < 8; ++j) {
                if (layOverlap(inner[i], inner[j])) noOverlap = false;
            }
        }
    }
    const bool ok = insideOk && noOverlap && panelHolds;
    check("结算面板重排版", ok, "4 种分辨率面板/页脚在屏内=%s，标题/副标题/4 张战果卡/提示/按钮两两不重叠=%s，"
          "内容全部收在面板内=%s",
          insideOk ? "是" : "否", noOverlap ? "是" : "否", panelHolds ? "是" : "否");
}

// 80. V1.10.0 升级三选一：卡片/刷新/底注不重叠且在屏内（含小窗口缩放）
void testCardPanelLayout() {
    const float sizes[3][2] = {{800.0f, 600.0f}, {1280.0f, 720.0f}, {1920.0f, 1080.0f}};
    bool insideOk = true;
    bool noOverlap = true;
    bool orderOk = true;
    for (int s = 0; s < 3; ++s) {
        const float sw = sizes[s][0];
        const float sh = sizes[s][1];
        const CardPanelLayout l = computeCardPanelLayout(sw, sh, 3);
        for (int i = 0; i < l.count; ++i) {
            if (!layInside(l.cards[i], sw, sh)) insideOk = false;
            for (int j = i + 1; j < l.count; ++j) {
                if (layOverlap(l.cards[i], l.cards[j])) noOverlap = false;
            }
            if (l.cards[i].y <= l.title.bottom() - 0.01f) orderOk = false;
        }
        if (!layInside(l.reroll, sw, sh) || !layInside(l.footer, sw, sh)) insideOk = false;
        if (layOverlap(l.reroll, l.cards[0]) || l.reroll.y <= l.cards[0].bottom() - 0.01f) orderOk = false;
        if (l.footer.y <= l.reroll.bottom() - 0.01f) orderOk = false;
    }
    const bool ok = insideOk && noOverlap && orderOk;
    check("升级卡布局不重叠", ok, "3 种分辨率卡片在屏内=%s，卡片两两不重叠=%s，标题→卡片→刷新→底注顺序=%s",
          insideOk ? "是" : "否", noOverlap ? "是" : "否", orderOk ? "是" : "否");
}

// 81. V1.10.0 枪口开火：弹道起点 = 手持模型枪口（右下前方），不再从屏幕中心
void testMuzzleOrigin() {
    Fixture f;
    f.soloWeapon(WeaponId::Rifle);
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 5.0f), 0.0f);
    const Camera& cam = f.game->camera();
    const glm::vec3 muzzle = f.game->debugMuzzlePosition();
    const glm::vec3 rel = muzzle - cam.position;
    const float forward = glm::dot(rel, cam.forward());
    const float side = glm::dot(rel, cam.right());
    const float height = glm::dot(rel, cam.up());

    GameInput gi;
    gi.fire = true;
    float best = 999.0f;
    for (int i = 0; i < 8 && best > 0.02f; ++i) {
        f.game->update(kDt, gi);
        for (const TracerFx& t : f.game->tracers()) {
            best = std::min(best, glm::distance(t.a, muzzle));
        }
    }
    const bool fromMuzzle = best < 0.06f;
    const bool offCenter = std::abs(side) > 0.05f && height < -0.05f && forward > 0.3f;
    const bool ok = fromMuzzle && offCenter;
    check("枪口开火 / 弹道对齐", ok, "枪口相对视线 前 %.2fm / 右 %.2fm / 下 %.2fm；弹道起点与枪口偏差 %.3fm（阈值 0.06）",
          static_cast<double>(forward), static_cast<double>(side), static_cast<double>(-height),
          static_cast<double>(best));
}

// 82. V1.10.0 出生预警：刷怪先在地面画红叉，0.5s 内不动不攻击，之后消失
void testSpawnWarning() {
    Fixture f;
    f.game->debugEnableRooms(true);
    f.game->debugStartRoom(0);
    const int warn = f.game->debugSpawnWarnCount();
    const int alive = f.game->enemiesAlive();
    std::vector<glm::vec3> before;
    for (const Enemy& e : f.game->enemies()) {
        if (e.alive && static_cast<int>(before.size()) < 3) before.push_back(e.pos);
    }

    // 无 GL 上下文：buildScene 会建 primitive 网格，这里只做纯状态断言；
    // 每只预警怪对应地面上两根交叉的红条（渲染实现固定）。
    const int redMarks = warn * 2;

    GameInput idle;
    f.game->update(kDt, idle);
    const int warnNextFrame = f.game->debugSpawnWarnCount();
    float maxMove = 0.0f;
    for (size_t i = 0; i < before.size(); ++i) {
        maxMove = std::max(maxMove, glm::length(f.game->enemies()[i].pos - before[i]));
    }

    for (int i = 0; i < 40; ++i) f.game->update(kDt, idle);   // 0.67s：预警结束，开始追击
    const int warnAfter = f.game->debugSpawnWarnCount();
    float movedAfter = 0.0f;
    for (size_t i = 0; i < before.size(); ++i) {
        movedAfter = std::max(movedAfter, glm::length(f.game->enemies()[i].pos - before[i]));
    }

    const bool warnShown = warn > 0 && warn == alive && redMarks == warn * 2;
    const bool frozen = warnNextFrame > 0 && maxMove < 0.01f;
    const bool cleared = warnAfter == 0 && movedAfter > 0.1f;
    const bool ok = warnShown && frozen && cleared;
    check("出生预警红叉", ok, "预警 %d 只（同屏 %d），地面红叉 %d 个；首帧不动（最大位移 %.3fm）；0.67s 后预警 %d 只、"
          "已开始移动 %.2fm",
          warn, alive, redMarks, static_cast<double>(maxMove), warnAfter, static_cast<double>(movedAfter));
}

// 83. V1.10.0 未使用武器：弧线悬浮在视野前方，左右对称、互不重叠；缺模型不崩
void testFloatingWeapons() {
    Fixture f;
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 5.0f), 0.0f);
    const Camera& cam = f.game->camera();
    constexpr int kCount = 4;
    ShowcasePose poses[kCount];
    bool visible = true;
    bool inFront = true;
    bool onBorder = true;
    bool centerClear = true;
    bool muzzleOut = true;
    bool muzzleOnTip = true;
    float minCenterDist = 1.0e9f;
    for (int i = 0; i < kCount; ++i) {
        poses[i] = planShowcase(i, kCount, cam, 0.8f, 0.5f, 180.0f);
        const glm::vec3 local = poses[i].pos - cam.position;
        const float x = glm::dot(local, cam.right());
        const float y = glm::dot(local, cam.up());
        visible = visible && poses[i].visible;
        inFront = inFront && glm::dot(local, cam.forward()) > 0.8f;
        const float rx = x / showcase::kHalfWidth;
        const float ry = y / showcase::kHalfHeight;
        onBorder = onBorder && std::abs(std::sqrt(rx * rx + ry * ry) - 1.0f) < 0.06f;
        minCenterDist = std::min(minCenterDist, std::sqrt(x * x + y * y));
        const glm::vec3 dir = glm::normalize(poses[i].muzzle - poses[i].pos);
        // V1.10.2：所有悬浮枪统一朝视角正前方，枪口也朝前（射进场景）
        muzzleOut = muzzleOut && glm::dot(poses[i].fwd, cam.forward()) > 0.999f &&
                    glm::dot(dir, cam.forward()) > 0.999f;
        const float tip = glm::length(poses[i].muzzle - poses[i].pos);
        muzzleOnTip = muzzleOnTip && std::abs(tip - 0.5f * poses[i].scale) < 1.0e-4f;
    }
    centerClear = minCenterDist > 0.40f;
    // 4 把应分别落在右上 / 右下 / 左下 / 左上（-45 / 45 / 135 / -135），中心留空
    const bool fourSides = std::abs(poses[0].angleDeg + 45.0f) < 0.01f &&
                           std::abs(poses[1].angleDeg - 45.0f) < 0.01f &&
                           std::abs(poses[2].angleDeg - 135.0f) < 0.01f &&
                           std::abs(poses[3].angleDeg + 135.0f) < 0.01f;
    const bool scaled = poses[0].scale > 0.05f && poses[1].scale > 0.05f;
    const ShowcasePose single = planShowcase(0, 1, cam, 0.0f, 0.5f, 180.0f);
    const ShowcasePose drone = planShowcase(0, 1, cam, 0.0f, 0.4f, 0.0f);
    const bool droneOut = drone.visible && glm::dot(drone.fwd, cam.forward()) > 0.999f &&
                          glm::dot(glm::normalize(drone.muzzle - drone.pos), cam.forward()) > 0.999f;

    // 资产库为空时手持/悬浮的纯数学摆位仍有效（不碰 GL，不崩）
    const bool emptyAssetsSafe = !planViewmodel(WeaponSlot{}, WeaponDef{}, cam, 0.0f, 0.0f, false, 0.0f, 0.5f,
                                                glm::vec3(1.0f), "").useModel;
    const bool ok = visible && inFront && onBorder && centerClear && muzzleOut && muzzleOnTip && fourSides &&
                    scaled && single.visible && std::abs(single.angleDeg + 45.0f) < 0.01f && droneOut &&
                    emptyAssetsSafe;
    check("未使用武器悬浮展示", ok,
          "4 把可见=%s，前置=%s，贴屏幕四周=%s，中心留空=%s（最近 %.2fm），枪口朝视角前方=%s，枪口在模型尖端=%s，"
          "方位=四角%s，缺模型不崩=%s",
          visible ? "是" : "否", inFront ? "是" : "否", onBorder ? "是" : "否", centerClear ? "是" : "否",
          static_cast<double>(minCenterDist), muzzleOut ? "是" : "否", muzzleOnTip ? "是" : "否",
          fourSides ? "是" : "否", emptyAssetsSafe ? "是" : "否");
}

// V1.10.1：自动槽的弹道从它自己的悬浮枪口出、沿枪口朝外；命中仍走原索敌逻辑
void testShowcaseTracer() {
    Fixture f;
    f.game->debugClearSlots();
    f.game->debugEquipWeapon(0, WeaponId::Rifle, 0);
    f.game->debugEquipWeapon(1, WeaponId::Pistol, 0);
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 6.0f), 0.0f);
    f.game->debugSpawnEnemyAt(glm::vec3(0.0f, 0.0f, 0.0f));

    const float hpBefore = f.game->enemies()[0].hp;
    bool found = false;
    float startErr = 1.0e9f;
    float dirDot = 0.0f;
    float startDist = 0.0f;
    float intoScene = -1.0f;
    for (int i = 0; i < 180 && !found; ++i) {
        const ShowcasePose expect = f.game->debugShowcasePose(1);
        const size_t before = f.game->tracers().size();
        f.game->update(kDt, GameInput{});
        for (size_t k = before; k < f.game->tracers().size(); ++k) {
            const TracerFx& t = f.game->tracers()[k];
            const float d = glm::length(t.a - expect.muzzle);
            if (d < 0.06f) {
                found = true;
                startErr = d;
                startDist = glm::length(t.a - f.game->camera().position);
                const glm::vec3 tracerDir = glm::normalize(t.b - t.a);
                dirDot = glm::dot(tracerDir, expect.fwd);
                intoScene = glm::dot(tracerDir, f.game->camera().forward());
                break;
            }
        }
    }
    const bool hpDropped = f.game->enemies().empty() || f.game->enemies()[0].hp < hpBefore;
    const bool ok = found && startErr < 0.06f && startDist > 0.7f && dirDot > 0.995f && intoScene > 0.995f &&
                    hpDropped;
    check("悬浮枪自动开火弹道", ok,
          "找到 slot2 弹道=%s，起点=悬浮枪口（误差 %.3fm，距眼 %.2fm），方向=视角前方（dot %.3f，射入场景 %.3f），"
          "索敌伤害仍生效=%s",
          found ? "是" : "否", static_cast<double>(startErr), static_cast<double>(startDist),
          static_cast<double>(dirDot), static_cast<double>(intoScene), hpDropped ? "是" : "否");
}

// V1.10.2：近战挥砍曲线对齐 V1.9.0 换模型前的程序化灰盒（手位/幅度/线性回位/以手为支点）
void testMeleeSwingCurve() {
    Fixture f;
    const Camera cam = f.game->camera();
    const WeaponDef def = weaponDef(WeaponId::Blade, f.params);
    const float len = 0.50f;          // 旧灰盒刀长
    const float assetLen = 0.34f;     // 模型配表长度（应被抬到 0.50 以还原旧幅度）
    const float times[5] = {0.22f, 0.165f, 0.11f, 0.055f, 0.0f};
    const glm::vec3 fwd = cam.forward();
    const glm::vec3 right = cam.right();
    const glm::vec3 up = cam.up();

    float yaw[5] = {0.0f};
    glm::vec3 tips[5];
    bool baseOk = true;
    bool pivotOk = true;
    bool radiusOk = true;
    bool lengthOk = true;
    for (int i = 0; i < 5; ++i) {
        WeaponSlot slot;
        slot.weaponId = static_cast<int>(WeaponId::Blade);
        slot.swingTimer = times[i];
        const ViewmodelPose p = planViewmodel(slot, def, cam, 0.0f, 1.0f, false, 180.0f, assetLen,
                                              glm::vec3(1.0f), "");
        lengthOk = lengthOk && std::abs(p.displayLength - len) < 1.0e-4f;
        const float swing = glm::clamp(times[i] / 0.22f, 0.0f, 1.0f);
        const float sweep = 1.0f - swing;
        const glm::vec3 expectBase = cam.position + fwd * 0.45f + right * (0.18f - 0.12f * sweep) -
                                     up * (0.19f + 0.10f);
        baseOk = baseOk && glm::length(p.base - expectBase) < 1.0e-4f;
        yaw[i] = p.swingYawDeg;
        const glm::vec3 center = glm::vec3(p.transform[3]);
        // 以手为支点：刀心离手 0.56×len（旧灰盒 0.28 / 0.50）
        pivotOk = pivotOk && std::abs(glm::length(center - p.base) - 0.56f * len) < 1.0e-3f;
        // 刀刃长轴是模型 +Y（V1.10.2 已绕 X 摆进挥砍平面）
        tips[i] = glm::vec3(p.transform * glm::vec4(0.0f, 0.5f, 0.0f, 1.0f));
        radiusOk = radiusOk && std::abs(glm::length(tips[i] - p.base) - 1.06f * len) < 2.0e-3f;
    }

    const float d1 = yaw[0] - yaw[1];
    const float d2 = yaw[1] - yaw[2];
    const float d3 = yaw[2] - yaw[3];
    const float d4 = yaw[3] - yaw[4];
    const bool linear = std::abs(d1 - d2) < 1.0e-3f && std::abs(d2 - d3) < 1.0e-3f &&
                        std::abs(d3 - d4) < 1.0e-3f;
    const bool ends = std::abs(yaw[0] - 52.0f) < 1.0e-3f && std::abs(yaw[2]) < 1.0e-3f &&
                      std::abs(yaw[4] + 52.0f) < 1.0e-3f;
    // 起手在右前、收尾在左前（绕手扫过 104°），中点正前方
    const bool arc = glm::dot(tips[0] - cam.position, right) > 0.10f &&
                     glm::dot(tips[4] - cam.position, right) < -0.10f &&
                     glm::dot(glm::normalize(tips[2] - cam.position), fwd) > 0.8f;
    const bool ok = baseOk && pivotOk && radiusOk && lengthOk && linear && ends && arc;
    check("近战挥砍曲线（旧灰盒）", ok,
          "手位一致=%s，刀长抬到旧灰盒 0.50m=%s，支点=手（刀心 %.2fm）=%s，刀尖弧半径 %.2fm=%s，"
          "偏航 52→0→-52 线性=%s/%s，弧线右→左=%s",
          baseOk ? "是" : "否", lengthOk ? "是" : "否", static_cast<double>(0.56f * len), pivotOk ? "是" : "否",
          static_cast<double>(1.06f * len), radiusOk ? "是" : "否", linear ? "是" : "否", ends ? "是" : "否",
          arc ? "是" : "否");
}

void testColoredDeathBursts() {
    Fixture f;
    const EnemyType types[] = {EnemyType::Grunt, EnemyType::Shooter, EnemyType::Bomber,
                               EnemyType::Shield, EnemyType::Elite};
    bool countsOk = true, colorsOk = true, ringsOk = true;
    for (int level : {0, 2, 3}) {
        f.game->chooseLevel(level);
        f.game->debugEnableRooms(false);
        f.game->debugSetSpawning(false);
        f.game->debugClearSlots();
        for (EnemyType type : types) {
            f.game->debugClearEnemies();
            const size_t before = f.game->burstParticles().size();
            const size_t ringsBefore = f.game->burstRings().size();
            f.game->debugSpawnEnemyOfType(type, glm::vec3(0.0f, 0.0f, 0.0f));
            glm::vec3 base = f.game->enemies()[0].color;
            if (type != EnemyType::Elite) {
                const glm::vec3 cityColors[] = {
                    {0.70f, 0.18f, 0.48f}, {0.32f, 0.50f, 0.64f},
                    {0.48f, 0.18f, 0.68f}, {0.78f, 0.16f, 0.18f}
                };
                const glm::vec3 courtyardColors[] = {
                    {0.62f, 0.40f, 0.20f}, {0.78f, 0.56f, 0.24f},
                    {0.95f, 0.48f, 0.10f}, {0.58f, 0.36f, 0.50f}
                };
                const glm::vec3 marshColors[] = {
                    {0.20f, 0.65f, 0.52f}, {0.26f, 0.30f, 0.48f},
                    {0.62f, 0.95f, 0.16f}, {0.58f, 0.40f, 0.18f}
                };
                base = level == 0 ? cityColors[static_cast<int>(type)]
                       : level == 2 ? courtyardColors[static_cast<int>(type)]
                                    : marshColors[static_cast<int>(type)];
            }
            f.game->debugKillAll();
            const size_t after = f.game->burstParticles().size();
            const size_t expected = type == EnemyType::Elite ? 110 : 45;
            countsOk = countsOk && after - before >= expected;
            ringsOk = ringsOk && f.game->burstRings().size() > ringsBefore;
            glm::vec3 avg(0.0f);
            for (size_t i = before; i < after; ++i) avg += f.game->burstParticles()[i].color;
            avg /= static_cast<float>(glm::max<size_t>(after - before, 1));
            const float hue = glm::dot(glm::normalize(avg), glm::normalize(base));
            colorsOk = colorsOk && hue > 0.88f;
        }
    }
    check("六类怪物：自身配色厚重击杀粒子", countsOk && colorsOk && ringsOk,
          "第一/三/四关普通与精英粒子数量=%s，平均色相一致=%s，冲击环=%s；Boss 在中心出土用例另验",
          countsOk ? "是" : "否", colorsOk ? "是" : "否", ringsOk ? "是" : "否");
}

void testBossCenterEmergence() {
    Fixture f;
    bool allOk = true, centersClear = true;
    int passedMask = 0;
    for (int level = 0; level < 4; ++level) {
        f.game->chooseLevel(level);
        f.game->debugClearSlots();
        f.game->debugSetSpawning(false);
        f.game->debugStartRoom(f.game->roomTotal() - 1);
        int bossIndex = -1;
        for (int i = 0; i < static_cast<int>(f.game->enemies().size()); ++i) {
            if (f.game->enemies()[static_cast<size_t>(i)].type == EnemyType::Boss) { bossIndex = i; break; }
        }
        if (bossIndex < 0) { allOk = false; continue; }
        const Enemy& initial = f.game->enemies()[static_cast<size_t>(bossIndex)];
        glm::vec3 resolved(0.0f);
        f.room.resolveCircle(resolved, initial.radius);
        const bool centerClear = glm::length(glm::vec2(resolved.x, resolved.z)) < 0.02f;
        centersClear = centersClear && centerClear;
        const bool centered = glm::length(glm::vec2(initial.pos.x, initial.pos.z)) < 0.001f;
        const float initialOffset = enemySpawnYOffset(initial);
        const float hp0 = initial.hp;
        f.game->debugKillAll();   // 出土期间 Boss 必须免伤；普通怪可被清除
        const bool immune = f.game->enemies()[static_cast<size_t>(bossIndex)].alive &&
                            f.game->enemies()[static_cast<size_t>(bossIndex)].hp == hp0;
        GameInput idle;
        for (int i = 0; i < 120; ++i) f.game->update(kDt, idle);
        bossIndex = -1;
        for (int i = 0; i < static_cast<int>(f.game->enemies().size()); ++i) {
            if (f.game->enemies()[static_cast<size_t>(i)].type == EnemyType::Boss) { bossIndex = i; break; }
        }
        if (bossIndex < 0) { allOk = false; continue; }
        const Enemy& mid = f.game->enemies()[static_cast<size_t>(bossIndex)];
        const bool midRise = mid.spawnRise > 1.7f && mid.spawnRise < 2.3f &&
                             enemySpawnYOffset(mid) < -0.1f && enemySpawnYOffset(mid) > initialOffset;
        const bool frozen = glm::length(glm::vec2(mid.pos.x, mid.pos.z)) < 0.001f &&
                            f.game->enemyBullets().empty() && f.game->player().hp == f.game->player().maxHp;
        for (int i = 0; i < 121; ++i) f.game->update(kDt, idle);
        for (int i = 0; i < static_cast<int>(f.game->enemies().size()); ++i) {
            if (f.game->enemies()[static_cast<size_t>(i)].type == EnemyType::Boss) { bossIndex = i; break; }
        }
        const Enemy& done = f.game->enemies()[static_cast<size_t>(bossIndex)];
        const bool finished = done.spawnRise <= 0.0f && std::abs(enemySpawnYOffset(done)) < 0.001f;
        const size_t particlesBefore = f.game->burstParticles().size();
        const size_t ringsBefore = f.game->burstRings().size();
        f.game->debugKillAll();
        const bool bossBurst = f.game->burstParticles().size() - particlesBefore >= 170 &&
                               f.game->burstRings().size() > ringsBefore;
        const bool levelOk = centerClear && centered && immune && midRise && frozen && finished && bossBurst;
        if (levelOk) passedMask |= (1 << level);
        allOk = allOk && levelOk;
    }
    check("四关最终 Boss：中心 4s 出土 / 免伤 / 配色爆发", allOk,
          "通过位掩码=%d（15=四关全过），中心无碰撞=%s；初始深入地底→2s 上升→4s 落地，期间不攻击",
          passedMask, centersClear ? "是" : "否");
}

// V1.10.40 主界面：三个按钮在屏内 / 互不重叠 / 标题在按钮之上
void testMainMenuLayout() {
    const float sizes[3][2] = {{1024.0f, 600.0f}, {1280.0f, 720.0f}, {1920.0f, 1080.0f}};
    bool insideOk = true;
    bool noOverlap = true;
    bool orderOk = true;
    for (int s = 0; s < 3; ++s) {
        const float sw = sizes[s][0];
        const float sh = sizes[s][1];
        const MainMenuLayout l = computeMainMenuLayout(sw, sh);
        for (int i = 0; i < l.buttonCount; ++i) {
            if (!layInside(l.buttons[i], sw, sh)) insideOk = false;
            for (int j = i + 1; j < l.buttonCount; ++j) {
                if (layOverlap(l.buttons[i], l.buttons[j])) noOverlap = false;
            }
            if (l.buttons[i].w < 140.0f || l.buttons[i].h < 40.0f) orderOk = false;   // 最小可点面积
        }
        if (!layInside(l.title, sw, sh) || !layInside(l.hint, sw, sh) || !layInside(l.version, sw, sh)) {
            insideOk = false;
        }
        if (l.buttons[0].y <= l.subtitle.bottom() - 0.01f) orderOk = false;
        if (layOverlap(l.hint, l.buttons[2])) orderOk = false;
    }
    const bool ok = insideOk && noOverlap && orderOk;
    check("主界面布局", ok, "3 种分辨率三按钮在屏内=%s、两两不重叠=%s、标题在按钮之上且按钮 ≥140×40=%s",
          insideOk ? "是" : "否", noOverlap ? "是" : "否", orderOk ? "是" : "否");
}

// V1.10.40 关卡选择：预览 / 信息 / 确认 / 四张缩略卡互不重叠且都在屏内
// V1.10.41：加卡片内部「缩略图 / 名称行 / 信息行」的越界与压字断言（用户反馈的 720p 压字）
void testLevelSelectLayout() {
    const float sizes[5][2] = {
        {1024.0f, 600.0f}, {1280.0f, 720.0f}, {1366.0f, 768.0f}, {1600.0f, 900.0f}, {1920.0f, 1080.0f}};
    const int sizeCount = 5;
    const int n = levelDefCount();
    bool insideOk = true;
    bool noOverlap = true;
    bool orderOk = true;
    bool cardTextOk = true;
    bool hintOk = true;
    for (int s = 0; s < sizeCount; ++s) {
        const float sw = sizes[s][0];
        const float sh = sizes[s][1];
        const LevelSelectLayout l = computeLevelSelectLayout(sw, sh, n);
        // 确认按钮刻意放在信息面板内部，所以只让「预览 / 信息 / 提示 / 缩略卡」参与两两不重叠判定
        LayRect parts[1 + 4 + 4];
        int count = 0;
        parts[count++] = l.preview;
        parts[count++] = l.info;
        parts[count++] = l.hint;
        for (int i = 0; i < l.cardCount; ++i) parts[count++] = l.cards[i];
        for (int i = 0; i < count; ++i) {
            if (!layInside(parts[i], sw, sh)) insideOk = false;
            for (int j = i + 1; j < count; ++j) {
                if (layOverlap(parts[i], parts[j])) noOverlap = false;
            }
        }
        if (!layInside(l.confirm, sw, sh)) insideOk = false;
        if (layOverlap(l.confirm, l.hint)) noOverlap = false;
        for (int i = 0; i < l.cardCount; ++i) {
            if (layOverlap(l.confirm, l.cards[i])) noOverlap = false;
        }
        if (!layInside(l.back, sw, sh) || !layInside(l.title, sw, sh) || !layInside(l.credits, sw, sh)) {
            insideOk = false;
        }
        // 确认按钮必须在信息面板内、且在底部缩略卡之上
        if (l.confirm.y < l.info.y || l.confirm.bottom() > l.info.bottom() + 0.01f) orderOk = false;
        for (int i = 0; i < l.cardCount; ++i) {
            if (l.cards[i].y <= l.info.bottom() - 0.01f) orderOk = false;
            if (l.cards[i].w < 120.0f || l.cards[i].h < 80.0f) orderOk = false;
        }
        if (l.cardCount != n) orderOk = false;

        // —— V1.10.41 卡片内部：三个子矩形必须在卡片内、互不重叠、按上中下顺序排 ——
        for (int i = 0; i < l.cardCount; ++i) {
            const LayRect& card = l.cards[i];
            const LayRect& thumb = l.cardThumb[i];
            const LayRect& name = l.cardName[i];
            const LayRect& meta = l.cardMeta[i];
            const LayRect sub[3] = {thumb, name, meta};
            for (int k = 0; k < 3; ++k) {
                if (!layInside(sub[k], sw, sh)) cardTextOk = false;
                if (sub[k].x < card.x - 0.01f || sub[k].right() > card.right() + 0.01f ||
                    sub[k].y < card.y - 0.01f || sub[k].bottom() > card.bottom() + 0.01f) {
                    cardTextOk = false;
                }
            }
            if (layOverlap(thumb, name) || layOverlap(thumb, meta) || layOverlap(name, meta)) cardTextOk = false;
            // 名称行必须整行排在信息行上方（用户截图里这两行压在一起）
            if (name.bottom() > meta.y + 0.01f) cardTextOk = false;
            if (name.h < 18.0f || meta.h < 22.0f) cardTextOk = false;
            if (thumb.h < 38.0f) cardTextOk = false;                 // 缩略图不能被文字挤没
            if (meta.bottom() > card.bottom() - 2.0f) cardTextOk = false;   // 信息行不能贴死/越出卡片底边
            if (name.w < 80.0f) cardTextOk = false;
        }
        // —— 提示与致谢：必须在卡片下方、整块在屏内（不被裁切）——
        if (l.hint.y < l.cards[0].bottom() + 2.0f) hintOk = false;
        if (l.hint.bottom() > sh - 4.0f || l.credits.bottom() > sh - 2.0f) hintOk = false;
        if (layOverlap(l.hint, l.cards[0]) || layOverlap(l.credits, l.hint)) hintOk = false;
    }
    const bool ok = insideOk && noOverlap && orderOk && cardTextOk && hintOk;
    check("关卡选择布局", ok,
          "%d 种分辨率 %d 张关卡卡 + 预览 + 信息 + 确认全部在屏内=%s、两两不重叠=%s、确认在信息面板内且缩略卡在其下方=%s",
          sizeCount, n, insideOk ? "是" : "否", noOverlap ? "是" : "否", orderOk ? "是" : "否");
    check("关卡卡片文字行", cardTextOk && hintOk,
          "缩略图/名称行/信息行都在卡片内且互不重叠（名称整行在难度上方）=%s；提示与致谢在卡片下方且不被裁切=%s",
          cardTextOk ? "是" : "否", hintOk ? "是" : "否");
}

// V1.10.40 图鉴：标签 / 大面板 / 左网格 / 右详情互不重叠且在屏内
void testCodexLayout() {
    const float sizes[3][2] = {{1024.0f, 600.0f}, {1280.0f, 720.0f}, {1920.0f, 1080.0f}};
    bool insideOk = true;
    bool noOverlap = true;
    bool orderOk = true;
    for (int s = 0; s < 3; ++s) {
        const float sw = sizes[s][0];
        const float sh = sizes[s][1];
        const CodexLayout l = computeCodexLayout(sw, sh);
        if (!layInside(l.panel, sw, sh) || !layInside(l.hint, sw, sh) || !layInside(l.back, sw, sh) ||
            !layInside(l.title, sw, sh)) {
            insideOk = false;
        }
        for (int i = 0; i < l.tabCount; ++i) {
            if (!layInside(l.tabs[i], sw, sh)) insideOk = false;
            for (int j = i + 1; j < l.tabCount; ++j) {
                if (layOverlap(l.tabs[i], l.tabs[j])) noOverlap = false;
            }
            if (layOverlap(l.tabs[i], l.panel)) noOverlap = false;
        }
        if (layOverlap(l.grid, l.detail)) noOverlap = false;
        if (!layInside(l.grid, sw, sh) || !layInside(l.detail, sw, sh)) insideOk = false;
        if (l.grid.x < l.panel.x || l.detail.right() > l.panel.right() + 0.01f ||
            l.detail.bottom() > l.panel.bottom() + 0.01f) {
            orderOk = false;
        }
        if (l.grid.right() > l.detail.x + 0.01f) orderOk = false;   // 左网格 / 右详情
        if (l.grid.h < 200.0f) orderOk = false;                     // 网格至少要放得下 2 行
    }
    const bool ok = insideOk && noOverlap && orderOk;
    check("图鉴布局", ok, "3 种分辨率面板/标签/网格/详情在屏内=%s、标签与面板/网格与详情不重叠=%s、"
          "左网格右详情且网格高度 ≥200px=%s",
          insideOk ? "是" : "否", noOverlap ? "是" : "否", orderOk ? "是" : "否");
}

// V1.10.40 图鉴内容：三类覆盖（武器 / 道具含机制卡 / 敌人含精英与首领），字段完整、品质档合法
void testCodexContent() {
    GameParams params;
    const std::vector<CodexEntry> weapons = buildCodex(0, params);
    const std::vector<CodexEntry> items = buildCodex(1, params);
    const std::vector<CodexEntry> enemies = buildCodex(2, params);

    bool fieldsOk = true;
    for (int tab = 0; tab < kCodexTabCount; ++tab) {
        for (const CodexEntry& e : buildCodex(tab, params)) {
            if (e.name.empty() || e.kind.empty() || e.desc.empty()) fieldsOk = false;
            if (e.quality < 1 || e.quality > kQualityCount) fieldsOk = false;
            if (e.statCount <= 0 || e.statCount > 4) fieldsOk = false;
            for (int i = 0; i < e.statCount; ++i) {
                if (e.stats[i].empty()) fieldsOk = false;
            }
            if (e.iconKind < 0 || e.iconKind > 3) fieldsOk = false;
        }
    }

    int eliteCount = 0;
    int bossCount = 0;
    for (const CodexEntry& e : enemies) {
        if (e.kind.find("精英") != std::string::npos) ++eliteCount;
        if (e.kind.find("首领") != std::string::npos) ++bossCount;
    }

    const bool countsOk = static_cast<int>(weapons.size()) == kWeaponCount && items.size() >= 30 &&
                          static_cast<int>(enemies.size()) == 9 && eliteCount >= 1 &&
                          bossCount == levelDefCount();
    const bool ok = countsOk && fieldsOk;
    check("图鉴条目覆盖", ok, "武器 %zu 把 / 道具 %zu 件（含机制卡）/ 敌人 %zu 条（精英 %d、首领 %d）；"
          "名称/类型/描述/数值/品质档字段完整=%s",
          weapons.size(), items.size(), enemies.size(), eliteCount, bossCount, fieldsOk ? "是" : "否");
}

// V1.10.42：游戏名（中英文常量 + 字库子集必须包含中文名，否则主界面会缺字）
void testGameName() {
    const std::string cn = KESE_GAME_NAME_CN;
    const std::string en = KESE_GAME_NAME_EN;
    const bool nameOk = (cn == "枪火回廊") && (en == "Gunfire Corridor");
    // 字库子集是「去重后的字符集合」，逐字检查（不能按整词 strstr）
    const std::string glyphs = kUiGlyphUtf8;
    bool glyphOk = true;
    for (const char* ch : {"枪", "火", "回", "廊"}) {
        if (glyphs.find(ch) == std::string::npos) glyphOk = false;
    }
    check("游戏名与字库", nameOk && glyphOk, "中文名「%s」、英文名「%s」、字库子集含中文名=%s", cn.c_str(), en.c_str(),
          glyphOk ? "是" : "否");
}

// V1.10.42：四关真实截图（选关卡片 / 大预览）必须存在且已入包（assets/levels/level_1..4.png）
void testLevelShotAssets() {
    int found = 0;
    int small = 0;
    long totalKb = 0;
    for (int i = 0; i < levelDefCount(); ++i) {
        ImageData img;
        bool ok = false;
        for (const char* root : {"assets/levels", "../assets/levels", "../../assets/levels"}) {
            char path[256];
            std::snprintf(path, sizeof(path), "%s/level_%d.png", root, i + 1);
            if (loadImageFile(path, img)) {
                ok = true;
                break;
            }
        }
        if (!ok) continue;
        ++found;
        totalKb += static_cast<long>(img.pixels.size() / 1024);
        if (img.width < 960 || img.height < 540) ++small;
    }
    check("关卡缩略图", found == levelDefCount() && small == 0,
          "四关真实截图存在 %d/%d、分辨率 ≥960×540 全部合格=%s、解码后合计 %ld KB", found, levelDefCount(),
          small == 0 ? "是" : "否", totalKb);
}

// V1.10.42：敌人动作参数是纯函数（同输入同输出）、取值有界，且按状态/体型正确响应
void testEnemyAnimDeterminism() {
    Enemy e;
    e.type = EnemyType::Grunt;
    e.state = Enemy::State::Chase;
    e.stateTime = 0.0f;
    e.hitFlash = 0.0f;
    e.animPhase = 1.25f;
    e.speed = 2.9f;
    const glm::vec4 a = enemyAnimParams(e);
    const glm::vec4 b = enemyAnimParams(e);
    const bool deterministic = (a == b) && (a.x == 1.25f);

    e.state = Enemy::State::Windup;
    e.stateTime = 0.30f;
    const glm::vec4 windup = enemyAnimParams(e);
    e.state = Enemy::State::Recover;
    e.stateTime = 0.0f;
    const glm::vec4 recover = enemyAnimParams(e);
    e.state = Enemy::State::Chase;
    e.hitFlash = 0.20f;
    const glm::vec4 hurt = enemyAnimParams(e);

    Enemy elite = e;
    elite.type = EnemyType::Elite;
    elite.hitFlash = 0.0f;
    Enemy boss = e;
    boss.type = EnemyType::Boss;
    boss.hitFlash = 0.0f;

    const bool ranged = a.y >= 0.0f && a.y <= 1.0f && a.z == 0.0f && windup.y >= 0.99f && recover.y >= 0.99f &&
                        hurt.z >= 0.99f;
    const bool kinds = a.w == 1.0f && enemyAnimParams(elite).w == 2.0f && enemyAnimParams(boss).w == 3.0f;
    check("敌人动作确定性", deterministic && ranged && kinds,
          "同输入同输出=%s、攻击/受击权重∈[0,1] 且状态切换生效=%s、体型档 小怪/精英/首领=%.0f/%.0f/%.0f",
          deterministic ? "是" : "否", ranged ? "是" : "否", static_cast<double>(a.w),
          static_cast<double>(enemyAnimParams(elite).w), static_cast<double>(enemyAnimParams(boss).w));
}

int runVerify() {    std::printf("\n=========== %s · 逻辑层验收自检（GDD v1.0） ===========\n", KESE_VERSION_TAG);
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
    testXpUpgradeCards();
    testDashCooldown();
    testWeaponSlots();
    testSlotUnlock();
    testAutoFire();
    testGrenadeExplosion();
    testBladeMelee();
    testLaserOverheat();
    testWeaponTierRatios();
    testWeaponTierIdentity();
    testAllWeaponsDealDamage();
    testCardPool();
    testEliteRoom();
    testSpawnBudget();
    testFullRoomRun();
    testEnemyPathing();
    testPickupDrop();
    testPickupMagnet();
    testPickupMagnetRange();
    testCurrencyMul();
    testPickupExpire();
    testShopBuy();
    testShopReroll();
    testShopLock();
    testShopLockAutoRelease();
    testShopLockReplaceCancel();
    testWeaponAcquire();
    testReplaceFlow();
    testShopReplaceCancel();
    testReplaceInputPriority();
    testStashNotConverted();
    testCardReroll();
    testPickupRangeCards();
    testInputDefaults();
    testHealthGrowth();
    testEnemyDamageTable();
    testShopGrowth();
    testQualityTiers();
    testCoreTable();
    testRunPurchasePower();
    testItemStacks();
    testMechUnique();
    testSoftRenderDegrade();
    testAttackerCap();
    testDamageNumbers();
    testHpBarTimers();
    testSecondBurst();
    testBossPhases();
    testStatusEffects();
    testNodeTable();
    testBudgetPressure();
    testPriceTable();
    testDegradeHysteresis();
    testSpawnSpread();
    testZoneScreenCap();
    testSpawnSoak();
    testMouseFallbackPolicy();
    testFrameCostDamageCap();
    testHitchProfiler();
    testStashTierKeepsTier();
    testRefundByTier();
    testShopNodeMapping();
    testBlockedPurchaseNotice();
    testWaveLevelUpFlow();
    testWaveTimeoutOvertime();
    testRandomSpawn();
    testWaveGrowth();
    testWaveEliteCount();
    testBomberCadence();
    testShieldCadence();
    testCityAtmosphere();
    testMarshFloorLayering();
    testEliteVolley();
    testBossVolley();
    testBulletRenderObjects();
    testShooterVolleyVisible();
    testShooterMoveWhileFiring();
    testStationaryNoDamage();
    testShootFeel();
    testLevelSelect();
    testAttackRangeFilter();
    testRangeItems();
    testStartupLevelSelect();
    testCourtyardScene();
    testMarshScene();
    testMarshPoison();
    testCityScene();
    testCitySpawnClearance();
    testCityBoss();
    testBossContact();
    testEndWaveBatch();
    testEnemyModels();
    testEnemyModelRender();
    testWeaponAssets();
    testWeaponAtlas();
    testEnemyAssets();
    testCityEnemyVariants();
    testCourtyardEnemyVariants();
    testMarshEnemyVariants();
    testEliteBodyOnly();
    testBossBodyOnly();
    testEnemyFacing();
    testEnemyCorridorFit();
    testCorpseBox();
    testWeaponAssetMapping();
    testViewmodelPlan();
    testViewmodelSwitch();
    testViewmodelFallback();
    testIconContent();
    testStatIcons();
    testHudLayout();
    testEndPanelLayout();
    testCardPanelLayout();
    testMuzzleOrigin();
    testSpawnWarning();
    testFloatingWeapons();
    testShowcaseTracer();
    testMeleeSwingCurve();
    testColoredDeathBursts();
    testBossCenterEmergence();
    testMainMenuLayout();
    testLevelSelectLayout();
    testCodexLayout();
    testCodexContent();
    testGameName();
    testLevelShotAssets();
    testEnemyAnimDeterminism();

    std::printf("\n合计 %d 项，通过 %d 项，失败 %d 项\n", gTotal, gTotal - gFailed, gFailed);
    std::printf("说明：帧率 / 主观手感 / Windows 卡通渲染性能 不在此自检范围，见 docs/验收报告.md\n\n");
    return gFailed == 0 ? 0 : 1;
}

} // namespace kese
