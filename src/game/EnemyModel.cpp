#include "game/EnemyModel.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace kese {
namespace {

glm::vec3 mix3(const glm::vec3& a, const glm::vec3& b, float t) { return a * (1.0f - t) + b * t; }

glm::vec3 shade(const glm::vec3& c, float k) { return glm::vec3(c.x * k, c.y * k, c.z * k); }

struct ThemeColors {
    glm::vec3 armor;
    glm::vec3 plate;
    glm::vec3 accent;
    glm::vec3 glow;
    glm::vec3 cloth;
};

// 四关主题基础色：街区=水泥钢灰 + 危险橙；实验室=冷钢蓝紫 + 毒绿；
// 庭院=砂岩土黄 + 暖金；湿地=苔绿泥褐 + 荧光青绿。
ThemeColors themeColors(LevelTheme theme) {
    switch (theme) {
        case LevelTheme::City:
            return {{0.58f, 0.60f, 0.63f}, {0.24f, 0.26f, 0.30f}, {1.00f, 0.48f, 0.14f},
                    {1.00f, 0.80f, 0.35f}, {0.36f, 0.29f, 0.24f}};
        case LevelTheme::Lab:
            return {{0.46f, 0.52f, 0.64f}, {0.16f, 0.18f, 0.24f}, {0.50f, 0.95f, 0.52f},
                    {0.45f, 1.00f, 0.78f}, {0.26f, 0.32f, 0.36f}};
        case LevelTheme::Courtyard:
            return {{0.80f, 0.70f, 0.52f}, {0.40f, 0.33f, 0.24f}, {1.00f, 0.78f, 0.30f},
                    {1.00f, 0.90f, 0.55f}, {0.50f, 0.44f, 0.32f}};
        case LevelTheme::Marsh:
            return {{0.46f, 0.56f, 0.36f}, {0.20f, 0.24f, 0.16f}, {0.45f, 0.92f, 0.62f},
                    {0.60f, 1.00f, 0.78f}, {0.30f, 0.32f, 0.22f}};
        default:
            break;
    }
    return themeColors(LevelTheme::City);
}

struct Builder {
    EnemyModel model;

    explicit Builder(EnemyType type, LevelTheme theme) {
        model.type = type;
        model.theme = theme;
    }

    void add(EnemyMeshKind mesh, const glm::vec3& center, const glm::vec3& size, const glm::vec3& color,
             float emissive = 0.0f, bool weapon = false, float yawDeg = 0.0f) {
        if (model.count >= kEnemyModelMaxParts) return;
        EnemyModelPart& p = model.parts[model.count++];
        p.mesh = mesh;
        p.center = center;
        p.size = size;
        p.color = color;
        p.emissive = emissive;
        p.weapon = weapon;
        p.yawDeg = yawDeg;
    }

