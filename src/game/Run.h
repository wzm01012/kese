#pragma once
#include <glm/vec3.hpp>
#include <vector>
#include "core/Params.h"
#include "game/Weapon.h"

namespace kese {

// ============================================================================
//  运行期成长数据（GDD v0.5）：敌人档位、19 个节点、经验曲线、卡池
// ============================================================================

enum class EnemyType { Grunt = 0, Shooter, Bomber, Shield, Elite, Boss, Count };

struct EnemyArchetype {
    const char* name = "";
    float hp = 140.0f;
    float damage = 6.0f;
    float speed = 2.9f;
    float radius = 0.34f;
    float attackRange = 1.7f;
    bool ranged = false;       // 远程：不贴身，靠射线打
    float xp = 24.0f;
    float scale = 1.0f;
    glm::vec3 color{0.78f, 0.36f, 0.30f};
};

const EnemyArchetype& enemyArchetype(EnemyType type);

struct ZoneDef {
    const char* name = "";
    float hpMul = 1.0f;
    float dmgMul = 1.0f;
};

const ZoneDef& zoneDef(int zone);

struct SpawnEntry {
    EnemyType type = EnemyType::Grunt;
    int count = 1;
};

// 一个节点（房间）。精英房有第二波；首领房只有一波。
struct RoomNode {
    int zone = 0;
    bool elite = false;
    bool boss = false;
    const char* name = "";
    float minTime = 30.0f;          // 单房最短时长 → 清太快补刷增援
    std::vector<SpawnEntry> waveA;
    std::vector<SpawnEntry> waveB;  // 精英房第二波
};

const std::vector<RoomNode>& roomNodes();
int roomNodeCount();

// ============================================================================
//  成长：属性累积
// ============================================================================
struct RunMods {
    float dmgMul = 1.0f;        // 全体武器伤害
    float rateMul = 1.0f;       // 全体射速
    float critAdd = 0.10f;      // 暴击率
    float critMul = 2.0f;       // 暴击倍率
    float accuracyMul = 1.0f;   // 命中/散布（越大越准）
    float healPerRoom = 14.0f;  // 每房开局回复
    float shieldMax = 0.0f;     // 每房开局护盾
    float dmgReduce = 0.0f;     // 减伤
    float windowAdd = 0.0f;     // 敌人前摇加时（闪避窗口）
    float xpMul = 1.0f;         // 经验获取
    float currencyMul = 1.0f;   // 货币获取（V1.2 属性面板展示）
    float pickupRangeAdd = 0.0f;   // 拾取范围加成（m，叠加到磁吸半径）
    float lowHpDmg = 1.0f;      // 低血伤害倍率
    float areaMul = 1.0f;       // 群战武器对普通敌人
    float eliteMul = 1.0f;      // 对精英/首领
};

// ============================================================================
//  卡池：14 属性 + 6 机制 + 8 武器（武器卡在 Game 里按槽位状态动态生成）
// ============================================================================
enum class CardKind { Attr, Weapon, Mech };

struct CardEffect {
    float dmgMul = 1.0f;
    float rateMul = 1.0f;
    float critAdd = 0.0f;
    float critMul = 0.0f;
    float accuracyMul = 1.0f;
    float maxHp = 0.0f;
    float healPerRoom = 0.0f;
    float shieldMax = 0.0f;
    float dmgReduce = 0.0f;
    float window = 0.0f;
    float xpMul = 1.0f;
    float lowHpDmg = 1.0f;
    float areaMul = 1.0f;
    float eliteMul = 1.0f;
    float pickupRange = 0.0f;   // 拾取范围 +m（GDD v0.7 §1.4 磁力线圈 / 引力场）
};

struct CardDef {
    const char* id = "";
    const char* name = "";
    CardKind kind = CardKind::Attr;
    int rarity = 1;
    const char* desc = "";
    CardEffect effect;
};

const std::vector<CardDef>& attrCards();
const std::vector<CardDef>& mechCards();

// —— 曲线 ——
int maxSlotsForLevel(int level, const GameParams& params);
float xpNeedForLevel(int level, const GameParams& params);

} // namespace kese
