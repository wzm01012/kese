#pragma once
#include <glm/vec3.hpp>
#include <vector>
#include "core/Params.h"
#include "game/Quality.h"
#include "game/Weapon.h"

namespace kese {

// ============================================================================
//  运行期成长数据（GDD v0.9）：敌人档位、10 个波次、经验曲线、被动道具池
//  V1.6：一关 10 回合（波次），每只怪必掉 1 份材料（经验 + 货币），
//        波次有独立限时（精英 / 首领波更长），波末按 Brotato 顺序结算。
// ============================================================================

enum class EnemyType { Grunt = 0, Shooter, Bomber, Shield, Elite, Boss, Count };

struct EnemyArchetype {
    const char* name = "";
    float hp = 20.0f;
    float damage = 4.3f;
    float speed = 2.9f;
    float radius = 0.34f;
    float attackRange = 1.7f;
    bool ranged = false;       // 远程：不贴身，靠射线打
    float xp = 8.0f;           // V1.6：每只怪击杀必掉的经验
    float scale = 1.0f;
    glm::vec3 color{0.78f, 0.36f, 0.30f};
    float gold = 1.0f;         // V1.6：每只怪击杀必掉的货币
};

const EnemyArchetype& enemyArchetype(EnemyType type);

struct ZoneDef {
    const char* name = "";
    float hpMul = 1.0f;
    float dmgMul = 1.0f;
};

const ZoneDef& zoneDef(int zone);

// ============================================================================
//  V1.8：关卡（可选，不需要通关才能进下一关）
//  每个关卡 = 一套场景主题 + 一组难度倍率 + 起始等级 / 额外货币。
//  关卡只影响「这一局」的起点，波次表仍然是同一份 5 波（第 5 波为层末首领）（保留现有全部玩法）。
// ============================================================================
enum class LevelTheme { Lab = 0, Courtyard, Marsh, City, Count };

struct LevelDef {
    const char* name = "";
    const char* tagline = "";
    const char* difficulty = "";   // V1.10.8：难度档名（简单 / 标准 / 高压 / 极限），关卡入口与选关面板展示
    LevelTheme theme = LevelTheme::Lab;
    float hpMul = 1.0f;         // 敌人生命倍率（叠在层倍率 / 逐波成长之上）
    float dmgMul = 1.0f;        // 敌人伤害倍率
    float goldMul = 1.0f;       // 货币掉落倍率
    // V1.10.8：刷怪节奏倍率（第一关按「简单」一档整体压低压力）
    float budgetMul = 1.0f;     // 每波刷怪总数倍率
    float gapMul = 1.0f;        // 批间隔倍率（越大越慢）
    float atkMul = 1.0f;        // 同时进攻数倍率
    float timeMul = 1.0f;       // 每波限时倍率
    int startLevel = 1;         // 开局等级
    int startGoldBonus = 0;     // 开局额外货币
    // V1.10.11：第十波 BOSS 的专属设定（bossHp<=0 时沿用敌人表默认血量）
    const char* bossName = "熔炉之核";
    float bossHp = 0.0f;        // 绝对血量（已按本关难度配平，不再叠 hpMul）
    bool bossCharge = false;    // 是否会冲撞（带前摇 / 位移 / 硬直）
};

const std::vector<LevelDef>& levelDefs();
int levelDefCount();

struct SpawnEntry {
    EnemyType type = EnemyType::Grunt;
    int count = 1;
};

// 一个波次：GDD v0.9 §1.3 预算式连续涌入
// budget = 本波总刷怪预算；batch = 每批数量；gap = 批间隔(s)；
// atk = 同时进攻数（Windup/攻击中的敌人上限）；duration = 本波限时(s)。
// 精英/首领波的 duration 明显更长（Brotato 节奏：普通波 30–40s，精英/首领波 45–60s）。
struct RoomNode {
    int zone = 0;
    bool elite = false;
    bool boss = false;
    const char* name = "";
    int budget = 60;
    int batch = 5;
    float gap = 1.5f;
    int atk = 4;
    std::vector<SpawnEntry> mix;   // 编成权重（按比例铺满 budget）
    float duration = 30.0f;        // V1.6：本波倒计时（秒）
};

const std::vector<RoomNode>& roomNodes();
int roomNodeCount();

// ============================================================================
//  成长：属性累积
//  GDD v0.8 §4.3：道具/机制卡效果**加法叠加**（同种多层线性累加，不连乘），
//  不同种类之间仍是乘算。下面所有字段都是「加数」，倍率用 xxxMul() 取值。
// ============================================================================
struct RunMods {
    float dmgAdd = 0.0f;          // 全部武器伤害 +x%
    float rateAdd = 0.0f;         // 全部武器射速 +x%
    float critAdd = 0.10f;        // 暴击率（基础 10%）
    float critMul = 2.0f;         // 暴击倍率
    float accuracyAdd = 0.0f;     // 命中率 +x%（散布 ÷ (1+x)）
    float shieldMax = 0.0f;       // 每房开局护盾
    float dmgReduce = 0.0f;       // 减伤（上限 50%）
    float windowAdd = 0.0f;       // 敌人前摇加时（闪避窗口，秒）
    float xpAdd = 0.0f;           // 经验获取 +x%
    float currencyAdd = 0.0f;     // 货币获取 +x%
    float pickupRangeAdd = 0.0f;  // 拾取范围加成（m，叠加到磁吸半径）
    float attackRangeAdd = 0.0f;  // V1.8：攻击距离加成（m，叠加到脚下范围圈）
    float lowHpDmg = 1.0f;        // 低血伤害倍率（肾上腺素，唯一）
    float areaAdd = 0.0f;         // 群战武器对普通敌人 +x%
    float eliteAdd = 0.0f;        // 对精英/首领 +x%
    // —— 经济类道具（商店结算）——
    float shopDiscount = 0.0f;    // 商品价折扣（采购许可，上限 32%）
    float rerollDiscount = 0.0f;  // 刷新价折扣（折扣券，上限 45%）
    float shopLuck = 0.0f;        // 品质权重偏移（幸运齿轮：普通 → 稀有）
    float interest = 0.0f;        // 进店余额利息（利息芯片）
    int freeShopRerolls = 0;      // 每家商店首次刷新免费（免费刷新，唯一）