    void finish() {
        for (int i = 0; i < model.count; ++i) {
            const EnemyModelPart& p = model.parts[i];
            const float x = std::abs(p.center.x) + p.size.x * 0.5f;
            const float z = std::abs(p.center.z) + p.size.z * 0.5f;
            const float horizontal = std::max(x, z);
            if (p.weapon) {
                model.weaponReach = std::max(model.weaponReach, horizontal);
            } else {
                model.bodyRadius = std::max(model.bodyRadius, horizontal);
            }
            model.height = std::max(model.height, p.center.y + p.size.y * 0.5f);
        }
    }
};

// —— 近战 · 突袭体：按玩家给的参考图重做（V1.10.15）
//    大头 + 双黑眼窝 + 宽鼻 / 圆胖躯干 + 橙色腹甲 / 粗短四肢 + 白色拳套脚套 / 头顶橙色骨脊
void buildGrunt(Builder& b, const EnemyPalette& pal) {
    const glm::vec3 tan = mix3(glm::vec3(0.90f, 0.74f, 0.46f), pal.accent, 0.10f);
    const glm::vec3 tanDark = shade(tan, 0.84f);
    const glm::vec3 cream = glm::vec3(0.97f, 0.95f, 0.88f);
    const glm::vec3 orange = mix3(glm::vec3(0.96f, 0.52f, 0.14f), pal.accent, 0.10f);
    const glm::vec3 eye = glm::vec3(0.09f, 0.07f, 0.05f);
    // 腿 / 白脚套
    b.add(EnemyMeshKind::Cube, {-0.14f, 0.24f, 0.0f}, {0.20f, 0.48f, 0.22f}, tanDark);
    b.add(EnemyMeshKind::Cube, {0.14f, 0.24f, 0.0f}, {0.20f, 0.48f, 0.22f}, tanDark);
    b.add(EnemyMeshKind::Cube, {-0.14f, 0.055f, -0.05f}, {0.19f, 0.11f, 0.28f}, cream);
    b.add(EnemyMeshKind::Cube, {0.14f, 0.055f, -0.05f}, {0.19f, 0.11f, 0.28f}, cream);
    // 圆胖躯干 + 橙色腹甲 + 白色腰带
    b.add(EnemyMeshKind::Sphere, {0.0f, 0.72f, 0.0f}, {0.62f, 0.60f, 0.52f}, tan);
    b.add(EnemyMeshKind::Sphere, {0.0f, 0.68f, -0.20f}, {0.44f, 0.46f, 0.18f}, orange);
    b.add(EnemyMeshKind::Cube, {0.0f, 0.52f, 0.0f}, {0.54f, 0.10f, 0.44f}, cream);
    // 肩 / 外张粗臂 / 白色拳套（手臂算“伸出部件”，不参与碰撞体半径）
    b.add(EnemyMeshKind::Sphere, {-0.30f, 0.94f, 0.0f}, {0.26f, 0.24f, 0.26f}, tan);
    b.add(EnemyMeshKind::Sphere, {0.30f, 0.94f, 0.0f}, {0.26f, 0.24f, 0.26f}, tan);
    b.add(EnemyMeshKind::Cube, {-0.40f, 0.80f, 0.0f}, {0.15f, 0.40f, 0.17f}, tan, 0.0f, true);
    b.add(EnemyMeshKind::Cube, {0.40f, 0.80f, 0.0f}, {0.15f, 0.40f, 0.17f}, tan, 0.0f, true);
    b.add(EnemyMeshKind::Cube, {-0.50f, 0.60f, 0.0f}, {0.14f, 0.28f, 0.16f}, tanDark, 0.0f, true);
    b.add(EnemyMeshKind::Cube, {0.50f, 0.60f, 0.0f}, {0.14f, 0.28f, 0.16f}, tanDark, 0.0f, true);
    b.add(EnemyMeshKind::Sphere, {-0.52f, 0.45f, -0.02f}, {0.21f, 0.19f, 0.21f}, cream, 0.0f, true);
    b.add(EnemyMeshKind::Sphere, {0.52f, 0.45f, -0.02f}, {0.21f, 0.19f, 0.21f}, cream, 0.0f, true);
    // 大头 + 眉脊 + 双黑眼窝 + 宽鼻 + 头顶橙脊
    b.add(EnemyMeshKind::Cube, {0.0f, 1.04f, 0.0f}, {0.24f, 0.16f, 0.24f}, tanDark);
    b.add(EnemyMeshKind::Sphere, {0.0f, 1.34f, 0.0f}, {0.64f, 0.58f, 0.56f}, tan);
    b.add(EnemyMeshKind::Cube, {0.0f, 1.47f, -0.14f}, {0.56f, 0.10f, 0.28f}, tanDark);
    b.add(EnemyMeshKind::Sphere, {-0.145f, 1.34f, -0.285f}, {0.15f, 0.16f, 0.10f}, eye);
    b.add(EnemyMeshKind::Sphere, {0.145f, 1.34f, -0.285f}, {0.15f, 0.16f, 0.10f}, eye);
    b.add(EnemyMeshKind::Cube, {0.0f, 1.21f, -0.30f}, {0.30f, 0.18f, 0.16f}, tan);
    b.add(EnemyMeshKind::Cube, {-0.075f, 1.20f, -0.385f}, {0.06f, 0.06f, 0.03f}, eye);
    b.add(EnemyMeshKind::Cube, {0.075f, 1.20f, -0.385f}, {0.06f, 0.06f, 0.03f}, eye);
    b.add(EnemyMeshKind::Cube, {0.0f, 1.64f, 0.04f}, {0.20f, 0.11f, 0.34f}, orange);
    b.add(EnemyMeshKind::Cube, {0.0f, 1.53f, 0.24f}, {0.34f, 0.22f, 0.12f}, tanDark);
    // 脸颊 / 耳鳍
    b.add(EnemyMeshKind::Cube, {-0.30f, 1.31f, 0.06f}, {0.10f, 0.22f, 0.24f}, tanDark);
    b.add(EnemyMeshKind::Cube, {0.30f, 1.31f, 0.06f}, {0.10f, 0.22f, 0.24f}, tanDark);
}

// —— V1.10.18：精英 · 守卫者（下载的 CC0 全彩贴图骑士）外挂装饰件 ——
//    叠加在本体外面，不改本体网格 / 贴图；坐标用「归一化身高 1.0、正面 +Z、脚底 y=0」的
//    模型空间（tools/import_fbx.py --height 1.0 输出的就是这套单位），
//    渲染时与本体共用同一个变换矩阵，所以换更矮/更高的本体只要按比例对齐。
//    站位按新本体实测轮廓摆放：肩 y≈0.76 / 头 y 0.85–1.0 / 腰 y≈0.47 / 手 y≈0.40。
//    面数预算：装饰 ≈470 三角，本体 2536，合计 ≈3000（≤2× 本体）。
void buildEliteArmor(Builder& b, LevelTheme theme) {
    // 直接取关卡主题色（不用 enemyPalette 的精英暗红压暗），四关一眼能分：
    // 街区钢灰 + 危险橙 / 实验室冷钢蓝 + 毒绿 / 庭院砂岩 + 暖金 / 雾沼苔绿 + 荧光青
    const ThemeColors c = themeColors(theme);
    // 装饰件压在深色甲胄上：亮度贴近本体（太亮会像贴了白纸盒），靠强调色和发光件提辨识度
    const glm::vec3 steel = mix3(c.armor, glm::vec3(0.36f, 0.39f, 0.44f), 0.40f);
    const glm::vec3 dark = mix3(shade(c.plate, 0.58f), c.armor, 0.30f);
    const glm::vec3 accent = c.accent;
    const glm::vec3 glow = c.glow;
    // 头冠：细环带箍住头盔 + 三根小角（顶端齐头盔顶，不冒出包围盒）
    b.add(EnemyMeshKind::Cube, {0.0f, 0.947f, -0.035f}, {0.170f, 0.014f, 0.190f}, steel);
    b.add(EnemyMeshKind::Cone, {-0.050f, 0.972f, -0.020f}, {0.022f, 0.034f, 0.022f}, accent);
    b.add(EnemyMeshKind::Cone, {0.0f, 0.976f, -0.020f}, {0.024f, 0.034f, 0.024f}, accent);
    b.add(EnemyMeshKind::Cone, {0.050f, 0.972f, -0.020f}, {0.022f, 0.034f, 0.022f}, accent);
    // 发光视缝：直接压在头盔面甲的缝隙上（不再加盖板，避免糊住原模型的护面）
    b.add(EnemyMeshKind::Cube, {0.0f, 0.888f, 0.076f}, {0.085f, 0.007f, 0.010f}, glow, 0.9f);
    // 肩甲：压在肩头上（y 取模型实测肩线 0.715，太靠上会像挂在耳朵边）+ 肩刺
    b.add(EnemyMeshKind::Cube, {-0.172f, 0.705f, -0.005f}, {0.085f, 0.062f, 0.135f}, dark);
    b.add(EnemyMeshKind::Cube, {0.172f, 0.705f, -0.005f}, {0.085f, 0.062f, 0.135f}, dark);
    b.add(EnemyMeshKind::Cone, {-0.190f, 0.748f, -0.005f}, {0.032f, 0.046f, 0.032f}, accent);
    b.add(EnemyMeshKind::Cone, {0.190f, 0.748f, -0.005f}, {0.032f, 0.046f, 0.032f}, accent);
    // 护胸甲片（压在锁骨处，让胸口的纹章露出来）+ 胸口能量核心
    b.add(EnemyMeshKind::Cube, {0.0f, 0.742f, 0.066f}, {0.125f, 0.042f, 0.016f}, dark);
    b.add(EnemyMeshKind::Cube, {0.0f, 0.742f, 0.077f}, {0.028f, 0.028f, 0.012f}, glow, 1.0f);
    // 腰带 + 带扣
    b.add(EnemyMeshKind::Cube, {0.0f, 0.475f, 0.0f}, {0.260f, 0.018f, 0.160f}, dark);
    b.add(EnemyMeshKind::Cube, {0.0f, 0.475f, 0.092f}, {0.040f, 0.026f, 0.010f}, accent);
    // 披风（背部整片，比躯干窄，不挡手臂）
    b.add(EnemyMeshKind::Cube, {0.0f, 0.600f, -0.142f}, {0.330f, 0.400f, 0.010f}, dark);
    // 上臂环甲 + 前臂护甲（贴着下垂的手臂）
    b.add(EnemyMeshKind::Cube, {-0.205f, 0.660f, 0.0f}, {0.036f, 0.038f, 0.072f}, dark);
    b.add(EnemyMeshKind::Cube, {0.205f, 0.660f, 0.0f}, {0.036f, 0.038f, 0.072f}, dark);
    b.add(EnemyMeshKind::Cube, {-0.249f, 0.552f, 0.0f}, {0.040f, 0.062f, 0.078f}, dark);
    b.add(EnemyMeshKind::Cube, {0.249f, 0.552f, 0.0f}, {0.040f, 0.062f, 0.078f}, dark);
    // 巨型战斧（右手）：竖柄 + 前伸斧刃 + 刃口强调色（刃面朝前，正面看得到）
    // 三件都标 weapon=true：只做视觉，不计入命中胶囊（避免判定虚胖到斧刃外沿）
    b.add(EnemyMeshKind::Cube, {0.330f, 0.420f, 0.055f}, {0.022f, 0.550f, 0.022f}, dark, 0.0f, true);
    b.add(EnemyMeshKind::Cube, {0.330f, 0.700f, 0.095f}, {0.020f, 0.190f, 0.210f}, steel, 0.0f, true);
    b.add(EnemyMeshKind::Cube, {0.330f, 0.700f, 0.208f}, {0.016f, 0.165f, 0.028f}, accent, 0.0f, true);
    // 护膝 + 护膝强调条
    b.add(EnemyMeshKind::Cube, {-0.090f, 0.270f, 0.070f}, {0.058f, 0.048f, 0.024f}, dark);
    b.add(EnemyMeshKind::Cube, {0.090f, 0.270f, 0.070f}, {0.058f, 0.048f, 0.024f}, dark);
    b.add(EnemyMeshKind::Cube, {-0.090f, 0.300f, 0.082f}, {0.042f, 0.010f, 0.010f}, accent);
    b.add(EnemyMeshKind::Cube, {0.090f, 0.300f, 0.082f}, {0.042f, 0.010f, 0.010f}, accent);
    // 胸甲铆钉（细节件，方块 12 三角/件）
    b.add(EnemyMeshKind::Cube, {-0.040f, 0.745f, 0.082f}, {0.014f, 0.014f, 0.008f}, accent);
    b.add(EnemyMeshKind::Cube, {0.040f, 0.745f, 0.082f}, {0.014f, 0.014f, 0.008f}, accent);
    b.add(EnemyMeshKind::Cube, {-0.040f, 0.705f, 0.082f}, {0.014f, 0.014f, 0.008f}, accent);
    b.add(EnemyMeshKind::Cube, {0.040f, 0.705f, 0.082f}, {0.014f, 0.014f, 0.008f}, accent);
    // 背刺（方块尖刺，控制面数）
    b.add(EnemyMeshKind::Cube, {-0.070f, 0.800f, -0.140f}, {0.024f, 0.035f, 0.020f}, accent);
    b.add(EnemyMeshKind::Cube, {0.070f, 0.800f, -0.140f}, {0.024f, 0.035f, 0.020f}, accent);
}

// —— 远程 · 狙击体：轻装束带 + 护目镜 + 背包 + 长枪 ——
void buildShooter(Builder& b, const EnemyPalette& pal) {
    const glm::vec3 cloth = pal.armor;
    const glm::vec3 gunBody = shade(pal.plate, 1.15f);
    b.add(EnemyMeshKind::Cube, {-0.11f, 0.40f, 0.0f}, {0.16f, 0.80f, 0.18f}, pal.plate);
    b.add(EnemyMeshKind::Cube, {0.11f, 0.40f, 0.0f}, {0.16f, 0.80f, 0.18f}, pal.plate);
    b.add(EnemyMeshKind::Cube, {0.0f, 1.10f, 0.0f}, {0.46f, 0.54f, 0.30f}, cloth);
    b.add(EnemyMeshKind::Cube, {0.0f, 1.14f, -0.175f}, {0.38f, 0.28f, 0.06f}, shade(pal.armor, 0.82f));
    b.add(EnemyMeshKind::Cube, {0.0f, 0.90f, 0.0f}, {0.48f, 0.10f, 0.32f}, pal.accent, 0.12f);
    b.add(EnemyMeshKind::Cube, {-0.27f, 1.36f, 0.0f}, {0.16f, 0.12f, 0.30f}, shade(pal.armor, 0.84f));
    b.add(EnemyMeshKind::Cube, {0.27f, 1.36f, 0.0f}, {0.16f, 0.12f, 0.30f}, shade(pal.armor, 0.84f));
    b.add(EnemyMeshKind::Cube, {0.0f, 1.54f, 0.0f}, {0.28f, 0.26f, 0.28f}, pal.plate);
    b.add(EnemyMeshKind::Cube, {0.0f, 1.56f, -0.15f}, {0.22f, 0.07f, 0.03f}, pal.glow, 0.6f);
    b.add(EnemyMeshKind::Cube, {0.0f, 1.68f, 0.02f}, {0.32f, 0.06f, 0.32f}, pal.plate);
    b.add(EnemyMeshKind::Cube, {0.0f, 1.20f, 0.20f}, {0.34f, 0.34f, 0.14f}, pal.plate);
    b.add(EnemyMeshKind::Cube, {-0.26f, 1.18f, -0.06f}, {0.11f, 0.34f, 0.13f}, pal.plate);
    b.add(EnemyMeshKind::Cube, {0.26f, 1.18f, -0.06f}, {0.11f, 0.34f, 0.13f}, pal.plate);
    b.add(EnemyMeshKind::Cube, {0.08f, 1.18f, -0.42f}, {0.08f, 0.10f, 0.46f}, gunBody, 0.0f, true);
    b.add(EnemyMeshKind::Cube, {0.08f, 1.19f, -0.70f}, {0.05f, 0.05f, 0.22f}, pal.armor, 0.0f, true);
    b.add(EnemyMeshKind::Cube, {0.08f, 1.27f, -0.36f}, {0.06f, 0.08f, 0.16f}, pal.glow, 0.35f, true);
    b.add(EnemyMeshKind::Cube, {0.08f, 1.19f, -0.82f}, {0.06f, 0.06f, 0.06f}, pal.glow, 0.75f, true);
}

// —— 自爆 · 自爆体：圆胖躯体 + 危险色腰带 + 双肩燃料罐 + 手持炸弹 + 引信 ——
void buildBomber(Builder& b, const EnemyPalette& pal) {
    const glm::vec3 shell = pal.armor;
    b.add(EnemyMeshKind::Cube, {-0.11f, 0.30f, 0.0f}, {0.16f, 0.60f, 0.18f}, pal.plate);
    b.add(EnemyMeshKind::Cube, {0.11f, 0.30f, 0.0f}, {0.16f, 0.60f, 0.18f}, pal.plate);
    b.add(EnemyMeshKind::Sphere, {0.0f, 0.78f, 0.0f}, {0.66f, 0.62f, 0.60f}, shell);
    b.add(EnemyMeshKind::Cube, {0.0f, 0.78f, 0.0f}, {0.68f, 0.16f, 0.62f}, pal.accent, 0.2f);
    b.add(EnemyMeshKind::Cylinder, {-0.30f, 0.98f, 0.08f}, {0.18f, 0.42f, 0.18f}, pal.plate);
    b.add(EnemyMeshKind::Cylinder, {0.30f, 0.98f, 0.08f}, {0.18f, 0.42f, 0.18f}, pal.plate);
    b.add(EnemyMeshKind::Sphere, {-0.30f, 1.20f, 0.08f}, {0.10f, 0.08f, 0.10f}, pal.glow, 0.5f);
    b.add(EnemyMeshKind::Sphere, {0.30f, 1.20f, 0.08f}, {0.10f, 0.08f, 0.10f}, pal.glow, 0.5f);
    b.add(EnemyMeshKind::Cube, {0.0f, 1.18f, 0.0f}, {0.26f, 0.22f, 0.26f}, pal.armor);
    b.add(EnemyMeshKind::Cube, {0.0f, 1.20f, -0.135f}, {0.20f, 0.06f, 0.03f}, pal.glow, 0.6f);
    b.add(EnemyMeshKind::Cone, {0.0f, 1.33f, 0.0f}, {0.08f, 0.14f, 0.08f}, pal.accent);
    b.add(EnemyMeshKind::Sphere, {0.0f, 1.42f, 0.0f}, {0.07f, 0.07f, 0.07f}, pal.glow, 0.8f);
    b.add(EnemyMeshKind::Cube, {-0.30f, 0.84f, -0.10f}, {0.12f, 0.30f, 0.14f}, pal.plate);
    b.add(EnemyMeshKind::Sphere, {-0.28f, 0.64f, -0.30f}, {0.26f, 0.26f, 0.26f}, shade(pal.plate, 1.1f), 0.0f,
          true);
}

// —— 近战 · 盾卫：重甲 + 塔盾 + 钉头锤 ——
void buildShield(Builder& b, const EnemyPalette& pal) {
    const glm::vec3 dark = shade(pal.plate, 0.9f);
    const glm::vec3 steel = mix3(glm::vec3(0.42f, 0.58f, 0.84f), pal.armor, 0.30f);
    b.add(EnemyMeshKind::Cube, {-0.15f, 0.40f, 0.0f}, {0.20f, 0.80f, 0.24f}, dark);
    b.add(EnemyMeshKind::Cube, {0.15f, 0.40f, 0.0f}, {0.20f, 0.80f, 0.24f}, dark);
    b.add(EnemyMeshKind::Cube, {0.0f, 0.84f, 0.0f}, {0.52f, 0.20f, 0.32f}, dark);
    b.add(EnemyMeshKind::Cube, {0.0f, 1.16f, 0.0f}, {0.60f, 0.46f, 0.40f}, steel);
    b.add(EnemyMeshKind::Cube, {0.0f, 1.18f, -0.225f}, {0.44f, 0.28f, 0.05f}, pal.armor);
    b.add(EnemyMeshKind::Cube, {-0.31f, 1.40f, 0.0f}, {0.16f, 0.16f, 0.34f}, pal.armor);
    b.add(EnemyMeshKind::Cube, {0.31f, 1.40f, 0.0f}, {0.16f, 0.16f, 0.34f}, pal.armor);
    b.add(EnemyMeshKind::Cube, {0.0f, 1.58f, 0.0f}, {0.28f, 0.28f, 0.30f}, steel);
    b.add(EnemyMeshKind::Cube, {0.0f, 1.59f, -0.155f}, {0.20f, 0.05f, 0.03f}, pal.glow, 0.6f);
    b.add(EnemyMeshKind::Cube, {0.0f, 1.74f, 0.0f}, {0.06f, 0.12f, 0.26f}, pal.accent, 0.2f);
    b.add(EnemyMeshKind::Cube, {0.32f, 1.14f, -0.08f}, {0.14f, 0.36f, 0.16f}, dark);
    b.add(EnemyMeshKind::Cube, {0.34f, 0.98f, -0.28f}, {0.06f, 0.30f, 0.06f}, pal.plate, 0.0f, true);
    b.add(EnemyMeshKind::Cube, {0.34f, 1.16f, -0.30f}, {0.16f, 0.18f, 0.16f}, pal.accent, 0.15f, true);
    b.add(EnemyMeshKind::Cone, {0.34f, 1.31f, -0.30f}, {0.10f, 0.14f, 0.10f}, steel, 0.0f, true);
    b.add(EnemyMeshKind::Cube, {-0.06f, 1.12f, -0.36f}, {0.58f, 0.94f, 0.07f}, steel, 0.0f, true);
    b.add(EnemyMeshKind::Cube, {-0.06f, 1.12f, -0.405f}, {0.46f, 0.07f, 0.03f}, pal.accent, 0.2f, true);
    b.add(EnemyMeshKind::Cube, {-0.06f, 1.12f, -0.405f}, {0.07f, 0.50f, 0.03f}, pal.accent, 0.2f, true);
    b.add(EnemyMeshKind::Cube, {-0.06f, 1.57f, -0.36f}, {0.58f, 0.05f, 0.08f}, pal.accent, 0.2f, true);
}

// —— 精英 · 守卫者：披风 + 尖刺肩甲 + 双角盔 + 胸口能量核 + 巨斧 ——
void buildElite(Builder& b, const EnemyPalette& pal) {
    const glm::vec3 darkPlate = shade(pal.plate, 0.92f);
    const glm::vec3 armor = mix3(pal.armor, glm::vec3(0.78f, 0.24f, 0.30f), 0.70f);
    const glm::vec3 steel = mix3(glm::vec3(0.76f, 0.79f, 0.84f), pal.armor, 0.18f);
    b.add(EnemyMeshKind::Cube, {-0.16f, 0.44f, 0.0f}, {0.24f, 0.88f, 0.26f}, darkPlate);
    b.add(EnemyMeshKind::Cube, {0.16f, 0.44f, 0.0f}, {0.24f, 0.88f, 0.26f}, darkPlate);
    b.add(EnemyMeshKind::Cube, {0.0f, 0.94f, 0.0f}, {0.56f, 0.22f, 0.42f}, pal.plate);
    b.add(EnemyMeshKind::Cube, {0.0f, 0.88f, -0.22f}, {0.24f, 0.48f, 0.05f}, pal.accent, 0.15f);
    b.add(EnemyMeshKind::Cube, {0.0f, 1.26f, 0.0f}, {0.62f, 0.54f, 0.44f}, armor);
    b.add(EnemyMeshKind::Cube, {0.0f, 1.30f, -0.235f}, {0.30f, 0.28f, 0.06f}, darkPlate);
    b.add(EnemyMeshKind::Sphere, {0.0f, 1.30f, -0.27f}, {0.14f, 0.14f, 0.08f}, pal.glow, 0.60f);
    b.add(EnemyMeshKind::Cube, {-0.33f, 1.50f, 0.0f}, {0.18f, 0.18f, 0.38f}, armor);
    b.add(EnemyMeshKind::Cube, {0.33f, 1.50f, 0.0f}, {0.18f, 0.18f, 0.38f}, armor);
    b.add(EnemyMeshKind::Cone, {-0.37f, 1.64f, 0.0f}, {0.10f, 0.20f, 0.10f}, pal.accent, 0.2f, false, -18.0f);
    b.add(EnemyMeshKind::Cone, {0.37f, 1.64f, 0.0f}, {0.10f, 0.20f, 0.10f}, pal.accent, 0.2f, false, 18.0f);
    b.add(EnemyMeshKind::Cube, {0.0f, 1.68f, 0.0f}, {0.30f, 0.30f, 0.30f}, armor);
    b.add(EnemyMeshKind::Cube, {0.0f, 1.69f, -0.16f}, {0.22f, 0.06f, 0.03f}, pal.glow, 0.6f);
    b.add(EnemyMeshKind::Cone, {-0.18f, 1.92f, 0.0f}, {0.09f, 0.26f, 0.09f}, pal.accent, 0.15f, false, -20.0f);
    b.add(EnemyMeshKind::Cone, {0.18f, 1.92f, 0.0f}, {0.09f, 0.26f, 0.09f}, pal.accent, 0.15f, false, 20.0f);
    b.add(EnemyMeshKind::Cube, {0.0f, 1.24f, 0.30f}, {0.60f, 0.86f, 0.06f}, shade(pal.plate, 0.8f));
    b.add(EnemyMeshKind::Cube, {0.0f, 1.62f, 0.28f}, {0.64f, 0.08f, 0.10f}, pal.accent, 0.15f);
    b.add(EnemyMeshKind::Cube, {0.46f, 1.12f, -0.40f}, {0.10f, 1.05f, 0.10f},
          mix3(pal.accent, pal.plate, 0.45f), 0.0f, true, 10.0f);
    b.add(EnemyMeshKind::Cube, {0.46f, 1.62f, -0.45f}, {0.32f, 0.30f, 0.09f}, steel, 0.0f, true, 10.0f);
    b.add(EnemyMeshKind::Cube, {0.46f, 1.62f, -0.50f}, {0.28f, 0.24f, 0.03f}, pal.glow, 0.3f, true, 10.0f);
    b.add(EnemyMeshKind::Cube, {0.46f, 1.62f, -0.365f}, {0.10f, 0.14f, 0.10f}, pal.accent, 0.2f, true, 10.0f);
}

// —— 首领 · 熔炉之核：漆黑巨躯 + 熔炉核心 + 大头冠 + 巨型拳套 + 排气塔 ——
void buildBoss(Builder& b, const EnemyPalette& pal) {
    const glm::vec3 iron = mix3(pal.plate, glm::vec3(0.24f, 0.22f, 0.24f), 0.5f);
    const glm::vec3 ironDark = mix3(pal.plate, glm::vec3(0.10f, 0.09f, 0.11f), 0.55f);
    const glm::vec3 armor = mix3(iron, pal.armor, 0.40f);
    b.add(EnemyMeshKind::Cube, {-0.26f, 0.46f, 0.0f}, {0.34f, 0.92f, 0.38f}, ironDark);
    b.add(EnemyMeshKind::Cube, {0.26f, 0.46f, 0.0f}, {0.34f, 0.92f, 0.38f}, ironDark);
    b.add(EnemyMeshKind::Cube, {0.0f, 0.96f, 0.0f}, {0.78f, 0.26f, 0.52f}, iron);
    b.add(EnemyMeshKind::Cube, {0.0f, 1.34f, 0.0f}, {0.84f, 0.62f, 0.56f}, armor);
    b.add(EnemyMeshKind::Cube, {0.0f, 1.34f, -0.30f}, {0.52f, 0.50f, 0.10f}, ironDark);
    b.add(EnemyMeshKind::Sphere, {0.0f, 1.34f, -0.37f}, {0.22f, 0.22f, 0.10f}, pal.glow, 0.55f);
    b.add(EnemyMeshKind::Cube, {0.0f, 1.64f, -0.33f}, {0.40f, 0.06f, 0.06f}, pal.accent, 0.35f);
    b.add(EnemyMeshKind::Cube, {0.0f, 1.04f, -0.33f}, {0.40f, 0.06f, 0.06f}, pal.accent, 0.35f);
    b.add(EnemyMeshKind::Cube, {-0.38f, 1.58f, 0.0f}, {0.24f, 0.20f, 0.52f}, armor);
    b.add(EnemyMeshKind::Cube, {0.38f, 1.58f, 0.0f}, {0.24f, 0.20f, 0.52f}, armor);
    b.add(EnemyMeshKind::Cube, {-0.38f, 1.44f, 0.0f}, {0.26f, 0.08f, 0.54f}, pal.accent, 0.25f);
    b.add(EnemyMeshKind::Cube, {0.38f, 1.44f, 0.0f}, {0.26f, 0.08f, 0.54f}, pal.accent, 0.25f);
    b.add(EnemyMeshKind::Cone, {-0.38f, 1.78f, 0.0f}, {0.11f, 0.22f, 0.11f}, pal.accent, 0.3f, false, -25.0f);
    b.add(EnemyMeshKind::Cone, {0.38f, 1.78f, 0.0f}, {0.11f, 0.22f, 0.11f}, pal.accent, 0.3f, false, 25.0f);
    b.add(EnemyMeshKind::Cube, {0.0f, 1.76f, 0.0f}, {0.40f, 0.34f, 0.38f}, iron);
    b.add(EnemyMeshKind::Cube, {0.0f, 1.77f, -0.20f}, {0.30f, 0.08f, 0.03f}, pal.glow, 0.4f);
    b.add(EnemyMeshKind::Cone, {-0.19f, 2.02f, 0.0f}, {0.10f, 0.28f, 0.10f}, pal.accent, 0.3f, false, -18.0f);
    b.add(EnemyMeshKind::Cone, {0.19f, 2.02f, 0.0f}, {0.10f, 0.28f, 0.10f}, pal.accent, 0.3f, false, 18.0f);
    b.add(EnemyMeshKind::Cube, {-0.40f, 1.26f, -0.10f}, {0.20f, 0.60f, 0.24f}, iron);
    b.add(EnemyMeshKind::Cube, {0.40f, 1.26f, -0.10f}, {0.20f, 0.60f, 0.24f}, iron);
    b.add(EnemyMeshKind::Cube, {-0.38f, 0.90f, -0.16f}, {0.24f, 0.26f, 0.26f}, armor);
    b.add(EnemyMeshKind::Cube, {0.38f, 0.90f, -0.16f}, {0.24f, 0.26f, 0.26f}, armor);
    b.add(EnemyMeshKind::Cylinder, {-0.22f, 1.74f, 0.34f}, {0.18f, 0.52f, 0.18f}, ironDark);
    b.add(EnemyMeshKind::Cylinder, {0.22f, 1.74f, 0.34f}, {0.18f, 0.52f, 0.18f}, ironDark);
}

EnemyModel buildModel(EnemyType type, LevelTheme theme) {
    EnemyPalette pal = enemyPalette(type, theme);
    Builder b(type, theme);
    switch (type) {
        case EnemyType::Grunt:   buildGrunt(b, pal); break;
        case EnemyType::Shooter: buildShooter(b, pal); break;
        case EnemyType::Bomber:  buildBomber(b, pal); break;
        case EnemyType::Shield:  buildShield(b, pal); break;
        case EnemyType::Elite:   buildElite(b, pal); break;
        case EnemyType::Boss:    buildBoss(b, pal); break;
        default:                 buildGrunt(b, pal); break;
    }
    b.finish();
    return b.model;
}

int themeIndex(LevelTheme theme) {
    return std::clamp(static_cast<int>(theme), 0, static_cast<int>(LevelTheme::Count) - 1);
}

int typeIndex(EnemyType type) {
    return std::clamp(static_cast<int>(type), 0, static_cast<int>(EnemyType::Count) - 1);
}

} // namespace

