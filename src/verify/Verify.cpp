#include "verify/Verify.h"
#include "core/Log.h"
#include "core/Params.h"
#include "game/Game.h"
#include "game/Room.h"
#include "game/Run.h"
#include "game/Weapon.h"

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

// 1. TTK：基础武器击杀一个假人应在 1.2–1.6 秒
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
    check("TTK（击杀一个假人）", killed && ttk >= 1.2f && ttk <= 1.6f,
          "TTK=%.2fs（要求 1.2–1.6s），总耗时 %.2fs，命中 %d 发", ttk, time, f.game->stats().hits);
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
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 5.0f), 0.0f);
    f.game->debugSpawnEnemyOfType(EnemyType::Grunt, glm::vec3(0.0f, 0.0f, -1.0f));

    const float xpBefore = f.game->xp();
    f.game->debugKillAll();
    const int dropped = f.game->pickupsAlive();
    const float xpBeforePickup = f.game->xp();
    const int currencyBefore = f.game->currency();
    f.game->debugCollectPickups();
    const float xpAfter = f.game->xp();
    const int currencyAfter = f.game->currency();
    const bool xpGained = xpAfter > xpBefore && dropped == 1 && xpBeforePickup == xpBefore &&
                          currencyAfter > currencyBefore;

    f.game->debugAddXp(f.game->xpNeed());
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
    f.game->chooseCard(0);
    const bool closed = !f.game->cardOpen() && f.game->cardsTaken() == 1;
    const bool applied = f.game->mods().dmgAdd != modsBefore.dmgAdd ||
                         f.game->mods().critAdd != modsBefore.critAdd ||
                         f.game->mods().rateAdd != modsBefore.rateAdd ||
                         f.game->weapons().equipped != equippedBefore ||
                         f.game->weapons().slots[0].tier != 1 ||
                         f.game->mods().areaAdd != modsBefore.areaAdd ||
                         f.game->mods().eliteAdd != modsBefore.eliteAdd ||
                         f.game->mods().xpAdd != modsBefore.xpAdd ||
                         f.game->mods().pickupRangeAdd != modsBefore.pickupRangeAdd ||
                         f.game->player().maxHp != modsMaxHpBefore;

    const bool ok = xpGained && opened && cardCount == 3 && levelAfter == 2 && paused && closed && applied;
    check("掉落→拾取→升级→三选一", ok,
          "掉落 %d 个，拾取后经验 %.0f→%.0f、货币 %d→%d，需求 %.0f，弹卡 %d 张，暂停=%s，生效=%s", dropped,
          xpBefore, xpAfter, currencyBefore, currencyAfter, f.game->xpNeed(), cardCount, paused ? "是" : "否",
          applied ? "是" : "否");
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
    const bool autoFilled = bought && !f.game->replaceOpen() &&
                            f.game->weapons().slots[2].weaponId == incoming;

    const bool ok = six && starters && empty == 4 && levelFree && autoFilled;
    check("6 槽开局全开 / 起手 2 把 / 空槽直接装", ok,
          "槽位 %d/6=%s，起手 rifle+pistol=%s，空槽 %d 个，LV1/4/7/13 都是 6 槽=%s，空槽购买直接装填=%s",
          f.game->unlockedSlots(), six ? "是" : "否", starters ? "是" : "否", empty, levelFree ? "是" : "否",
          autoFilled ? "是" : "否");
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

