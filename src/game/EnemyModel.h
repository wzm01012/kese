#pragma once
#include <glm/glm.hpp>
#include "game/Run.h"

namespace kese {

// ============================================================================
//  V1.10.12：敌人模型（引擎内低多边形几何拼装，无外部模型 / 贴图依赖）
//  设计约束：
//  ① 造型贴合类型——近战重甲持械、远程轻装持枪、自爆体挂燃料罐、盾卫扛塔盾、
//     精英/首领有更大更醒目的剪影（披风 / 肩甲尖刺 / 头冠 / 熔炉核心）。
//  ② 同一类型跨关卡只换配色，骨架（部件位置 / 尺寸 / 数量）完全一致，
//     因此碰撞半径 / 命中胶囊 / 受击闪白 / 死亡尸体都与模型天然对齐。
//  ③ 纯数据 + 图元枚举，不碰 GL；渲染层再把 EnemyMeshKind 映射到 prims::*，
//     这样 --verify 可以在没有 OpenGL 上下文的情况下断言件数与包围尺寸。
// ============================================================================

enum class EnemyMeshKind { Cube = 0, Cylinder, Sphere, Cone, Torus };

constexpr int kEnemyModelMaxParts = 32;

struct EnemyModelPart {
    EnemyMeshKind mesh = EnemyMeshKind::Cube;
    glm::vec3 center{0.0f};   // 局部坐标（脚底 y=0，面朝 -Z），未乘 Enemy::scale
    glm::vec3 size{0.1f};     // 单位几何的缩放（cube=长宽高，cylinder/cone=直径/高/直径）
    glm::vec3 color{1.0f};
    float yawDeg = 0.0f;      // 绕自身中心的偏转（角 / 刃 / 尖刺用，让剪影不呆板）
    float emissive = 0.0f;
    bool weapon = false;      // 武器 / 盾牌等外挂件：算进剪影，不算身体碰撞半径
};

struct EnemyModel {
    EnemyModelPart parts[kEnemyModelMaxParts];
    int count = 0;
    float bodyRadius = 0.0f;   // 非武器件的最大水平半宽（局部），×scale 应≈ Enemy::radius
    float weaponReach = 0.0f;  // 武器件最远水平伸出（局部）
    float height = 0.0f;       // 局部最高点
    EnemyType type = EnemyType::Grunt;
    LevelTheme theme = LevelTheme::City;
};

struct EnemyPalette {
    glm::vec3 armor{0.5f};    // 主装甲
    glm::vec3 plate{0.3f};    // 深色护板 / 布料
    glm::vec3 accent{0.9f, 0.5f, 0.2f};   // 危险色 / 标识条
    glm::vec3 glow{1.0f, 0.8f, 0.4f};     // 自发光（目镜 / 核心 / 引信）
};

// 同一类型在不同关卡换配色；同类型同关卡恒定（返回静态缓存）
const EnemyModel& enemyModelTemplate(EnemyType type, LevelTheme theme);

// V1.10.17：精英 · 守卫者（导入的 CC0 巨躯模型）外挂装饰件——与导入模型同一套局部单位
// （V1.10.19 起本体是 Quaternius 巨人，归一化身高 1.0、正面 +Z），渲染时共用本体的变换矩阵；
// 按关卡主题换色，非武器件全部落在本体包围盒内（命中胶囊按本体半宽 + 装饰外缘重算）。
const EnemyModel& eliteDecorationOverlay(LevelTheme theme);
// V1.10.23：首领四关变体的小面积强调件（视缝 / 胸核 / 冠饰）
const EnemyModel& bossDecorationOverlay(LevelTheme theme);

EnemyPalette enemyPalette(EnemyType type, LevelTheme theme);

const char* enemyThemeName(LevelTheme theme);
const char* enemyModelStyleName(EnemyType type);

} // namespace kese