EnemyPalette enemyPalette(EnemyType type, LevelTheme theme) {
    const ThemeColors c = themeColors(theme);
    EnemyPalette p;
    p.armor = c.armor;
    p.plate = c.plate;
    p.accent = c.accent;
    p.glow = c.glow;

    switch (type) {
        case EnemyType::Grunt:
            // 近战：按玩家参考图（大头 / 橙腹 / 白拳套）造型，见 buildGrunt
            p.armor = mix3(glm::vec3(0.46f, 0.14f, 0.10f), c.armor, 0.28f);
            p.plate = mix3(glm::vec3(0.22f, 0.23f, 0.26f), c.plate, 0.30f);
            break;
        case EnemyType::Shooter:
            // 远程轻装：琥珀布甲 + 深色战术背心 / 背包
            p.armor = mix3(glm::vec3(0.58f, 0.36f, 0.06f), c.armor, 0.22f);
            p.plate = mix3(glm::vec3(0.26f, 0.28f, 0.24f), c.plate, 0.30f);
            break;
        case EnemyType::Bomber:
            // 自爆体：暗紫壳体 + 高饱和危险色腰带 / 燃料罐
            p.armor = mix3(glm::vec3(0.32f, 0.12f, 0.44f), c.armor, 0.22f);
            p.plate = mix3(glm::vec3(0.22f, 0.20f, 0.26f), c.plate, 0.30f);
            p.accent = mix3(glm::vec3(0.98f, 0.74f, 0.14f), c.accent, 0.40f);
            break;
        case EnemyType::Shield:
            // 盾卫：冷钢蓝重甲，和突袭体区分开
            p.armor = mix3(glm::vec3(0.14f, 0.28f, 0.56f), c.armor, 0.28f);
            p.plate = mix3(glm::vec3(0.20f, 0.22f, 0.28f), c.plate, 0.30f);
            break;
        case EnemyType::Elite:
            // 精英：暗红甲片 + 关卡强调色，剪影更大更凶
            p.armor = mix3(glm::vec3(0.52f, 0.06f, 0.10f), c.armor, 0.20f);
            p.plate = mix3(glm::vec3(0.18f, 0.14f, 0.16f), c.plate, 0.30f);
            p.accent = mix3(glm::vec3(1.00f, 0.78f, 0.30f), c.accent, 0.45f);
            p.glow = mix3(glm::vec3(1.00f, 0.55f, 0.22f), c.glow, 0.45f);
            break;
        case EnemyType::Boss:
            // 首领：近黑铁躯（带关卡色）+ 关卡发光核心，强调色只做熔炉缝隙 / 头冠
            p.armor = mix3(glm::vec3(0.18f, 0.16f, 0.17f), c.armor, 0.28f);
            p.plate = mix3(glm::vec3(0.10f, 0.09f, 0.11f), c.plate, 0.30f);
            p.accent = mix3(glm::vec3(0.98f, 0.45f, 0.15f), c.accent, 0.55f);
            break;
        default:
            break;
    }
    return p;
}