    float dmgMul() const { return 1.0f + dmgAdd; }
    float rateMul() const { return 1.0f + rateAdd; }
    float accuracyMul() const { return 1.0f + accuracyAdd; }
    float xpMul() const { return 1.0f + xpAdd; }
    float currencyMul() const { return 1.0f + currencyAdd; }
    float areaMul() const { return 1.0f + areaAdd; }
    float eliteMul() const { return 1.0f + eliteAdd; }
};

// ============================================================================
//  卡池：26 件被动道具（可叠加）+ 6 张机制卡（唯一）+ 8 把武器（动态生成）
// ============================================================================
enum class CardKind { Item, Weapon, Mech, Attr };

// 敌方血条显示规则（V1.5）：普通小怪不显示，只有精英与首领显示
bool showsHealthBar(EnemyType type);

enum class ItemCategory { Attack = 0, Defense, Utility, Economy, Count };

const char* itemCategoryName(ItemCategory cat);
// 分类色（HUD 图标格用，0-255）
glm::ivec3 itemCategoryColor(ItemCategory cat);

struct CardEffect {
    float dmgAdd = 0.0f;
    float rateAdd = 0.0f;
    float critAdd = 0.0f;
    float critMulAdd = 0.0f;
    float accuracyAdd = 0.0f;
    float maxHp = 0.0f;
    float healNow = 0.0f;        // 获得时立即回复（不吃上限外的成长）
    float shieldMax = 0.0f;
    float dmgReduce = 0.0f;
    float windowAdd = 0.0f;
    float xpAdd = 0.0f;
    float currencyAdd = 0.0f;
    float areaAdd = 0.0f;
    float eliteAdd = 0.0f;
    float lowHpDmg = 0.0f;
    float pickupRange = 0.0f;
    float attackRange = 0.0f;    // V1.8：攻击距离 +x m（脚下范围圈变大）
    float shopDiscount = 0.0f;
    float rerollDiscount = 0.0f;
    float shopLuck = 0.0f;
    float interest = 0.0f;
    int freeReroll = 0;
    int goldNow = 0;
};

struct CardDef {
    const char* id = "";
    const char* name = "";
    const char* abbr = "";       // HUD 图标格 2 字缩写
    CardKind kind = CardKind::Item;
    ItemCategory cat = ItemCategory::Attack;
    int rarity = 1;              // 1 普通 / 2 稀有 / 3 史诗
    int stackMax = 1;            // 层数上限（机制卡 = 1）
    const char* desc = "";
    CardEffect effect;
};

const std::vector<CardDef>& passiveItems();   // 26 件（商店道具）
const std::vector<CardDef>& mechCards();      // 6 张（商店机制）
// V1.5：升级三选一只给人物属性（不含武器/道具），商店仍然只卖道具与武器
const std::vector<CardDef>& attributeUpgrades();

// —— 曲线 ——
int maxSlotsForLevel(int level, const GameParams& params);
float xpNeedForLevel(int level, const GameParams& params);

} // namespace kese