// 18. 8 把武器：文档基准 DPS 与周期均值不失控
void testWeaponBalance() {
    GameParams p;
    const float expectBase[kWeaponCount] = {22.0f, 16.0f, 34.0f, 34.0f, 26.0f, 22.0f, 30.0f, 14.0f};
    float burst[kWeaponCount] = {0.0f};
    float sustained[kWeaponCount] = {0.0f};
    float minBurst = 1.0e9f;
    float maxBurst = 0.0f;
    float minSustained = 1.0e9f;
    float maxSustained = 0.0f;
    bool baseOk = true;
    for (int i = 0; i < kWeaponCount; ++i) {
        const WeaponDef d = weaponDef(static_cast<WeaponId>(i), p);
        if (std::abs(d.baseDps - expectBase[i]) > 0.01f) baseOk = false;
        burst[i] = d.burstDps();
        sustained[i] = d.sustainedDps();
        minBurst = std::min(minBurst, burst[i]);
        maxBurst = std::max(maxBurst, burst[i]);
        minSustained = std::min(minSustained, sustained[i]);
        maxSustained = std::max(maxSustained, sustained[i]);
    }
    const float burstRatio = maxBurst / std::max(minBurst, 0.01f);
    const float sustainedRatio = maxSustained / std::max(minSustained, 0.01f);
    const bool ok = baseOk && burstRatio <= 2.6f && sustainedRatio <= 2.6f;
    check("8 武器 DPS 平衡", ok,
          "基准 %d/%d/%d/%d/%d/%d/%d/%d（要求与 GDD 一致）· 爆发极差 %.2fx · 周期均值极差 %.2fx（要求 ≤2.6x）",
          static_cast<int>(expectBase[0]), static_cast<int>(expectBase[1]), static_cast<int>(expectBase[2]),
          static_cast<int>(expectBase[3]), static_cast<int>(expectBase[4]), static_cast<int>(expectBase[5]),
          static_cast<int>(expectBase[6]), static_cast<int>(expectBase[7]), burstRatio, sustainedRatio);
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

// 20. 卡池（GDD v0.8 §1.3 / §4.5）：3 张不重复、每层保底 1 张武器卡、T3 满阶不再出
void testCardPool() {
    bool zoneGuarantee = true;
    bool sizeOk = true;
    bool distinct = true;
    for (int i = 0; i < 20; ++i) {
        Fixture g;   // 每层首抽：mZoneWeaponOffered = false
        const std::vector<CardChoice> cards = g.game->debugRollCardsNow();
        if (cards.size() != 3) sizeOk = false;
        bool hasWeapon = false;
        for (size_t a = 0; a < cards.size(); ++a) {
            if (cards[a].kind == CardKind::Weapon) hasWeapon = true;
            for (size_t b = a + 1; b < cards.size(); ++b) {
                if (cards[a].name == cards[b].name) distinct = false;
            }
        }
        if (!hasWeapon) zoneGuarantee = false;
    }

    // T3 封顶：把步枪升到 T3，卡池里不再出现步枪卡
    Fixture f;
    f.game->debugEquipWeapon(0, WeaponId::Rifle, 2);
    bool rifleCardSeen = false;
    for (int i = 0; i < 60; ++i) {
        for (const CardChoice& c : f.game->debugRollCardsNow()) {
            if (c.kind == CardKind::Weapon && c.weaponId == static_cast<int>(WeaponId::Rifle)) rifleCardSeen = true;
        }
    }

    const bool ok = sizeOk && distinct && zoneGuarantee && !rifleCardSeen;
    check("卡池：3 张 / 每层武器保底 / T3 封顶", ok, "三张齐全=%s，不重复=%s，每层首次抽卡必含武器=%s，T3 步枪不再出现=%s",
          sizeOk ? "是" : "否", distinct ? "是" : "否", zoneGuarantee ? "是" : "否", rifleCardSeen ? "否" : "是");
}

// 21. 精英房两波：第一波清完 1.5s 后出精英
void testEliteTwoWaves() {
    Fixture f;
    f.game->debugEnableRooms(true);
    f.game->debugStartRoom(5);   // 样品仓库（精英房）
    const int waveA = f.game->enemiesAlive();
    const bool waveAHasElite = std::any_of(f.game->enemies().begin(), f.game->enemies().end(),
                                           [](const Enemy& e) { return e.type == EnemyType::Elite; });

    f.game->debugKillAll();
    if (f.game->cardOpen()) f.game->chooseCard(0);
    f.game->update(kDt, GameInput{});   // 让状态机推进一帧，进入 1.5s 缓冲
    const bool gapStarted = f.game->waveGap() > 0.0f;

    bool sawElite = false;
    for (int i = 0; i < 150; ++i) {
        f.game->update(kDt, GameInput{});
        if (f.game->cardOpen()) f.game->chooseCard(0);
        for (const Enemy& e : f.game->enemies()) {
            if (e.alive && e.type == EnemyType::Elite) sawElite = true;
        }
    }

    const bool ok = waveA > 0 && !waveAHasElite && gapStarted && f.game->waveIndex() == 1 && sawElite;
    check("精英房两波", ok, "第一波 %d 只（无精英=%s），清完后缓冲 %.1fs，第二波出精英=%s", waveA,
          waveAHasElite ? "否" : "是", gapStarted ? 1.5f : 0.0f, sawElite ? "是" : "否");
}

// 22. 单房最短时长：清太快补刷增援（最多 2 次），增援经验 60%
void testReinforce() {
    Fixture f;
    f.game->debugEnableRooms(true);
    f.game->debugStartRoom(0);   // 装卸区 minTime 30s
    const int initial = f.game->enemiesAlive();

    int guard = 0;
    while (f.game->reinforceCount() < 1 && guard++ < 200) {
        f.game->debugAutoResolve();
        f.game->debugKillAll();
        f.game->debugCollectPickups();
        f.game->update(kDt, GameInput{});
    }
    const int afterFirst = f.game->enemiesAlive();
    const int reinforceFirst = f.game->reinforceCount();

    guard = 0;
    while (f.game->roomIndex() == 0 && guard++ < 400) {
        f.game->debugAutoResolve();
        f.game->debugKillAll();
        f.game->debugCollectPickups();
        f.game->update(kDt, GameInput{});
    }
    const bool advanced = f.game->roomIndex() == 1;

    // 增援经验 60%：普通突袭体 24 → 增援 14.4
    Fixture g;
    g.clearAndPlace(glm::vec3(0.0f, 0.0f, 5.0f), 0.0f);
    g.game->debugSpawnEnemyOfType(EnemyType::Grunt, glm::vec3(0.0f, 0.0f, -1.0f), false);
    g.game->debugSpawnEnemyOfType(EnemyType::Grunt, glm::vec3(1.5f, 0.0f, -1.0f), true);
    g.game->debugKillAll();
    g.game->debugCollectPickups();
    const float xp = g.game->xp();
    const bool xpOk = std::abs(xp - 25.6f) < 0.2f;   // 16 + 16×0.6

    const bool ok = initial >= 4 && reinforceFirst == 1 && afterFirst >= 1 && advanced && xpOk &&
                    f.game->reinforceCount() <= 2;
    check("最短时长 → 增援", ok, "首波 %d 只，清完补刷 %d 只（第 %d 次），推进到节点 %d，普通+增援核心经验 %.1f（要求 25.6）",
          initial, afterFirst, reinforceFirst, f.game->roomIndex() + 1, xp);
}

// 23. 19 个节点状态机：一路清到首领并通关
void testFullRoomRun() {
    Fixture f;
    f.game->debugEnableRooms(true);
    f.game->reset();
    int guard = 0;
    int roomsVisited = 0;
    while (!f.game->victory() && !f.game->runOver() && guard++ < 6000) {
        f.game->debugAutoResolve();
        roomsVisited = std::max(roomsVisited, f.game->roomIndex() + 1);
        f.game->debugKillAll();
        f.game->debugCollectPickups();
        f.game->update(kDt, GameInput{});
    }
    const bool ok = f.game->victory() && f.game->roomIndex() == f.game->roomTotal() - 1 &&
                    f.game->level() > 1 && f.game->cardsTaken() > 0;
    check("19 节点全流程 / 首领通关", ok, "到达节点 %d/%d，LV %d，强化 %d 次，通关=%s", f.game->roomIndex() + 1,
          f.game->roomTotal(), f.game->level(), f.game->cardsTaken(), f.game->victory() ? "是" : "否");
}

// 25. 击杀掉落：1 个拾取物，经验/货币按公式折算，未拾取前经验不涨
void testPickupDrop() {
    Fixture f;
    f.clearAndPlace(glm::vec3(0.0f, 0.0f, 5.0f), 0.0f);
    f.game->debugSpawnEnemyOfType(EnemyType::Grunt, glm::vec3(0.0f, 0.0f, -1.0f));
    f.game->debugKillAll();

    const auto& pickups = f.game->pickups();
    const bool one = pickups.size() == 1;
    const float xp = one ? pickups[0].xp : 0.0f;
    const float gold = one ? pickups[0].gold : 0.0f;
    const bool notYet = f.game->xp() <= 0.01f && f.game->currency() == economyTuning().startGold;
    const bool near = one && glm::distance(glm::vec2(pickups[0].pos.x, pickups[0].pos.z),
                                           glm::vec2(0.0f, -1.0f)) < 1.2f;

    const bool ok = one && std::abs(xp - 16.0f) < 0.01f && std::abs(gold - 2.4f) < 0.01f && notYet && near;
    check("击杀掉落经验/货币", ok, "掉落 %d 个，经验 %.0f，货币 %.1f（GDD v0.8：16/2.4），拾取前经验 %.0f，落点在 1.2m 内=%s",
          static_cast<int>(pickups.size()), xp, static_cast<double>(gold), f.game->xp(), near ? "是" : "否");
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

// 27d. 升级三选一刷新：4/6 递增、每次升级最多 2 次、每次升级重置、货币不足拒绝
void testCardReroll() {
    Fixture f;
    f.game->debugAddCurrency(200);
    f.game->debugAddXp(f.game->xpNeed());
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

    // 选一张 → 本批结束；再升一级 → 刷新次数与价格重置
    f.game->chooseCard(0);
    const bool closed = !f.game->cardOpen();
    f.game->debugAddXp(f.game->xpNeed());
    const bool reopened = f.game->cardOpen();
    const int priceReset = f.game->cardRerollPrice();
    const int rerollsReset = f.game->cardRerolls();

    // 货币不足（2 < 3）→ 拒绝且不扣钱
    f.game->debugAddCurrency(-f.game->currency() + 2);
    const int poorBefore = f.game->currency();
    const bool denied = !f.game->rerollCards();
    const bool notDebited = f.game->currency() == poorBefore;

    const bool ok = opened && price0 == 3 && rerolls0 == 0 && r1 && p1 == 5 && c1 == currency0 - 3 && r2 && p2 == 8 &&
                    c2 == currency0 - 8 && threeCards && rerollsNow == 2 && limited && closed && reopened &&
                    priceReset == 3 && rerollsReset == 0 && denied && notDebited;
    check("升级刷新 3/5 上限 2 次与重置", ok,
          "价格 %d→%d→%d（GDD v0.8：3/5/8/12/18/26），共扣 %d，3 张=%s，第 3 次被上限拦住=%s，新升级重置=%s，不足 2<3 拒绝=%s",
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

// 27e. 默认输入与数值表：指针默认锁定、开局 20 货币、2.4/核心、刷新价 6 起
void testInputDefaults() {
    GameParams p;
    const EconomyTuning& t = economyTuning();
    const int expect[6] = {3, 5, 8, 12, 18, 26};
    bool prices = true;
    for (int i = 0; i < 6; ++i) prices = prices && t.cardRerollPrices[i] == expect[i] && cardRerollPriceFor(i) == expect[i];
    const int shopExpect[6] = {6, 10, 15, 22, 32, 46};
    bool shopPrices = true;
    for (int i = 0; i < 6; ++i) shopPrices = shopPrices && rerollPriceFor(i) == shopExpect[i];
    const bool ok = !p.vncMouseMode && std::abs(p.playerMaxHp - 120.0f) < 0.01f && t.magnetRadius >= 6.0f &&
                    t.magnetRadius <= 8.0f && std::abs(t.collectRadius - 1.8f) < 0.01f &&
                    std::abs(t.lifetime - 45.0f) < 0.01f && prices && shopPrices && t.startGold == 20 &&
                    std::abs(t.currencyPerCore - 2.4f) < 0.01f && t.cardRerollMaxPerLevel == 2 &&
                    std::abs(t.attractSpeed - 14.0f) < 0.01f && t.cardRerollPrices[0] < t.rerollPrices[0];
    check("默认锁定鼠标 / 数值表", ok,
          "VNC 模式默认=%s，开局生命 120=%s，货币 %d，每核心 %.1f，磁吸 %.1fm，寿命 %.0fs，商店刷新 6/10/15/22/32/46=%s，三选一 3/5/8/12/18/26=%s",
          p.vncMouseMode ? "开" : "关", std::abs(p.playerMaxHp - 120.0f) < 0.01f ? "是" : "否", t.startGold,
          static_cast<double>(t.currencyPerCore), t.magnetRadius, t.lifetime, shopPrices ? "是" : "否",
          prices ? "是" : "否");
}

// 28. 清房弹商店：4 件商品、购买扣钱生效、售罄后不可重复购买
void testShopBuy() {
    Fixture f;
    f.game->debugEnableRooms(true);
    f.game->debugStartRoom(0);
    int guard = 0;
    while (!f.game->shopOpen() && guard++ < 600) {
        f.game->debugAutoResolve();
        f.game->debugKillAll();
        f.game->debugCollectPickups();
        f.game->update(kDt, GameInput{});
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
    const bool debited = f.game->currency() == currencyBefore - price;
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

    const bool ok = ok1 && ok2 && firstPrice == 6 && secondPrice == 10 && thirdPrice == 15 &&
                    afterFirst == before - firstPrice && soldReset;
    check("商店刷新 / 涨价", ok, "刷新价 %d→%d→%d（GDD v0.8：6/10/15/22/32/46），第一次扣 %d 货币，刷新后重新上架=%s",
          firstPrice, secondPrice, thirdPrice, before - afterFirst, soldReset ? "是" : "否");
}

// 30. 槽满替换：满槽买武器弹替换，选槽生效并扣钱；取消不扣钱
void testWeaponReplace() {
    // 商品池按 GDD v0.6 权重抽取，不保证第一件是武器 → 先找出武器商品
    auto findWeaponItem = [](Fixture& fx) -> int {
        for (int tries = 0; tries < 60; ++tries) {
            for (int i = 0; i < 4; ++i) {
                const ShopItem& it = fx.game->shopItems()[i];
                if (it.kind == ShopItemKind::Weapon && !it.sold && it.action == 2) return i;
            }
            fx.game->debugOpenShop();
        }
        return -1;
    };

    // —— 满槽：需要替换 ——
    Fixture f;
    f.game->debugSetLevel(13);
    f.game->debugClearSlots();
    const WeaponId kit[6] = {WeaponId::Rifle,  WeaponId::Pistol, WeaponId::Shotgun,
                             WeaponId::Laser,  WeaponId::Blade,  WeaponId::Tesla};
    for (int i = 0; i < 6; ++i) f.game->debugEquipWeapon(i, kit[i], 0);
    f.game->debugAddCurrency(600);
    f.game->debugOpenShop();

    const int weaponIndex = findWeaponItem(f);
    if (weaponIndex < 0) {
        check("槽满替换 / 空槽直接装", false, "60 次重抽都没出武器商品");
        return;
    }
    const int price = f.game->shopItems()[weaponIndex].price;
    const int incoming = f.game->shopItems()[weaponIndex].weaponId;
    const int currencyBefore = f.game->currency();
    const bool started = f.game->buyShopItem(weaponIndex);
    const bool panel = f.game->replaceOpen();
    const bool notChargedYet = f.game->currency() == currencyBefore;

    f.game->chooseReplacement(2);
    const bool installed = f.game->weapons().slots[2].weaponId == incoming;
    const bool charged = f.game->currency() == currencyBefore - price;
    const bool sold = f.game->shopItems()[weaponIndex].sold;
    const bool closed = !f.game->replaceOpen();

    // —— 取消：不扣钱、不上架 ——
    f.game->debugOpenShop();
    const int currency2 = f.game->currency();
    const int idx2 = findWeaponItem(f);
    const bool started2 = idx2 >= 0 && f.game->buyShopItem(idx2);
    const bool panel2 = f.game->replaceOpen();
    f.game->cancelReplacement();
    const bool refunded = idx2 >= 0 && f.game->currency() == currency2;
    const bool stillBuyable = idx2 >= 0 && !f.game->shopItems()[idx2].sold;

    // —— 空槽：直接装 ——
    Fixture g;
    g.game->debugSetLevel(13);
    g.game->debugClearSlots();
    g.game->debugEquipWeapon(0, WeaponId::Rifle, 0);
    g.game->debugAddCurrency(600);
    g.game->debugOpenShop();
    int gIndex = -1;
    for (int tries = 0; tries < 80 && gIndex < 0; ++tries) {
        for (int i = 0; i < 4; ++i) {
            const ShopItem& it = g.game->shopItems()[i];
            if (it.kind == ShopItemKind::Weapon && !it.sold && it.action == 0) {
                gIndex = i;
                break;
            }
        }
        if (gIndex < 0) g.game->debugOpenShop();
    }
    const int gIncoming = gIndex >= 0 ? g.game->shopItems()[gIndex].weaponId : -1;
    const int gCurrency = g.game->currency();
    const int gPrice = gIndex >= 0 ? g.game->shopItems()[gIndex].price : 0;
    const bool bought = gIndex >= 0 && g.game->buyShopItem(gIndex);
    const bool autoEquipped = bought && g.game->weapons().slots[1].weaponId == gIncoming && !g.game->replaceOpen();
    const bool autoCharged = bought && g.game->currency() == gCurrency - gPrice;

    const bool ok = started && panel && notChargedYet && installed && charged && sold && closed && started2 &&
                    panel2 && refunded && stillBuyable && bought && autoEquipped && autoCharged;
    check("槽满替换 / 空槽直接装", ok,
          "满槽：弹面板=%s、选槽 3 换上=%s、扣 %d、售罄=%s；取消不扣钱=%s；空槽直接装=%s", panel ? "是" : "否",
          installed ? "是" : "否", price, sold ? "是" : "否", refunded ? "是" : "否", autoEquipped ? "是" : "否");
}

// 31. 替换面板的输入优先级：商店买武器后商店仍开着，替换面板必须先吃输入
void testReplaceInputPriority() {
    Fixture f;
    f.game->debugSetLevel(13);
    f.game->debugClearSlots();
    const WeaponId kit[6] = {WeaponId::Rifle,  WeaponId::Pistol, WeaponId::Shotgun,
                             WeaponId::Laser,  WeaponId::Blade,  WeaponId::Tesla};
    for (int i = 0; i < 6; ++i) f.game->debugEquipWeapon(i, kit[i], 0);
    f.game->debugAddCurrency(600);
    f.game->debugOpenShop();

    int weaponIndex = -1;
    for (int tries = 0; tries < 80 && weaponIndex < 0; ++tries) {
        for (int i = 0; i < 4; ++i) {
            const ShopItem& it = f.game->shopItems()[i];
            if (it.kind == ShopItemKind::Weapon && !it.sold && it.action == 2) {
                weaponIndex = i;
                break;
            }
        }
        if (weaponIndex < 0) f.game->debugOpenShop();
    }
    const int incoming = weaponIndex >= 0 ? f.game->shopItems()[weaponIndex].weaponId : -1;
    const int price = weaponIndex >= 0 ? f.game->shopItems()[weaponIndex].price : 0;
    const int before = f.game->currency();
    const int otherIndex = (weaponIndex == 0) ? 1 : 0;
    if (weaponIndex >= 0) f.game->buyShopItem(weaponIndex);
    const bool opened = f.game->replaceOpen();
    const bool shopStillOpen = f.game->shopOpen();

    // 真实按键路径：update 收到 replaceSlot（而不是被商店吞掉变成再买一件）
    GameInput gi;
    gi.replaceSlot = 2;
    gi.shopBuy = otherIndex;   // 同时给一个商店输入，验证优先级
    f.game->update(kDt, gi);

    const bool installed = f.game->weapons().slots[2].weaponId == incoming;
    const bool charged = f.game->currency() == before - price;
    const bool closed = !f.game->replaceOpen();
    const bool shopItem1Untouched = !f.game->shopItems()[otherIndex].sold;

    const bool ok = opened && shopStillOpen && installed && charged && closed && shopItem1Untouched;
    check("替换面板输入优先级", ok,
          "买武器后商店仍开=%s，按 3 换上=%s，扣 %d，未误买其他商品=%s", shopStillOpen ? "是" : "否",
          installed ? "是" : "否", price, shopItem1Untouched ? "是" : "否");
}

// 24. 寻路：从出怪点出发能绕过掩体接近玩家（防卡墙 soft-lock）
void testEnemyPathing() {
    Fixture f;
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
    const bool table = std::abs(grunt.damage - 9.0f) < 0.01f && std::abs(shooter.damage - 7.5f) < 0.01f &&
                       std::abs(bomber.damage - 16.0f) < 0.01f && std::abs(shield.damage - 10.5f) < 0.01f &&
                       std::abs(elite.damage - 11.0f) < 0.01f && std::abs(boss.damage - 6.4f) < 0.01f &&
                       std::abs(boss.hp - 27000.0f) < 0.01f;
    const bool zones = std::abs(zoneDef(0).hpMul - 1.45f) < 0.001f && std::abs(zoneDef(1).hpMul - 2.90f) < 0.001f &&
                       std::abs(zoneDef(2).hpMul - 5.40f) < 0.001f && std::abs(zoneDef(1).dmgMul - 1.26f) < 0.001f &&
                       std::abs(zoneDef(2).dmgMul - 1.46f) < 0.001f;

    Fixture f;
    f.game->debugEnableRooms(true);
    f.game->debugStartRoom(6);   // 第二层
    f.game->debugSpawnEnemyOfType(EnemyType::Grunt, glm::vec3(2.0f, 0.0f, -4.0f));
    const float spawned = f.game->enemies().empty() ? 0.0f : f.game->enemies().back().damage;
    const bool applied = std::abs(spawned - 9.0f * 1.26f) < 0.01f;

    const bool ok = table && zones && applied;
    check("敌人伤害表 / 三层血量", ok,
          "突袭 %.1f 狙击 %.1f 自爆 %.0f 盾卫 %.1f 精英 %.0f 首领 %.1f（hp %.0f），层 hp %.2f/%.2f/%.2f，二层突袭实伤 %.2f",
          static_cast<double>(grunt.damage), static_cast<double>(shooter.damage), static_cast<double>(bomber.damage),
          static_cast<double>(shield.damage), static_cast<double>(elite.damage), static_cast<double>(boss.damage),
          static_cast<double>(boss.hp), static_cast<double>(zoneDef(0).hpMul), static_cast<double>(zoneDef(1).hpMul),
          static_cast<double>(zoneDef(2).hpMul), static_cast<double>(spawned));
}

// 34. 成长型商店：价格随节点、品质随层与刷新、首店购买力
void testShopGrowth() {
    const EconomyTuning& t = economyTuning();
    const int p1Common = priceOfRarity(1, 1, 0.0f);
    const int p18Common = priceOfRarity(1, 18, 0.0f);
    const int p1Epic = priceOfRarity(3, 1, 0.0f);
    const bool priceOk = p1Common <= 20 && p18Common >= 35 && p1Epic > p1Common;

    const QualityWeights w1 = shopQualityWeights(0, 0, 0.0f);
    const QualityWeights w1r3 = shopQualityWeights(0, 3, 0.0f);
    const QualityWeights w1r4 = shopQualityWeights(0, 4, 0.0f);
    const QualityWeights w2 = shopQualityWeights(1, 0, 0.0f);
    const QualityWeights w3 = shopQualityWeights(2, 0, 0.0f);
    const bool qualityOk = std::abs(w1.normal - 62.0f) < 0.01f && std::abs(w1.rare - 32.0f) < 0.01f &&
                           std::abs(w1.epic - 6.0f) < 0.01f && std::abs(w1r3.normal - 41.0f) < 0.01f &&
                           std::abs(w1r3.rare - 47.0f) < 0.01f && std::abs(w1r3.epic - 12.0f) < 0.01f &&
                           std::abs(w1r4.epic - w1r3.epic) < 0.01f && w2.normal < w1.normal && w3.normal < w2.normal &&
                           w3.epic > w2.epic;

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
        while (!f.game->shopOpen() && guard++ < 900) {
            f.game->debugAutoResolve();
            f.game->debugKillAll();
            f.game->debugCollectPickups();
            f.game->update(kDt, GameInput{});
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

    const bool ok = priceOk && qualityOk && rate >= 0.90f && avg >= 1.2f;
    check("成长型商店：价格/品质/首店购买力", ok,
          "第1店普通 %d（≤20），第18店普通 %d（≥35），史诗 %d；品质 62/32/6 → 刷新3次 41/47/12（第4次不再提）→ 二层 %.0f/%.0f/%.0f；首店 %.0f%% 能买≥1 件，平均 %.2f 件",
          p1Common, p18Common, p1Epic, static_cast<double>(w2.normal), static_cast<double>(w2.rare),
          static_cast<double>(w2.epic), static_cast<double>(rate * 100.0f), static_cast<double>(avg));
}

// 35. 被动道具：25 件分类 / 加法叠加 / 层数上限后不再进池
void testItemStacks() {
    const auto& items = passiveItems();
    int byCat[4] = {0, 0, 0, 0};
    for (const CardDef& d : items) {
        const int c = static_cast<int>(d.cat);
        if (c >= 0 && c < 4) ++byCat[c];
    }
    const bool counts = items.size() == 25 && byCat[0] == 8 && byCat[1] == 6 && byCat[2] == 6 && byCat[3] == 5;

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
    bool sawCapped = false;
    for (int i = 0; i < 200; ++i) {
        for (const CardChoice& c : f.game->debugRollCardsNow()) {
            if (c.def && std::string(c.def->id) == "i_dmg") sawCapped = true;
        }
    }
    // 不同道具叠加仍是加法（弹头镀层 10 层 + 燃烧涂层 1 层）
    f.game->debugApplyItem("i_burn");
    const bool crossAdd = std::abs(f.game->mods().areaAdd - 0.08f) < 0.001f;

    const bool ok = counts && additive && capped && !sawCapped && crossAdd;
    check("25 件道具 / 加法叠加 / 层数上限", ok,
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

int runVerify() {
    std::printf("\n=========== V1.3 循环 · 逻辑层验收自检 ===========\n");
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
    testWeaponBalance();
    testAllWeaponsDealDamage();
    testCardPool();
    testEliteTwoWaves();
    testReinforce();
    testFullRoomRun();
    testEnemyPathing();
    testPickupDrop();
    testPickupMagnet();
    testPickupMagnetRange();
    testCurrencyMul();
    testPickupExpire();
    testShopBuy();
    testShopReroll();
    testWeaponReplace();
    testReplaceInputPriority();
    testCardReroll();
    testPickupRangeCards();
    testInputDefaults();
    testHealthGrowth();
    testEnemyDamageTable();
    testShopGrowth();
    testItemStacks();
    testMechUnique();

    std::printf("\n合计 %d 项，通过 %d 项，失败 %d 项\n", gTotal, gTotal - gFailed, gFailed);
    std::printf("说明：帧率 / 主观手感 / Windows 卡通渲染性能 不在此自检范围，见 docs/验收报告.md\n\n");
    return gFailed == 0 ? 0 : 1;
}

} // namespace kese