const EnemyModel& enemyModelTemplate(EnemyType type, LevelTheme theme) {
    static const std::vector<EnemyModel> kModels = [] {
        std::vector<EnemyModel> v;
        v.reserve(static_cast<size_t>(LevelTheme::Count) * static_cast<size_t>(EnemyType::Count));
        for (int t = 0; t < static_cast<int>(LevelTheme::Count); ++t) {
            for (int e = 0; e < static_cast<int>(EnemyType::Count); ++e) {
                v.push_back(buildModel(static_cast<EnemyType>(e), static_cast<LevelTheme>(t)));
            }
        }
        return v;
    }();
    const size_t idx = static_cast<size_t>(themeIndex(theme)) * static_cast<size_t>(EnemyType::Count) +
                       static_cast<size_t>(typeIndex(type));
    return kModels[idx];
}

const EnemyModel& eliteDecorationOverlay(LevelTheme theme) {
    static const std::vector<EnemyModel> kOverlays = [] {
        std::vector<EnemyModel> v;
        v.reserve(static_cast<size_t>(LevelTheme::Count));
        for (int t = 0; t < static_cast<int>(LevelTheme::Count); ++t) {
            const LevelTheme th = static_cast<LevelTheme>(t);
            Builder b(EnemyType::Elite, th);
            buildEliteArmor(b, th);
            b.finish();
            v.push_back(b.model);
        }
        return v;
    }();
    const size_t idx = static_cast<size_t>(themeIndex(theme));
    return kOverlays[idx];
}

const char* enemyThemeName(LevelTheme theme) {
    switch (theme) {
        case LevelTheme::City: return "街区";
        case LevelTheme::Lab: return "实验室";
        case LevelTheme::Courtyard: return "庭院";
        case LevelTheme::Marsh: return "雾沼";
        default: break;
    }
    return "街区";
}

const char* enemyModelStyleName(EnemyType type) {
    switch (type) {
        case EnemyType::Grunt:   return "近战·大头巨躯拳套";
        case EnemyType::Shooter: return "远程轻装·长枪护目镜";
        case EnemyType::Bomber:  return "自爆体·燃料罐炸弹";
        case EnemyType::Shield:  return "近战重甲·塔盾钉锤";
        case EnemyType::Elite:   return "精英·披风双角巨斧";
        case EnemyType::Boss:    return "首领·熔炉核心巨躯";
        default: break;
    }
    return "未知";
}

} // namespace kese
