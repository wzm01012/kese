#include "game/AlchemyLab.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

namespace kese {
namespace {

constexpr float kPi = 3.14159265358979f;
const Mesh* meshForKind(int kind);   // 定义在下方（渲染期才解析 GL 网格）

// —— 调色板（参考图：暗紫红砖墙、铜、黄铜、粉/青/紫/琥珀药水）——
// 墙体基色压暗，让发光药水/烛火成为画面亮点，接近参考图的暗调氛围。
const glm::vec4 kStoneDark(0.145f, 0.10f, 0.135f, 1.0f);
const glm::vec4 kStoneFloor(0.17f, 0.12f, 0.15f, 1.0f);
const glm::vec4 kStoneGroove(0.075f, 0.055f, 0.085f, 1.0f);
const glm::vec4 kWallBack(0.245f, 0.15f, 0.20f, 1.0f);
const glm::vec4 kWallSide(0.205f, 0.135f, 0.185f, 1.0f);
const glm::vec4 kWallSouth(0.185f, 0.125f, 0.17f, 1.0f);
const glm::vec4 kStoneTrim(0.265f, 0.18f, 0.22f, 1.0f);
const glm::vec4 kStoneLight(0.315f, 0.22f, 0.25f, 1.0f);
const glm::vec4 kRecessDark(0.085f, 0.058f, 0.105f, 1.0f);
const glm::vec4 kWoodDark(0.17f, 0.095f, 0.062f, 1.0f);
const glm::vec4 kWoodMid(0.30f, 0.17f, 0.09f, 1.0f);
const glm::vec4 kWoodPale(0.38f, 0.235f, 0.12f, 1.0f);
const glm::vec4 kCopper(0.38f, 0.145f, 0.078f, 1.0f);
const glm::vec4 kCopperBright(0.62f, 0.235f, 0.115f, 1.0f);
const glm::vec4 kBrass(0.62f, 0.385f, 0.135f, 1.0f);
const glm::vec4 kBrassDark(0.38f, 0.22f, 0.09f, 1.0f);
const glm::vec4 kIron(0.125f, 0.115f, 0.15f, 1.0f);
const glm::vec4 kGlassLavender(0.52f, 0.40f, 0.72f, 1.0f);
const glm::vec4 kWax(0.86f, 0.77f, 0.56f, 1.0f);
const glm::vec4 kHosePink(0.72f, 0.20f, 0.46f, 1.0f);

const glm::vec3 kLiquidPink(0.92f, 0.19f, 0.53f);
const glm::vec3 kLiquidCyan(0.10f, 0.63f, 0.80f);
const glm::vec3 kLiquidPurple(0.50f, 0.27f, 0.90f);
const glm::vec3 kLiquidAmber(0.98f, 0.46f, 0.11f);
const glm::vec3 kLiquidTeal(0.16f, 0.80f, 0.70f);
const glm::vec3 kGlassPink(0.80f, 0.55f, 0.86f);
const glm::vec3 kGlassCyan(0.50f, 0.76f, 0.90f);

const glm::vec3 kBottlePink(0.96f, 0.30f, 0.62f);
const glm::vec3 kBottleCyan(0.22f, 0.80f, 0.88f);
const glm::vec3 kBottleAmber(1.0f, 0.60f, 0.22f);
const glm::vec3 kBottlePurple(0.63f, 0.42f, 0.96f);
const glm::vec3 kBottleTeal(0.30f, 0.86f, 0.68f);

glm::mat4 boxMat(const glm::vec3& center, const glm::vec3& size) {
    return glm::translate(glm::mat4(1.0f), center) * glm::scale(glm::mat4(1.0f), size);
}

// 把本地 +Y 轴对齐到 a→b 的圆柱矩阵（圆柱网格：直径 1、高 1、轴向 Y）
glm::mat4 alignYMat(const glm::vec3& a, const glm::vec3& b, float diameter) {
    const glm::vec3 d = b - a;
    const float len = glm::length(d);
    if (len < 1.0e-5f) return glm::mat4(1.0f);
    const glm::vec3 y = d / len;
    const glm::vec3 ref = std::abs(y.y) > 0.99f ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::vec3 x = glm::normalize(glm::cross(ref, y));
    const glm::vec3 z = glm::cross(x, y);
    glm::mat4 rot(1.0f);
    rot[0] = glm::vec4(x, 0.0f);
    rot[1] = glm::vec4(y, 0.0f);
    rot[2] = glm::vec4(z, 0.0f);
    return glm::translate(glm::mat4(1.0f), (a + b) * 0.5f) * rot *
           glm::scale(glm::mat4(1.0f), glm::vec3(diameter, len, diameter));
}

// 立方体沿 a→b 的细杆矩阵（用于电弧）
glm::mat4 segmentMat(const glm::vec3& a, const glm::vec3& b, float thickness) {
    const glm::vec3 d = b - a;
    const float len = glm::length(d);
    if (len < 1.0e-5f) return glm::mat4(1.0f);
    const glm::vec3 z = d / len;
    const glm::vec3 up = std::abs(z.y) > 0.99f ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::vec3 x = glm::normalize(glm::cross(up, z));
    const glm::vec3 y = glm::cross(z, x);
    glm::mat4 rot(1.0f);
    rot[0] = glm::vec4(x, 0.0f);
    rot[1] = glm::vec4(y, 0.0f);
    rot[2] = glm::vec4(z, 0.0f);
    return glm::translate(glm::mat4(1.0f), (a + b) * 0.5f) * rot *
           glm::scale(glm::mat4(1.0f), glm::vec3(thickness, thickness, len));
}

// Catmull-Rom 采样（软管用）
glm::vec3 catmullRom(const glm::vec3& p0, const glm::vec3& p1, const glm::vec3& p2, const glm::vec3& p3,
                     float t) {
    const float t2 = t * t;
    const float t3 = t2 * t;
    return 0.5f * ((2.0f * p1) + (-p0 + p2) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 +
                   (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t3);
}

} // namespace

void AlchemyLab::build(const GameParams& params) {
    mPieces.clear();
    mSolids.clear();
    mVats.clear();
    mCandles.clear();
    mPools.clear();
    mShafts.clear();
    mCauldrons.clear();
    mSpawns.clear();

    mWidth = 48.0f;
    mDepth = 34.0f;
    mHeight = 11.5f;
    // 房间尺寸参数热重载：实验室几何按原生尺寸编写，输出时整体缩放（默认参数下为 1）
    mScale = glm::vec3(glm::clamp(params.roomWidth, 12.0f, 90.0f) / mWidth,
                       glm::clamp(params.roomHeight, 3.0f, 24.0f) / mHeight,
                       glm::clamp(params.roomDepth, 12.0f, 90.0f) / mDepth);
    mScaleMat = glm::scale(glm::mat4(1.0f), mScale);
    mPlayerSpawn = glm::vec3(0.0f, 0.0f, 15.2f);
    mSpawns = {
        glm::vec3(-20.8f, 0.0f, -6.5f),
        glm::vec3(20.8f, 0.0f, -6.5f),
        glm::vec3(-19.6f, 0.0f, 9.8f),
        glm::vec3(19.6f, 0.0f, 9.8f),
    };

    buildShell(params);
    buildWalls();
    buildSideAlcoves();
    buildApparatus();
    buildFurniture();
    buildCeiling();
}

glm::vec3 AlchemyLab::spawn(int index) const {
    if (mSpawns.empty()) return glm::vec3(0.0f);
    const int n = static_cast<int>(mSpawns.size());
    const glm::vec3 p = mSpawns[static_cast<size_t>(((index % n) + n) % n)];
    return glm::vec3(p.x * mScale.x, 0.0f, p.z * mScale.z);
}

void AlchemyLab::collectSolids(std::vector<Aabb>& out) const {
    out.reserve(out.size() + mSolids.size());
    for (const Aabb& box : mSolids) {
        Aabb scaled;
        scaled.min = box.min * mScale;
        scaled.max = box.max * mScale;
        out.push_back(scaled);
    }
}

void AlchemyLab::buildRenderObjects(std::vector<RenderObject>& opaque, std::vector<RenderObject>& transparent,
                                    float time, const glm::vec3& cameraPos) const {
    const size_t opaqueBegin = opaque.size();
    const size_t transparentBegin = transparent.size();

    opaque.reserve(opaque.size() + mPieces.size() + 96);
    for (const Piece& piece : mPieces) {
        RenderObject obj;
        obj.mesh = meshForKind(piece.mesh);
        obj.model = piece.model;
        obj.color = piece.color;
        obj.emissive = piece.emissive;
        obj.specular = piece.specular;
        obj.castShadow = piece.castShadow;
        opaque.push_back(obj);
    }
    // 动态特效按原生尺寸生成（相机位置先逆缩放回实验室空间）
    const glm::vec3 localCam = glm::vec3(glm::inverse(mScaleMat) * glm::vec4(cameraPos, 1.0f));
    emitVats(opaque, transparent, time, localCam);
    emitCandles(opaque, transparent, time);
    emitCauldrons(opaque, transparent, time);
    emitPools(transparent, time);
    emitShafts(transparent);
    emitRune(transparent, time);
    emitParticles(transparent, time);

    for (size_t i = opaqueBegin; i < opaque.size(); ++i) opaque[i].model = mScaleMat * opaque[i].model;
    for (size_t i = transparentBegin; i < transparent.size(); ++i) transparent[i].model = mScaleMat * transparent[i].model;
}

// ============================================================================
// 构建辅助
// ============================================================================

namespace {

// 延迟解析 GL 网格：--verify 等无 GL 上下文的自检路径只构建数据，不会创建 VAO/VBO
const Mesh* meshForKind(int kind) {
    switch (kind) {
    case 1: return &prims::cylinder();
    case 2: return &prims::sphere();
    case 3: return &prims::cone();
    case 4: return &prims::torus();
    default: return &prims::cube();
    }
}

} // namespace

void AlchemyLab::addBox(const glm::vec3& center, const glm::vec3& size, const glm::vec4& color,
                        bool castShadow, float specular, float emissive) {
    mPieces.push_back({0, boxMat(center, size), color, specular, emissive, castShadow});
}

void AlchemyLab::addBoxYaw(const glm::vec3& center, const glm::vec3& size, float yawDeg, const glm::vec4& color,
                           bool castShadow, float specular, float emissive) {
    glm::mat4 m = glm::translate(glm::mat4(1.0f), center);
    m = glm::rotate(m, glm::radians(yawDeg), glm::vec3(0.0f, 1.0f, 0.0f));
    m = glm::scale(m, size);
    mPieces.push_back({0, m, color, specular, emissive, castShadow});
}

void AlchemyLab::addBoxRotZ(const glm::vec3& center, const glm::vec3& size, float rotZDeg, const glm::vec4& color,
                            bool castShadow, float specular, float emissive) {
    glm::mat4 m = glm::translate(glm::mat4(1.0f), center);
    m = glm::rotate(m, glm::radians(rotZDeg), glm::vec3(0.0f, 0.0f, 1.0f));
    m = glm::scale(m, size);
    mPieces.push_back({0, m, color, specular, emissive, castShadow});
}

void AlchemyLab::addCylinder(const glm::vec3& center, float diameter, float height, const glm::vec4& color,
                             bool castShadow, float specular, float emissive) {
    mPieces.push_back({1, boxMat(center, glm::vec3(diameter, height, diameter)), color, specular,
                       emissive, castShadow});
}

void AlchemyLab::addSphere(const glm::vec3& center, const glm::vec3& diameterXYZ, const glm::vec4& color,
                           bool castShadow, float specular, float emissive) {
    mPieces.push_back({2, boxMat(center, diameterXYZ), color, specular, emissive, castShadow});
}

void AlchemyLab::addDiscZ(const glm::vec3& center, float diameter, float thickness, const glm::vec4& color,
                          bool castShadow, float specular, float emissive) {
    glm::mat4 m = glm::translate(glm::mat4(1.0f), center);
    m = glm::rotate(m, glm::radians(90.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    m = glm::scale(m, glm::vec3(diameter, thickness, diameter));
    mPieces.push_back({1, m, color, specular, emissive, castShadow});
}

void AlchemyLab::addDiscX(const glm::vec3& center, float diameter, float thickness, const glm::vec4& color,
                          bool castShadow, float specular, float emissive) {
    glm::mat4 m = glm::translate(glm::mat4(1.0f), center);
    m = glm::rotate(m, glm::radians(90.0f), glm::vec3(0.0f, 0.0f, 1.0f));
    m = glm::scale(m, glm::vec3(diameter, thickness, diameter));
    mPieces.push_back({1, m, color, specular, emissive, castShadow});
}

void AlchemyLab::addTorus(const glm::vec3& center, float diameter, float flatY, const glm::vec3& rotDeg,
                          const glm::vec4& color, bool castShadow, float specular, float emissive) {
    glm::mat4 m = glm::translate(glm::mat4(1.0f), center);
    m = glm::rotate(m, glm::radians(rotDeg.x), glm::vec3(1.0f, 0.0f, 0.0f));
    m = glm::rotate(m, glm::radians(rotDeg.y), glm::vec3(0.0f, 1.0f, 0.0f));
    m = glm::rotate(m, glm::radians(rotDeg.z), glm::vec3(0.0f, 0.0f, 1.0f));
    m = glm::scale(m, glm::vec3(diameter, diameter * flatY, diameter));
    mPieces.push_back({4, m, color, specular, emissive, castShadow});
}

void AlchemyLab::addPipe(const glm::vec3& a, const glm::vec3& b, float diameter, const glm::vec4& color,
                         bool castShadow, float specular, float emissive) {
    mPieces.push_back({1, alignYMat(a, b, diameter), color, specular, emissive, castShadow});
}

void AlchemyLab::addPipePath(const std::vector<glm::vec3>& pts, float diameter, const glm::vec4& color,
                             bool castShadow, float specular, float emissive) {
    for (size_t i = 0; i + 1 < pts.size(); ++i) {
        addPipe(pts[i], pts[i + 1], diameter, color, castShadow, specular, emissive);
    }
    for (size_t i = 1; i + 1 < pts.size(); ++i) {
        addSphere(pts[i], glm::vec3(diameter), color, castShadow, specular, emissive);
    }
}

void AlchemyLab::addHose(const std::vector<glm::vec3>& ctrl, float diameter, const glm::vec4& color,
                         float specular) {
    if (ctrl.size() < 2) return;
    std::vector<glm::vec3> pts;
    const int perSpan = 3;
    for (size_t i = 0; i + 1 < ctrl.size(); ++i) {
        const glm::vec3& p0 = ctrl[i == 0 ? 0 : i - 1];
        const glm::vec3& p1 = ctrl[i];
        const glm::vec3& p2 = ctrl[i + 1];
        const glm::vec3& p3 = ctrl[i + 2 < ctrl.size() ? i + 2 : ctrl.size() - 1];
        for (int s = 0; s < perSpan; ++s) {
            pts.push_back(catmullRom(p0, p1, p2, p3, static_cast<float>(s) / perSpan));
        }
    }
    pts.push_back(ctrl.back());
    // 只在控制点加球形接头，避免每一小段都鼓成“糖葫芦”
    for (size_t i = 0; i + 1 < pts.size(); ++i) {
        addPipe(pts[i], pts[i + 1], diameter, color, false, specular);
    }
    for (size_t i = 0; i < ctrl.size(); ++i) {
        addSphere(ctrl[i], glm::vec3(diameter), color, false, specular);
    }
}

void AlchemyLab::addSolidBox(const glm::vec3& center, const glm::vec3& size) {
    mSolids.push_back({center - size * 0.5f, center + size * 0.5f});
}

void AlchemyLab::addPool(const glm::vec3& pos, float radius, const glm::vec3& color, float alpha, bool vertical) {
    mPools.push_back({pos, radius, color, alpha, vertical, static_cast<float>(mPools.size()) * 0.7f});
}

void AlchemyLab::addVat(const glm::vec3& center, float radius, const glm::vec3& liquid, const glm::vec3& glass,
                        bool lightning, bool swirl) {
    Vat v;
    v.center = center;
    v.radius = radius;
    v.liquid = liquid;
    v.glass = glass;
    v.phase = static_cast<float>(mVats.size()) * 0.23f;
    v.lightning = lightning;
    v.swirl = swirl;
    mVats.push_back(v);
}

void AlchemyLab::addBottle(const glm::vec3& base, float height, float width, const glm::vec3& glow, float emissive) {
    const glm::vec4 body(glow, 1.0f);
    addBox(base + glm::vec3(0.0f, height * 0.45f, 0.0f), glm::vec3(width, height * 0.9f, width), body, false, 0.8f,
           emissive);
    addBox(base + glm::vec3(0.0f, height * 0.99f, 0.0f), glm::vec3(width * 0.45f, height * 0.22f, width * 0.45f),
           glm::vec4(glow * 1.08f, 1.0f), false, 0.85f, emissive * 1.15f);
    addBox(base + glm::vec3(0.0f, height * 1.17f, 0.0f), glm::vec3(width * 0.52f, height * 0.12f, width * 0.52f),
           kWoodMid, false, 0.2f, 0.0f);
}

void AlchemyLab::addRoundFlask(const glm::vec3& base, float radius, const glm::vec3& glow, float emissive) {
    addSphere(base + glm::vec3(0.0f, radius, 0.0f), glm::vec3(radius * 2.0f), glm::vec4(glow, 1.0f), false, 0.85f,
              emissive);
    addCylinder(base + glm::vec3(0.0f, radius * 1.95f, 0.0f), radius * 0.62f, radius * 0.95f,
                glm::vec4(glow * 0.9f + glm::vec3(0.08f), 1.0f), false, 0.85f, emissive * 0.9f);
    addCylinder(base + glm::vec3(0.0f, radius * 2.48f, 0.0f), radius * 0.52f, radius * 0.16f, kBrassDark, false, 0.5f,
                0.05f);
}

void AlchemyLab::addCandle(const glm::vec3& base, float height, float scale) {
    addCylinder(base + glm::vec3(0.0f, height * 0.5f, 0.0f), 0.09f * scale, height, kWax, false, 0.2f, 0.08f);
    Candle c;
    c.tip = base + glm::vec3(0.0f, height, 0.0f);
    c.scale = scale;
    c.phase = static_cast<float>(mCandles.size()) * 0.173f;
    mCandles.push_back(c);
}

void AlchemyLab::addCrate(const glm::vec3& center, const glm::vec3& size, float yawDeg) {
    addBoxYaw(center, size, yawDeg, kWoodMid, true, 0.25f, 0.0f);
    addBoxYaw(center + glm::vec3(0.0f, size.y * 0.34f, 0.0f), glm::vec3(size.x + 0.05f, size.y * 0.12f, size.z + 0.05f),
              yawDeg, kWoodDark, false, 0.25f, 0.0f);
    addBoxYaw(center - glm::vec3(0.0f, size.y * 0.34f, 0.0f), glm::vec3(size.x + 0.05f, size.y * 0.12f, size.z + 0.05f),
              yawDeg, kWoodDark, false, 0.25f, 0.0f);
}

void AlchemyLab::addBarrel(const glm::vec3& base, float diameter, float height) {
    addCylinder(base + glm::vec3(0.0f, height * 0.5f, 0.0f), diameter, height, kWoodMid, true, 0.25f, 0.0f);
    addTorus(base + glm::vec3(0.0f, height * 0.22f, 0.0f), diameter * 1.02f, 0.9f, glm::vec3(0.0f),
             kIron, false, 0.5f, 0.0f);
    addTorus(base + glm::vec3(0.0f, height * 0.78f, 0.0f), diameter * 1.02f, 0.9f, glm::vec3(0.0f),
             kIron, false, 0.5f, 0.0f);
}

// ============================================================================
// 外壳：地面 / 天花 / 四面墙
// ============================================================================

void AlchemyLab::buildShell(const GameParams& params) {
    const float W = mWidth;
    const float D = mDepth;
    const float H = mHeight;
    const float wallT = 0.8f;

    // 地面
    addBox(glm::vec3(0.0f, -0.5f, 0.0f), glm::vec3(W, 1.0f, D), kStoneFloor, false, 0.16f, 0.0f);
    addSolidBox(glm::vec3(0.0f, -0.5f, 0.0f), glm::vec3(W, 1.0f, D));

    // 地面石缝（长条凹槽，交代尺度，比整块铺砖省绘制调用）
    for (int i = -3; i <= 3; ++i) {
        if (i == 0) continue;
        const float z = static_cast<float>(i) * 4.4f;
        addBox(glm::vec3(0.0f, 0.008f, z), glm::vec3(W - 0.2f, 0.016f, 0.085f), kStoneGroove, false, 0.05f, 0.0f);
    }
    for (int i = -5; i <= 5; ++i) {
        if (i == 0) continue;
        const float x = static_cast<float>(i) * 4.0f;
        addBox(glm::vec3(x, 0.008f, 0.0f), glm::vec3(0.085f, 0.016f, D - 0.2f), kStoneGroove, false, 0.05f, 0.0f);
    }

    // 天花板（基色跟随参数面板）
    const glm::vec4 ceiling(glm::vec3(params.ceilingColor), 1.0f);
    addBox(glm::vec3(0.0f, H + 0.5f, 0.0f), glm::vec3(W, 1.0f, D), ceiling, false, 0.1f, 0.0f);
    addSolidBox(glm::vec3(0.0f, H + 0.5f, 0.0f), glm::vec3(W, 1.0f, D));

    // 四面墙（不投影，否则室内全黑）
    addBox(glm::vec3(0.0f, H * 0.5f, -D * 0.5f - wallT * 0.5f), glm::vec3(W + wallT * 2.0f, H, wallT), kWallBack,
           false, 0.22f, 0.0f);
    addSolidBox(glm::vec3(0.0f, H * 0.5f, -D * 0.5f - wallT * 0.5f), glm::vec3(W + wallT * 2.0f, H, wallT));

    addBox(glm::vec3(0.0f, H * 0.5f, D * 0.5f + wallT * 0.5f), glm::vec3(W + wallT * 2.0f, H, wallT), kWallSouth,
           false, 0.22f, 0.0f);
    addSolidBox(glm::vec3(0.0f, H * 0.5f, D * 0.5f + wallT * 0.5f), glm::vec3(W + wallT * 2.0f, H, wallT));

    addBox(glm::vec3(-W * 0.5f - wallT * 0.5f, H * 0.5f, 0.0f), glm::vec3(wallT, H, D), kWallSide, false, 0.22f, 0.0f);
    addSolidBox(glm::vec3(-W * 0.5f - wallT * 0.5f, H * 0.5f, 0.0f), glm::vec3(wallT, H, D));

    addBox(glm::vec3(W * 0.5f + wallT * 0.5f, H * 0.5f, 0.0f), glm::vec3(wallT, H, D), kWallSide, false, 0.22f, 0.0f);
    addSolidBox(glm::vec3(W * 0.5f + wallT * 0.5f, H * 0.5f, 0.0f), glm::vec3(wallT, H, D));
}

// ============================================================================
// 墙面装饰：后墙壁柱/腰线/大圆盘，前墙大门
// ============================================================================

void AlchemyLab::buildWalls() {
    const float W = mWidth;
    const float D = mDepth;
    const float H = mHeight;

    // —— 后墙（z=-17）：三道石腰线 + 顶部檐口 ——
    const float backFace = -D * 0.5f;   // -17
    for (float y : {1.15f, 4.35f, 8.45f}) {
        addBox(glm::vec3(0.0f, y, backFace + 0.085f), glm::vec3(W - 0.6f, 0.26f, 0.17f), kStoneTrim, false, 0.2f, 0.0f);
    }
    addBox(glm::vec3(0.0f, H - 0.32f, backFace + 0.18f), glm::vec3(W, 0.5f, 0.36f), kStoneTrim, false, 0.2f, 0.0f);

    // 后墙壁柱
    for (float x : {-22.2f, -16.8f, -6.1f, 6.1f, 16.8f, 22.2f}) {
        addBox(glm::vec3(x, H * 0.5f, backFace + 0.30f), glm::vec3(0.95f, H, 0.58f), kStoneTrim, false, 0.22f, 0.0f);
        addBox(glm::vec3(x, 0.42f, backFace + 0.38f), glm::vec3(1.25f, 0.84f, 0.78f), kStoneLight, false, 0.22f, 0.0f);
        addBox(glm::vec3(x, H - 0.42f, backFace + 0.40f), glm::vec3(1.30f, 0.72f, 0.82f), kStoneLight, false, 0.22f, 0.0f);
        addBox(glm::vec3(x, 4.35f, backFace + 0.34f), glm::vec3(1.06f, 0.24f, 0.66f), kBrass, false, 0.6f, 0.05f);
        addBox(glm::vec3(x, 8.45f, backFace + 0.34f), glm::vec3(1.06f, 0.24f, 0.66f), kBrass, false, 0.6f, 0.05f);
    }

    // 中央主反应球背后的大圆盘（黄铜外环 + 深色内盘 + 螺栓）
    const glm::vec3 discC(0.0f, 6.05f, backFace + 0.12f);
    addDiscZ(discC, 9.6f, 0.16f, kBrass, false, 0.65f, 0.06f);
    addDiscZ(glm::vec3(0.0f, 6.05f, backFace + 0.18f), 8.8f, 0.12f, kRecessDark, false, 0.25f, 0.0f);
    for (int i = 0; i < 10; ++i) {
        const float a = (static_cast<float>(i) + 0.5f) * 2.0f * kPi / 10.0f;
        addSphere(glm::vec3(std::cos(a) * 4.6f, 6.05f + std::sin(a) * 4.6f, backFace + 0.24f),
                  glm::vec3(0.26f), kBrassDark, false, 0.6f, 0.05f);
    }
    // 圆盘两侧石拱壁
    for (float s : {-1.0f, 1.0f}) {
        addBox(glm::vec3(s * 5.15f, 5.55f, backFace + 0.30f), glm::vec3(0.85f, 9.3f, 0.72f), kStoneTrim, false, 0.22f, 0.0f);
        addBox(glm::vec3(s * 5.15f, 0.52f, backFace + 0.36f), glm::vec3(1.20f, 1.04f, 0.86f), kStoneLight, false, 0.22f, 0.0f);
        addBox(glm::vec3(s * 5.15f, 4.35f, backFace + 0.38f), glm::vec3(0.96f, 0.24f, 0.82f), kBrass, false, 0.6f, 0.05f);
    }
    addBox(glm::vec3(0.0f, H - 0.55f, backFace + 0.35f), glm::vec3(11.6f, 0.8f, 0.82f), kStoneLight, false, 0.22f, 0.0f);

    // —— 前墙（z=+17）：木门 + 门框 ——
    const float frontFace = D * 0.5f;   // +17
    for (float y : {1.15f, 4.35f, 8.45f}) {
        addBox(glm::vec3(0.0f, y, frontFace - 0.085f), glm::vec3(W - 0.6f, 0.26f, 0.17f), kStoneTrim, false, 0.2f, 0.0f);
    }
    for (float x : {-16.0f, -8.0f, 8.0f, 16.0f}) {
        addBox(glm::vec3(x, H * 0.5f, frontFace - 0.28f), glm::vec3(0.9f, H, 0.54f), kStoneTrim, false, 0.22f, 0.0f);
        addBox(glm::vec3(x, 4.35f, frontFace - 0.32f), glm::vec3(1.0f, 0.24f, 0.62f), kBrass, false, 0.6f, 0.05f);
    }
    addBox(glm::vec3(0.0f, 2.85f, frontFace - 0.10f), glm::vec3(4.8f, 5.7f, 0.16f), kWoodDark, false, 0.22f, 0.0f);
    addBox(glm::vec3(0.0f, 2.85f, frontFace - 0.14f), glm::vec3(0.16f, 5.7f, 0.10f), kIron, false, 0.4f, 0.0f);
    for (float s : {-1.0f, 1.0f}) {
        addBox(glm::vec3(s * 2.72f, 3.05f, frontFace - 0.24f), glm::vec3(0.72f, 6.1f, 0.56f), kStoneLight, false, 0.22f, 0.0f);
        addBox(glm::vec3(s * 2.72f, 0.5f, frontFace - 0.30f), glm::vec3(1.05f, 1.0f, 0.72f), kStoneTrim, false, 0.22f, 0.0f);
        addBox(glm::vec3(s * 0.98f, 2.9f, frontFace - 0.20f), glm::vec3(0.10f, 0.62f, 0.10f), kBrass, false, 0.6f, 0.06f);
        addTorus(glm::vec3(s * 0.98f, 2.62f, frontFace - 0.22f), 0.46f, 0.8f, glm::vec3(90.0f, 0.0f, 0.0f), kBrass, false,
                 0.65f, 0.08f);
    }
    addBox(glm::vec3(0.0f, 6.5f, frontFace - 0.22f), glm::vec3(6.4f, 0.75f, 0.62f), kStoneLight, false, 0.22f, 0.0f);

    // 后墙高处的横向铜管与右侧盘管
    {
        const float pz = backFace + 0.62f;
        addPipePath({glm::vec3(-22.0f, 10.25f, pz), glm::vec3(22.0f, 10.25f, pz)}, 0.32f, kCopper);
        for (float x : {-16.0f, -8.0f, 0.0f, 8.0f, 16.0f}) {
            addTorus(glm::vec3(x, 10.25f, pz), 0.48f, 1.0f, glm::vec3(0.0f, 0.0f, 90.0f), kBrass, false, 0.65f, 0.05f);
        }
        // 右侧蛇形盘管
        const std::vector<glm::vec3> coil = {
            glm::vec3(20.8f, 1.1f, pz), glm::vec3(20.8f, 3.4f, pz), glm::vec3(23.0f, 3.4f, pz),
            glm::vec3(23.0f, 5.4f, pz), glm::vec3(20.8f, 5.4f, pz), glm::vec3(20.8f, 7.4f, pz),
            glm::vec3(23.0f, 7.4f, pz), glm::vec3(23.0f, 9.2f, pz), glm::vec3(20.8f, 9.2f, pz),
            glm::vec3(20.8f, 10.25f, pz),
        };
        addPipePath(coil, 0.26f, kCopper);
        // 左侧立管
        addPipePath({glm::vec3(-20.6f, 1.0f, pz), glm::vec3(-20.6f, 6.0f, pz), glm::vec3(-22.9f, 6.0f, pz),
                     glm::vec3(-22.9f, 9.0f, pz), glm::vec3(-20.8f, 9.0f, pz), glm::vec3(-20.8f, 10.25f, pz)},
                    0.26f, kCopper);
    }
}

// ============================================================================
// 两侧墙的拱形壁龛：药水架 / 彩窗 / 书柜
// ============================================================================

void AlchemyLab::buildSideAlcoves() {
    const float wallX = mWidth * 0.5f;   // 24
    const glm::vec3 glows[5] = {kBottlePink, kBottleCyan, kBottleAmber, kBottlePurple, kBottleTeal};
    const glm::vec4 bookColors[6] = {
        glm::vec4(0.40f, 0.16f, 0.21f, 1.0f), glm::vec4(0.16f, 0.31f, 0.35f, 1.0f),
        glm::vec4(0.45f, 0.33f, 0.14f, 1.0f), glm::vec4(0.27f, 0.22f, 0.46f, 1.0f),
        glm::vec4(0.35f, 0.29f, 0.22f, 1.0f), glm::vec4(0.44f, 0.23f, 0.12f, 1.0f),
    };
    const float alcoveZ[3] = {-8.5f, 0.0f, 8.5f};

    for (float side : {-1.0f, 1.0f}) {
        for (int ai = 0; ai < 3; ++ai) {
            const float zc = alcoveZ[ai];
            // 通用拱框
            addBox(glm::vec3(side * (wallX - 0.06f), 4.2f, zc), glm::vec3(0.12f, 7.4f, 4.8f), kRecessDark, false, 0.15f,
                   0.0f);
            for (float ss : {-1.0f, 1.0f}) {
                const float zj = zc + ss * 2.55f;
                addBox(glm::vec3(side * (wallX - 0.24f), 4.0f, zj), glm::vec3(0.56f, 8.0f, 0.56f), kStoneTrim, false, 0.22f,
                       0.0f);
                addBox(glm::vec3(side * (wallX - 0.30f), 0.30f, zj), glm::vec3(0.78f, 0.60f, 0.80f), kStoneLight, false,
                       0.22f, 0.0f);
            }
            addBox(glm::vec3(side * (wallX - 0.16f), 8.21f, zc), glm::vec3(0.48f, 0.42f, 6.4f), kStoneTrim, false, 0.22f,
                   0.0f);
            addBox(glm::vec3(side * (wallX - 0.16f), 8.63f, zc), glm::vec3(0.48f, 0.42f, 5.0f), kStoneTrim, false, 0.22f,
                   0.0f);
            addBox(glm::vec3(side * (wallX - 0.16f), 9.05f, zc), glm::vec3(0.48f, 0.42f, 3.2f), kStoneTrim, false, 0.22f,
                   0.0f);
            addBox(glm::vec3(side * (wallX - 0.32f), 0.17f, zc), glm::vec3(0.88f, 0.34f, 5.4f), kStoneTrim, false, 0.22f,
                   0.0f);

            if (ai == 0) {
                // —— 药水架：三层木架 + 发光瓶与圆底烧瓶 ——
                const float shelfY[3] = {1.65f, 2.65f, 3.65f};
                for (float zs : {-1.95f, 1.95f}) {
                    addBox(glm::vec3(side * (wallX - 0.34f), 2.70f, zc + zs), glm::vec3(0.52f, 3.50f, 0.12f), kWoodDark,
                           false, 0.25f, 0.0f);
                }
                addBox(glm::vec3(side * (wallX - 0.34f), 4.42f, zc), glm::vec3(0.56f, 0.14f, 4.15f), kWoodMid, false, 0.25f,
                       0.0f);
                for (int si = 0; si < 3; ++si) {
                    const float y = shelfY[si];
                    addBox(glm::vec3(side * (wallX - 0.40f), y - 0.05f, zc), glm::vec3(0.62f, 0.10f, 3.90f), kWoodMid,
                           false, 0.25f, 0.0f);
                    const float top = y + 0.0f;
                    for (int k = 0; k < 4; ++k) {
                        const int idx = si * 4 + k;
                        const float z = zc - 1.35f + static_cast<float>(k) * 0.90f;
                        const glm::vec3 glow = glows[(idx * 2 + (side > 0.0f ? 1 : 0) + si) % 5];
                        const float emissive = 0.78f + 0.10f * static_cast<float>((idx + si) % 3);
                        if ((idx + si) % 5 == 2) {
                            addRoundFlask(glm::vec3(side * (wallX - 0.40f), top, z), 0.20f + 0.03f * static_cast<float>(k % 2),
                                          glow, emissive);
                        } else {
                            const float h = 0.42f + 0.07f * static_cast<float>((idx + k) % 4);
                            const float w = 0.20f + 0.035f * static_cast<float>((idx + k * 2) % 3);
                            addBottle(glm::vec3(side * (wallX - 0.40f), top, z), h, w, glow, emissive);
                        }
                    }
                }
            } else if (ai == 1) {
                // —— 拱形彩窗：青 / 品红 / 琥珀玻璃 + 铁窗棂 + 窗台烛台 ——
                addBox(glm::vec3(side * (wallX - 0.14f), 4.30f, zc), glm::vec3(0.06f, 5.20f, 3.20f),
                       glm::vec4(0.09f, 0.07f, 0.13f, 1.0f), false, 0.15f, 0.0f);
                addBox(glm::vec3(side * (wallX - 0.20f), 4.15f, zc), glm::vec3(0.05f, 3.20f, 0.86f),
                       glm::vec4(0.16f, 0.56f, 0.66f, 1.0f), false, 0.4f, 0.58f);
                for (float ss : {-1.0f, 1.0f}) {
                    addBox(glm::vec3(side * (wallX - 0.20f), 3.95f, zc + ss * 1.02f), glm::vec3(0.05f, 2.80f, 0.72f),
                           glm::vec4(0.72f, 0.20f, 0.46f, 1.0f), false, 0.4f, 0.55f);
                    addBox(glm::vec3(side * (wallX - 0.26f), 4.10f, zc + ss * 0.48f), glm::vec3(0.07f, 3.10f, 0.10f), kIron,
                           false, 0.4f, 0.0f);
                }
                addDiscX(glm::vec3(side * (wallX - 0.21f), 6.55f, zc), 1.35f, 0.05f, glm::vec4(0.95f, 0.55f, 0.20f, 1.0f),
                         false, 0.4f, 0.72f);
                addBox(glm::vec3(side * (wallX - 0.26f), 5.55f, zc), glm::vec3(0.07f, 0.12f, 3.30f), kIron, false, 0.4f,
                       0.0f);
                addBox(glm::vec3(side * (wallX - 0.26f), 2.78f, zc), glm::vec3(0.07f, 0.14f, 3.30f), kIron, false, 0.4f,
                       0.0f);
                addBox(glm::vec3(side * (wallX - 0.42f), 2.32f, zc), glm::vec3(0.90f, 0.13f, 4.00f), kWoodMid, false, 0.25f,
                       0.0f);
                addCandle(glm::vec3(side * (wallX - 0.48f), 2.39f, zc - 1.50f), 0.50f, 1.05f);
                addCandle(glm::vec3(side * (wallX - 0.48f), 2.39f, zc + 1.50f), 0.40f, 0.95f);
            } else {
                // —— 药剂书柜：木背板 + 四层书架 + 书脊 + 顶层药水瓶 ——
                addBox(glm::vec3(side * (wallX - 0.16f), 2.30f, zc), glm::vec3(0.10f, 3.60f, 3.90f), kWoodDark, false,
                       0.2f, 0.0f);
                for (float zs : {-1.95f, 1.95f}) {
                    addBox(glm::vec3(side * (wallX - 0.32f), 2.30f, zc + zs), glm::vec3(0.50f, 3.60f, 0.12f), kWoodDark,
                           false, 0.25f, 0.0f);
                }
                addBox(glm::vec3(side * (wallX - 0.32f), 4.16f, zc), glm::vec3(0.62f, 0.16f, 4.05f), kWoodMid, false, 0.25f,
                       0.0f);
                const float shelfY[4] = {1.05f, 1.85f, 2.65f, 3.45f};
                for (int si = 0; si < 4; ++si) {
                    addBox(glm::vec3(side * (wallX - 0.36f), shelfY[si], zc), glm::vec3(0.62f, 0.10f, 3.80f), kWoodMid,
                           false, 0.25f, 0.0f);
                }
                for (int si = 0; si < 3; ++si) {
                    const float baseY = shelfY[si] + 0.055f;
                    for (int k = 0; k < 6; ++k) {
                        const float h = 0.42f + 0.16f * static_cast<float>((k * 3 + si * 2 + ai) % 4) / 3.0f;
                        const float z = zc - 1.50f + static_cast<float>(k) * 0.60f;
                        addBox(glm::vec3(side * (wallX - 0.36f), baseY + h * 0.5f, z), glm::vec3(0.44f, h, 0.17f),
                               bookColors[(k + si + ai) % 6], false, 0.2f, 0.0f);
                    }
                }
                const float topY = shelfY[3] + 0.055f;
                for (int k = 0; k < 3; ++k) {
                    const float z = zc - 1.20f + static_cast<float>(k) * 1.20f;
                    addBottle(glm::vec3(side * (wallX - 0.38f), topY, z), 0.46f + 0.08f * static_cast<float>(k % 2), 0.24f,
                              glows[(k + (side > 0.0f ? 2 : 0)) % 5], 0.85f);
                }
            }
        }
    }
}

// ============================================================================
// 主装置：中央巨球 + 四只烧瓶 + 铜罐 + 管线软管
// ============================================================================

void AlchemyLab::buildApparatus() {
    // —— 中央主反应球（品红）——
    {
        const float cx = 0.0f;
        const float cz = -12.6f;
        const float cy = 6.05f;
        const float R = 3.25f;
        addCylinder(glm::vec3(cx, 0.28f, cz), 7.3f, 0.56f, kStoneDark, true, 0.22f, 0.0f);
        addCylinder(glm::vec3(cx, 0.93f, cz), 6.5f, 0.74f, kStoneTrim, true, 0.22f, 0.0f);
        addCylinder(glm::vec3(cx, 1.74f, cz), 5.5f, 0.88f, kStoneLight, true, 0.22f, 0.0f);
        addCylinder(glm::vec3(cx, 2.45f, cz), 5.0f, 0.56f, kStoneTrim, true, 0.22f, 0.0f);
        addTorus(glm::vec3(cx, 2.12f, cz), 5.75f, 0.45f, glm::vec3(0.0f), kBrass, false, 0.65f, 0.06f);
        addTorus(glm::vec3(cx, 2.74f, cz), 4.6f, 0.45f, glm::vec3(0.0f), kBrass, false, 0.65f, 0.06f);
        addCylinder(glm::vec3(cx, 2.98f, cz), 2.0f, 0.95f, kBrassDark, true, 0.6f, 0.03f);
        addTorus(glm::vec3(cx, 3.45f, cz), 2.05f, 0.7f, glm::vec3(0.0f), kBrass, false, 0.65f, 0.05f);
        for (float sx : {-0.95f, 0.0f, 0.95f}) {
            const float zSurf = cz + std::sqrt(std::max(0.0f, 2.75f * 2.75f - sx * sx)) - 0.02f;
            addBox(glm::vec3(sx, 1.78f, zSurf), glm::vec3(0.15f, 1.15f, 0.10f), glm::vec4(kLiquidPink, 1.0f), false,
                   0.4f, 0.95f);
        }
        addCylinder(glm::vec3(cx, 9.62f, cz), 1.5f, 0.75f, kBrassDark, false, 0.6f, 0.03f);
        addTorus(glm::vec3(cx, 9.32f, cz), 1.85f, 0.7f, glm::vec3(0.0f), kBrass, false, 0.65f, 0.05f);
        addVat(glm::vec3(cx, cy, cz), R, kLiquidPink, kGlassPink, true, true);

        addPool(glm::vec3(cx, cy, -16.48f), 7.8f, kLiquidPink, 0.065f, true);
        addPool(glm::vec3(cx, 0.035f, -10.6f), 8.8f, kLiquidPink, 0.055f, false);
        addSolidBox(glm::vec3(cx, 1.6f, cz), glm::vec3(6.2f, 3.2f, 6.2f));
    }

    // —— 左侧大烧瓶（粉红）——
    {
        const float cx = -11.4f;
        const float cz = -11.8f;
        const float cy = 5.25f;
        const float R = 2.45f;
        addCylinder(glm::vec3(cx, 0.25f, cz), 4.8f, 0.50f, kStoneDark, true, 0.22f, 0.0f);
        addCylinder(glm::vec3(cx, 0.83f, cz), 4.1f, 0.66f, kStoneTrim, true, 0.22f, 0.0f);
        addCylinder(glm::vec3(cx, 1.60f, cz), 3.1f, 0.88f, kStoneLight, true, 0.22f, 0.0f);
        addTorus(glm::vec3(cx, 2.08f, cz), 3.55f, 0.45f, glm::vec3(0.0f), kBrass, false, 0.65f, 0.06f);
        addCylinder(glm::vec3(cx, 2.40f, cz), 1.55f, 0.75f, kBrassDark, true, 0.6f, 0.03f);
        addTorus(glm::vec3(cx, 2.75f, cz), 1.6f, 0.7f, glm::vec3(0.0f), kBrass, false, 0.65f, 0.05f);
        for (float sx : {-0.5f, 0.5f}) {
            const float zSurf = cz + std::sqrt(std::max(0.0f, 1.55f * 1.55f - sx * sx)) - 0.02f;
            addBox(glm::vec3(cx + sx, 1.62f, zSurf), glm::vec3(0.13f, 0.9f, 0.09f), glm::vec4(kLiquidPink, 1.0f), false,
                   0.4f, 0.9f);
        }
        addVat(glm::vec3(cx, cy, cz), R, kLiquidPink, kGlassPink, false, false);

        const glm::vec3 neckBase(cx, cy + R * 0.96f, cz);
        const glm::vec3 neckTop(cx - 1.35f, 9.75f, cz - 0.25f);
        const glm::vec3 axis = glm::normalize(neckTop - neckBase);
        addPipe(neckBase, neckTop, 1.0f, kGlassLavender, false, 0.75f, 0.12f);
        for (float t : {0.10f, 0.90f}) {
            const glm::vec3 p = glm::mix(neckBase, neckTop, t);
            addPipe(p - axis * 0.14f, p + axis * 0.14f, 1.22f, kBrass, false, 0.7f, 0.05f);
        }
        addSphere(neckTop + axis * 0.20f, glm::vec3(1.04f), kBrassDark, false, 0.6f, 0.10f);

        addPool(glm::vec3(cx, cy, -16.52f), 5.6f, kLiquidPink, 0.060f, true);
        addPool(glm::vec3(cx, 0.035f, -9.7f), 6.2f, kLiquidPink, 0.052f, false);
        addSolidBox(glm::vec3(cx, 1.4f, cz), glm::vec3(4.5f, 2.8f, 4.5f));
    }

    // —— 右侧大烧瓶（青）——
    {
        const float cx = 11.4f;
        const float cz = -11.8f;
        const float cy = 5.05f;
        const float R = 2.25f;
        addCylinder(glm::vec3(cx, 0.25f, cz), 4.6f, 0.50f, kStoneDark, true, 0.22f, 0.0f);
        addCylinder(glm::vec3(cx, 0.81f, cz), 3.9f, 0.62f, kStoneTrim, true, 0.22f, 0.0f);
        addCylinder(glm::vec3(cx, 1.55f, cz), 2.9f, 0.86f, kStoneLight, true, 0.22f, 0.0f);
        addTorus(glm::vec3(cx, 2.00f, cz), 3.3f, 0.45f, glm::vec3(0.0f), kBrass, false, 0.65f, 0.06f);
        addCylinder(glm::vec3(cx, 2.32f, cz), 1.45f, 0.72f, kBrassDark, true, 0.6f, 0.03f);
        addTorus(glm::vec3(cx, 2.66f, cz), 1.5f, 0.7f, glm::vec3(0.0f), kBrass, false, 0.65f, 0.05f);
        for (float sx : {-0.45f, 0.45f}) {
            const float zSurf = cz + std::sqrt(std::max(0.0f, 1.45f * 1.45f - sx * sx)) - 0.02f;
            addBox(glm::vec3(cx + sx, 1.56f, zSurf), glm::vec3(0.13f, 0.86f, 0.09f), glm::vec4(kLiquidCyan, 1.0f), false,
                   0.4f, 0.9f);
        }
        addVat(glm::vec3(cx, cy, cz), R, kLiquidCyan, kGlassCyan, false, false);

        const glm::vec3 neckBase(cx, cy + R * 0.96f, cz);
        const glm::vec3 neckTop(cx + 1.35f, 9.15f, cz - 0.22f);
        const glm::vec3 axis = glm::normalize(neckTop - neckBase);
        addPipe(neckBase, neckTop, 0.92f, kGlassLavender, false, 0.75f, 0.12f);
        for (float t : {0.10f, 0.90f}) {
            const glm::vec3 p = glm::mix(neckBase, neckTop, t);
            addPipe(p - axis * 0.13f, p + axis * 0.13f, 1.14f, kBrass, false, 0.7f, 0.05f);
        }
        addSphere(neckTop + axis * 0.18f, glm::vec3(0.96f), glm::vec4(0.28f, 0.82f, 0.88f, 1.0f), false, 0.7f, 0.75f);

        addPool(glm::vec3(cx, cy, -16.52f), 5.2f, kLiquidCyan, 0.060f, true);
        addPool(glm::vec3(cx, 0.035f, -9.8f), 5.8f, kLiquidCyan, 0.050f, false);
        addSolidBox(glm::vec3(cx, 1.35f, cz), glm::vec3(4.3f, 2.7f, 4.3f));
    }

    // —— 左后小烧瓶（紫）——
    {
        const float cx = -17.6f;
        const float cz = -11.2f;
        const float cy = 3.55f;
        const float R = 1.45f;
        addCylinder(glm::vec3(cx, 0.23f, cz), 3.0f, 0.46f, kStoneDark, true, 0.22f, 0.0f);
        addCylinder(glm::vec3(cx, 0.78f, cz), 2.45f, 0.64f, kStoneTrim, true, 0.22f, 0.0f);
        addCylinder(glm::vec3(cx, 1.42f, cz), 1.85f, 0.74f, kStoneLight, true, 0.22f, 0.0f);
        addTorus(glm::vec3(cx, 1.86f, cz), 2.15f, 0.45f, glm::vec3(0.0f), kBrass, false, 0.65f, 0.06f);
        addCylinder(glm::vec3(cx, 2.02f, cz), 1.0f, 0.42f, kBrassDark, true, 0.6f, 0.03f);
        addTorus(glm::vec3(cx, 2.22f, cz), 1.05f, 0.7f, glm::vec3(0.0f), kBrass, false, 0.65f, 0.05f);
        addBox(glm::vec3(cx, 1.42f, cz + 0.91f), glm::vec3(0.13f, 0.7f, 0.09f), glm::vec4(kLiquidPurple, 1.0f), false, 0.4f,
               0.9f);
        addVat(glm::vec3(cx, cy, cz), R, kLiquidPurple, glm::vec3(0.70f, 0.58f, 0.92f), false, false);

        const glm::vec3 neckBase(cx, cy + R * 0.95f, cz);
        const glm::vec3 neckTop(cx - 0.55f, 5.95f, cz - 0.10f);
        const glm::vec3 axis = glm::normalize(neckTop - neckBase);
        addPipe(neckBase, neckTop, 0.58f, kGlassLavender, false, 0.75f, 0.12f);
        addPipe(neckBase + axis * 0.04f - axis * 0.10f, neckBase + axis * 0.04f + axis * 0.10f, 0.74f, kBrass, false, 0.7f,
                0.05f);
        addSphere(neckTop + axis * 0.14f, glm::vec3(0.52f), kWoodMid, false, 0.25f, 0.0f);

        addPool(glm::vec3(cx, cy, -16.54f), 3.7f, kLiquidPurple, 0.055f, true);
        addPool(glm::vec3(cx, 0.035f, -9.9f), 3.8f, kLiquidPurple, 0.048f, false);
        addSolidBox(glm::vec3(cx, 1.1f, cz), glm::vec3(3.1f, 2.2f, 3.1f));
    }

    // —— 右后小烧瓶（琥珀）——
    {
        const float cx = 17.6f;
        const float cz = -11.2f;
        const float cy = 3.35f;
        const float R = 1.35f;
        addCylinder(glm::vec3(cx, 0.23f, cz), 2.9f, 0.46f, kStoneDark, true, 0.22f, 0.0f);
        addCylinder(glm::vec3(cx, 0.75f, cz), 2.3f, 0.60f, kStoneTrim, true, 0.22f, 0.0f);
        addCylinder(glm::vec3(cx, 1.36f, cz), 1.75f, 0.70f, kStoneLight, true, 0.22f, 0.0f);
        addTorus(glm::vec3(cx, 1.78f, cz), 2.05f, 0.45f, glm::vec3(0.0f), kBrass, false, 0.65f, 0.06f);
        addCylinder(glm::vec3(cx, 1.94f, cz), 0.95f, 0.40f, kBrassDark, true, 0.6f, 0.03f);
        addTorus(glm::vec3(cx, 2.14f, cz), 1.0f, 0.7f, glm::vec3(0.0f), kBrass, false, 0.65f, 0.05f);
        addBox(glm::vec3(cx, 1.36f, cz + 0.86f), glm::vec3(0.13f, 0.66f, 0.09f), glm::vec4(kLiquidAmber, 1.0f), false, 0.4f,
               0.9f);
        addVat(glm::vec3(cx, cy, cz), R, kLiquidAmber, glm::vec3(0.92f, 0.66f, 0.44f), false, false);

        const glm::vec3 neckBase(cx, cy + R * 0.95f, cz);
        const glm::vec3 neckTop(cx + 0.50f, 5.55f, cz - 0.08f);
        const glm::vec3 axis = glm::normalize(neckTop - neckBase);
        addPipe(neckBase, neckTop, 0.54f, kGlassLavender, false, 0.75f, 0.12f);
        addPipe(neckBase + axis * 0.04f - axis * 0.10f, neckBase + axis * 0.04f + axis * 0.10f, 0.70f, kBrass, false, 0.7f,
                0.05f);
        addSphere(neckTop + axis * 0.13f, glm::vec3(0.50f), glm::vec4(0.94f, 0.62f, 0.26f, 1.0f), false, 0.65f, 0.45f);

        addPool(glm::vec3(cx, cy, -16.54f), 3.4f, kLiquidAmber, 0.050f, true);
        addPool(glm::vec3(cx, 0.035f, -9.9f), 3.5f, kLiquidAmber, 0.045f, false);
        addSolidBox(glm::vec3(cx, 1.05f, cz), glm::vec3(2.9f, 2.1f, 2.9f));
    }

    // —— 横向铜罐（左上方，红铜色胶囊）——
    {
        const glm::vec3 tA(-12.5f, 9.1f, -14.6f);
        const glm::vec3 tB(-5.5f, 9.1f, -14.6f);
        addPipe(tA, tB, 2.0f, kCopperBright, true, 0.78f, 0.0f);
        addSphere(tA, glm::vec3(1.3f, 2.0f, 2.0f), kCopperBright, true, 0.78f, 0.0f);
        addSphere(tB, glm::vec3(1.3f, 2.0f, 2.0f), kCopperBright, true, 0.78f, 0.0f);
        for (float x : {-11.6f, -9.0f, -6.4f}) {
            addTorus(glm::vec3(x, 9.1f, -14.6f), 2.16f, 1.0f, glm::vec3(0.0f, 0.0f, 90.0f), kBrass, false, 0.7f,
                     0.06f);
        }
        for (float x : {-11.2f, -6.8f}) {
            addBox(glm::vec3(x, 10.8f, -14.6f), glm::vec3(0.16f, 1.4f, 0.16f), kIron, false, 0.4f, 0.0f);
        }
        addDiscZ(glm::vec3(-8.3f, 9.55f, -13.52f), 0.78f, 0.14f, kBrass, false, 0.65f, 0.05f);
        addDiscZ(glm::vec3(-8.3f, 9.55f, -13.44f), 0.58f, 0.06f, glm::vec4(0.92f, 0.88f, 0.78f, 1.0f), false, 0.4f,
                 0.35f);
        addBoxRotZ(glm::vec3(-8.36f, 9.57f, -13.39f), glm::vec3(0.05f, 0.28f, 0.03f), 34.0f,
                   glm::vec4(0.85f, 0.18f, 0.14f, 1.0f), false, 0.3f, 0.2f);
    }

    // —— 管线：铜罐 → 主球顶；主球肩 → 右烧瓶颈；墙面立管阀门 ——
    addPipePath({glm::vec3(0.0f, 9.92f, -12.6f), glm::vec3(-2.6f, 9.92f, -12.6f), glm::vec3(-2.6f, 9.1f, -14.6f),
                 glm::vec3(-5.5f, 9.1f, -14.6f)},
                0.42f, kCopper);
    addPipePath({glm::vec3(2.85f, 7.95f, -12.6f), glm::vec3(4.9f, 9.15f, -12.6f), glm::vec3(4.9f, 9.15f, -12.1f),
                 glm::vec3(11.9f, 9.15f, -12.1f), glm::vec3(12.75f, 9.15f, -12.02f)},
                0.34f, kCopper);
    addTorus(glm::vec3(0.0f, 10.02f, -12.6f), 0.56f, 1.0f, glm::vec3(0.0f, 0.0f, 90.0f), kBrass, false, 0.65f, 0.05f);
    addTorus(glm::vec3(8.4f, 9.15f, -12.1f), 0.48f, 1.0f, glm::vec3(0.0f, 0.0f, 90.0f), kBrass, false, 0.65f, 0.05f);

    for (float side : {-1.0f, 1.0f}) {
        const float x = side * 16.8f;
        addPipePath({glm::vec3(x, 10.25f, -16.25f), glm::vec3(x, 4.35f, -16.25f), glm::vec3(x, 4.35f, -16.0f)}, 0.30f,
                    kCopper);
        addTorus(glm::vec3(x, 3.95f, -16.0f), 0.78f, 1.0f, glm::vec3(90.0f, 0.0f, 0.0f), kBrass, false, 0.65f, 0.06f);
        addBox(glm::vec3(x, 3.95f, -16.0f), glm::vec3(0.70f, 0.07f, 0.07f), kBrassDark, false, 0.55f, 0.03f);
        addBox(glm::vec3(x, 3.95f, -16.0f), glm::vec3(0.07f, 0.70f, 0.07f), kBrassDark, false, 0.55f, 0.03f);
    }

    // —— 粗软管：铜罐左端绕过左烧瓶垂下（参考图里的粉色弯管）——
    addHose({glm::vec3(-12.6f, 8.7f, -14.1f), glm::vec3(-15.2f, 9.0f, -13.5f), glm::vec3(-16.7f, 8.4f, -12.6f),
             glm::vec3(-17.1f, 7.0f, -11.4f), glm::vec3(-16.3f, 5.9f, -10.2f), glm::vec3(-14.7f, 5.4f, -9.85f),
             glm::vec3(-13.55f, 4.6f, -10.2f), glm::vec3(-13.25f, 3.5f, -10.9f), glm::vec3(-13.15f, 2.45f, -11.55f)},
            0.42f, kHosePink, 0.45f);
    addTorus(glm::vec3(-12.85f, 8.78f, -13.92f), 0.52f, 1.0f, glm::vec3(0.0f, 0.0f, 60.0f), kBrass, false, 0.65f, 0.05f);
}

// ============================================================================
// 家具与掩体：实验台、大锅、木箱、立柱烛台
// ============================================================================

void AlchemyLab::buildFurniture() {
    const float H = mHeight;

    // —— 中段左右实验台（掩体）——
    for (float side : {-1.0f, 1.0f}) {
        const float cx = side * 8.5f;
        const float cz = -5.5f;
        addBox(glm::vec3(cx, 1.03f, cz), glm::vec3(4.6f, 0.16f, 1.35f), kWoodMid, true, 0.28f, 0.0f);
        addBox(glm::vec3(cx, 0.465f, cz), glm::vec3(4.1f, 0.93f, 1.02f), kWoodDark, true, 0.22f, 0.0f);
        addBox(glm::vec3(cx, 1.125f, cz), glm::vec3(4.64f, 0.05f, 0.10f), kBrass, false, 0.55f, 0.04f);
        addSolidBox(glm::vec3(cx, 0.58f, cz), glm::vec3(4.6f, 1.16f, 1.35f));

        const float top = 1.11f;
        if (side < 0.0f) {
            addRoundFlask(glm::vec3(cx - 1.60f, top, cz + 0.05f), 0.30f, kLiquidPink, 0.82f);
            addBottle(glm::vec3(cx - 0.85f, top, cz - 0.25f), 0.52f, 0.22f, kBottleAmber, 0.80f);
            addCandle(glm::vec3(cx - 0.05f, top, cz - 0.12f), 0.42f, 1.0f);
            addCandle(glm::vec3(cx + 0.30f, top, cz + 0.12f), 0.28f, 0.88f);
            addBottle(glm::vec3(cx + 0.85f, top, cz - 0.22f), 0.38f, 0.19f, kBottlePurple, 0.78f);
            addRoundFlask(glm::vec3(cx + 1.45f, top, cz + 0.08f), 0.25f, kLiquidCyan, 0.85f);
            addBoxYaw(glm::vec3(cx + 1.85f, top + 0.06f, cz - 0.26f), glm::vec3(0.55f, 0.12f, 0.42f), 8.0f,
                      glm::vec4(0.38f, 0.17f, 0.22f, 1.0f), false, 0.2f, 0.0f);
            addBoxYaw(glm::vec3(cx + 1.83f, top + 0.17f, cz - 0.25f), glm::vec3(0.48f, 0.10f, 0.36f), -10.0f,
                      glm::vec4(0.17f, 0.31f, 0.38f, 1.0f), false, 0.2f, 0.0f);
        } else {
            addRoundFlask(glm::vec3(cx + 1.60f, top, cz + 0.05f), 0.30f, kLiquidAmber, 0.85f);
            addBottle(glm::vec3(cx + 0.85f, top, cz - 0.25f), 0.52f, 0.22f, kBottleCyan, 0.82f);
            addCandle(glm::vec3(cx + 0.05f, top, cz - 0.12f), 0.42f, 1.0f);
            addCandle(glm::vec3(cx - 0.30f, top, cz + 0.12f), 0.28f, 0.88f);
            addBottle(glm::vec3(cx - 0.85f, top, cz - 0.22f), 0.38f, 0.19f, kBottlePink, 0.80f);
            addRoundFlask(glm::vec3(cx - 1.45f, top, cz + 0.08f), 0.25f, kLiquidPurple, 0.85f);
            addBoxYaw(glm::vec3(cx - 1.85f, top + 0.06f, cz - 0.26f), glm::vec3(0.55f, 0.12f, 0.42f), -8.0f,
                      glm::vec4(0.20f, 0.32f, 0.22f, 1.0f), false, 0.2f, 0.0f);
            addBoxYaw(glm::vec3(cx - 1.83f, top + 0.17f, cz - 0.25f), glm::vec3(0.48f, 0.10f, 0.36f), 10.0f,
                      glm::vec4(0.42f, 0.26f, 0.14f, 1.0f), false, 0.2f, 0.0f);
        }
    }

    // —— 出生点两侧长实验台（第一人称初始画面的前景：烛台 + 发光药水瓶）——
    for (float side : {-1.0f, 1.0f}) {
        const float cx = side * 2.85f;
        const float cz = 12.35f;
        const float m = side;
        addBox(glm::vec3(cx, 1.02f, cz), glm::vec3(1.70f, 0.18f, 1.50f), kWoodMid, true, 0.28f, 0.0f);
        addBox(glm::vec3(cx, 0.465f, cz), glm::vec3(1.30f, 0.93f, 1.15f), kWoodDark, true, 0.22f, 0.0f);
        addBox(glm::vec3(cx, 0.86f, cz), glm::vec3(1.36f, 0.10f, 1.20f), kBrass, false, 0.55f, 0.04f);
        addSolidBox(glm::vec3(cx, 0.58f, cz), glm::vec3(1.70f, 1.16f, 1.50f));

        const float top = 1.11f;
        // 靠近画面中央的内侧摆放主发光烧瓶与蜡烛，形成参考图式的前景
        addRoundFlask(glm::vec3(cx - m * 0.12f, top, cz - 0.05f), 0.30f,
                      side < 0.0f ? kLiquidPink : kLiquidAmber, 0.85f);
        addRoundFlask(glm::vec3(cx + m * 0.30f, top, cz - 0.28f), 0.20f,
                      side < 0.0f ? kLiquidCyan : kLiquidPurple, 0.85f);
        addBottle(glm::vec3(cx - m * 0.50f, top, cz + 0.43f), 0.50f, 0.22f,
                  side < 0.0f ? kBottleAmber : kBottleCyan, 0.82f);
        addCandle(glm::vec3(cx - m * 0.50f, top, cz - 0.35f), 0.46f, 1.10f);
        addCandle(glm::vec3(cx + m * 0.28f, top, cz + 0.50f), 0.30f, 0.90f);
        addBottle(glm::vec3(cx + m * 0.45f, top, cz + 0.18f), 0.34f, 0.18f,
                  side < 0.0f ? kBottlePurple : kBottlePink, 0.80f);
        addBoxYaw(glm::vec3(cx + m * 0.38f, top + 0.06f, cz - 0.10f), glm::vec3(0.52f, 0.12f, 0.40f), m * 8.0f,
                  glm::vec4(0.36f, 0.16f, 0.21f, 1.0f), false, 0.2f, 0.0f);
        addBoxYaw(glm::vec3(cx + m * 0.36f, top + 0.17f, cz - 0.09f), glm::vec3(0.44f, 0.10f, 0.34f), -m * 10.0f,
                  glm::vec4(0.18f, 0.30f, 0.36f, 1.0f), false, 0.2f, 0.0f);
        addPool(glm::vec3(cx - m * 0.1f, 0.035f, cz - 0.2f), 2.4f, glm::vec3(1.0f, 0.62f, 0.34f), 0.045f, false);
    }

    // —— 左侧大锅（青色沸腾药水）——
    {
        const glm::vec3 c(-12.5f, 0.0f, 1.2f);
        addCylinder(c + glm::vec3(0.0f, 0.20f, 0.0f), 2.8f, 0.40f, kStoneDark, true, 0.22f, 0.0f);
        addSphere(c + glm::vec3(0.0f, 0.95f, 0.0f), glm::vec3(2.15f, 1.70f, 2.15f), kIron, true, 0.55f, 0.0f);
        addTorus(c + glm::vec3(0.0f, 1.45f, 0.0f), 1.90f, 0.9f, glm::vec3(0.0f), kBrassDark, false, 0.6f, 0.03f);
        addCylinder(c + glm::vec3(0.0f, 1.39f, 0.0f), 1.72f, 0.06f, glm::vec4(kLiquidTeal, 1.0f), false, 0.5f, 0.95f);
        addBoxRotZ(c + glm::vec3(-0.75f, 1.62f, -0.25f), glm::vec3(0.09f, 1.10f, 0.09f), 28.0f, kWoodDark, false, 0.25f,
                   0.0f);
        addSolidBox(c + glm::vec3(0.0f, 0.75f, 0.0f), glm::vec3(2.3f, 1.5f, 2.3f));
        mCauldrons.push_back({c + glm::vec3(0.0f, 1.42f, 0.0f), 0.85f, 1.42f, kLiquidTeal});
        addPool(glm::vec3(c.x, 0.035f, c.z + 0.4f), 4.4f, kLiquidTeal, 0.048f, false);
    }

    // —— 右侧木箱 + 木桶堆（掩体）——
    {
        addCrate(glm::vec3(11.8f, 0.55f, 1.0f), glm::vec3(1.7f, 1.1f, 1.4f), 6.0f);
        addCrate(glm::vec3(12.1f, 1.38f, 1.05f), glm::vec3(1.25f, 0.66f, 1.05f), -12.0f);
        addCrate(glm::vec3(13.65f, 0.40f, 1.65f), glm::vec3(1.0f, 0.8f, 1.0f), 18.0f);
        addBarrel(glm::vec3(13.35f, 0.0f, 0.35f), 0.95f, 1.24f);
        addRoundFlask(glm::vec3(11.95f, 1.71f, 1.02f), 0.20f, kLiquidCyan, 0.88f);
        addSolidBox(glm::vec3(12.4f, 0.65f, 1.3f), glm::vec3(3.7f, 1.3f, 2.2f));
        addPool(glm::vec3(12.2f, 0.035f, 2.6f), 2.4f, kLiquidCyan, 0.030f, false);
    }

    // —— 前场两角木箱堆 ——
    for (float side : {-1.0f, 1.0f}) {
        addCrate(glm::vec3(side * 20.8f, 0.5f, 13.2f), glm::vec3(1.5f, 1.0f, 1.4f), side * 14.0f);
        addCrate(glm::vec3(side * 20.7f, 1.25f, 13.25f), glm::vec3(1.1f, 0.5f, 1.0f), -side * 8.0f);
        addBarrel(glm::vec3(side * 22.0f, 0.0f, 14.35f), 0.9f, 1.15f);
        addSolidBox(glm::vec3(side * 21.0f, 0.6f, 13.5f), glm::vec3(2.8f, 1.2f, 2.0f));
    }

    // —— 两根室内立柱 + 壁挂烛台 ——
    for (float side : {-1.0f, 1.0f}) {
        const float x = side * 16.0f;
        const float z = 2.8f;
        addBox(glm::vec3(x, H * 0.5f, z), glm::vec3(1.35f, H, 1.35f), kStoneTrim, true, 0.22f, 0.0f);
        addBox(glm::vec3(x, 0.45f, z), glm::vec3(1.90f, 0.90f, 1.90f), kStoneDark, true, 0.22f, 0.0f);
        addBox(glm::vec3(x, 1.13f, z), glm::vec3(1.60f, 0.46f, 1.60f), kStoneLight, true, 0.22f, 0.0f);
        addBox(glm::vec3(x, H - 0.50f, z), glm::vec3(1.90f, 0.70f, 1.90f), kStoneLight, false, 0.22f, 0.0f);
        addBox(glm::vec3(x, 4.00f, z), glm::vec3(1.43f, 0.24f, 1.43f), kBrass, false, 0.6f, 0.04f);
        addBox(glm::vec3(x, 7.60f, z), glm::vec3(1.43f, 0.24f, 1.43f), kBrass, false, 0.6f, 0.04f);
        addBox(glm::vec3(x - side * 0.88f, 2.95f, z), glm::vec3(0.44f, 0.12f, 0.36f), kIron, false, 0.45f, 0.0f);
        addBox(glm::vec3(x - side * 0.70f, 2.95f, z), glm::vec3(0.10f, 0.75f, 0.50f), kIron, false, 0.45f, 0.0f);
        addCandle(glm::vec3(x - side * 0.95f, 3.01f, z - 0.17f), 0.40f, 1.0f);
        addCandle(glm::vec3(x - side * 0.95f, 3.01f, z + 0.15f), 0.30f, 0.9f);
        addSolidBox(glm::vec3(x, H * 0.5f, z), glm::vec3(1.45f, H, 1.45f));
    }

    // —— 侧墙壁灯烛台（壁龛之间）——
    for (float side : {-1.0f, 1.0f}) {
        for (float z : {-4.25f, 4.25f}) {
            addBox(glm::vec3(side * 23.74f, 4.72f, z), glm::vec3(0.62f, 0.12f, 0.34f), kIron, false, 0.45f, 0.0f);
            addBox(glm::vec3(side * 23.91f, 4.85f, z), glm::vec3(0.10f, 0.72f, 0.46f), kIron, false, 0.45f, 0.0f);
            addCandle(glm::vec3(side * 23.60f, 4.78f, z - 0.13f), 0.42f, 1.0f);
            addCandle(glm::vec3(side * 23.60f, 4.78f, z + 0.13f), 0.32f, 0.9f);
        }
    }
}

// ============================================================================
// 天花：木梁、吊灯、天窗与光柱、吊链灯
// ============================================================================

void AlchemyLab::buildCeiling() {
    const float H = mHeight;

    // 木梁
    for (float z : {-12.5f, -7.5f, -2.5f, 2.5f, 7.5f, 12.5f}) {
        addBox(glm::vec3(0.0f, H - 0.30f, z), glm::vec3(mWidth, 0.60f, 0.55f), kWoodDark, false, 0.15f, 0.0f);
    }
    for (float x : {-8.0f, 8.0f}) {
        addBox(glm::vec3(x, H - 0.28f, 0.0f), glm::vec3(0.45f, 0.55f, mDepth), kWoodDark, false, 0.15f, 0.0f);
    }
    // 天花铜管（沿 Z 两根，贴近两侧，避免横穿主视线）
    for (float x : {-14.2f, 14.2f}) {
        addPipe(glm::vec3(x, H - 0.78f, -16.0f), glm::vec3(x, H - 0.78f, 15.0f), 0.30f, kCopper, false, 0.65f, 0.0f);
        for (float z : {-12.0f, -4.0f, 4.0f, 12.0f}) {
            addTorus(glm::vec3(x, H - 0.78f, z), 0.46f, 1.0f, glm::vec3(90.0f, 0.0f, 0.0f), kBrass, false, 0.65f, 0.05f);
        }
    }

    // 天窗（暖橙发光圆盘 + 黄铜环）
    addTorus(glm::vec3(0.0f, H - 0.10f, -11.0f), 6.4f, 0.8f, glm::vec3(0.0f), kBrass, false, 0.65f, 0.10f);
    addCylinder(glm::vec3(0.0f, H - 0.16f, -11.0f), 5.5f, 0.14f, glm::vec4(1.0f, 0.42f, 0.13f, 1.0f), false, 0.3f, 1.10f);
    addCylinder(glm::vec3(0.0f, H - 0.22f, -11.0f), 3.2f, 0.08f, glm::vec4(1.0f, 0.60f, 0.24f, 1.0f), false, 0.3f, 1.25f);

    // 光柱（透明圆锥，从顶部垂直落下；三层叠加出中心亮、边缘淡的体积光）
    mShafts.push_back({glm::vec3(0.0f, 0.02f, -10.8f), glm::vec3(0.0f, 18.37f, -10.8f), 11.6f,
                       glm::vec3(1.0f, 0.58f, 0.26f), 0.070f});
    mShafts.push_back({glm::vec3(0.0f, 0.02f, -10.8f), glm::vec3(0.0f, 19.29f, -10.8f), 6.6f,
                       glm::vec3(1.0f, 0.62f, 0.32f), 0.080f});
    mShafts.push_back({glm::vec3(0.0f, 0.02f, -10.8f), glm::vec3(0.0f, 20.3f, -10.8f), 3.6f,
                       glm::vec3(1.0f, 0.68f, 0.38f), 0.075f});
    mShafts.push_back({glm::vec3(-18.2f, 0.02f, -4.5f), glm::vec3(-18.2f, 17.1f, -4.5f), 5.6f,
                       glm::vec3(1.0f, 0.68f, 0.40f), 0.034f});
    mShafts.push_back({glm::vec3(18.2f, 0.02f, 5.0f), glm::vec3(18.2f, 17.1f, 5.0f), 5.6f,
                       glm::vec3(1.0f, 0.68f, 0.40f), 0.034f});

    // 铁艺吊灯（4 盏）：吊链 + 圆环 + 辐条 + 5 支蜡烛
    const glm::vec2 lamp[4] = {glm::vec2(-9.0f, -3.0f), glm::vec2(9.0f, -3.0f),
                               glm::vec2(-9.0f, 7.5f), glm::vec2(9.0f, 7.5f)};
    for (const glm::vec2& p : lamp) {
        const float x = p.x;
        const float z = p.y;
        addCylinder(glm::vec3(x, (H + 8.95f) * 0.5f, z), 0.07f, H - 8.95f, kIron, false, 0.4f, 0.0f);
        addTorus(glm::vec3(x, 8.95f, z), 1.75f, 1.0f, glm::vec3(0.0f), kIron, false, 0.45f, 0.0f);
        addSphere(glm::vec3(x, 8.95f, z), glm::vec3(0.24f), kIron, false, 0.45f, 0.0f);
        for (int k = 0; k < 4; ++k) {
            addBoxYaw(glm::vec3(x, 8.95f, z), glm::vec3(1.68f, 0.055f, 0.055f), static_cast<float>(k) * 45.0f, kIron,
                      false, 0.45f, 0.0f);
        }
        for (int k = 0; k < 5; ++k) {
            const float a = static_cast<float>(k) * 2.0f * kPi / 5.0f + 0.3f;
            addCandle(glm::vec3(x + std::cos(a) * 0.78f, 9.0f, z + std::sin(a) * 0.78f), 0.34f, 1.0f);
        }
        addPool(glm::vec3(x, 0.035f, z), 3.4f, glm::vec3(1.0f, 0.58f, 0.30f), 0.032f, false);
    }

    // 吊链灯（4 盏）：从天花板垂下的铁链 + 暖色发光灯笼
    const glm::vec3 lanterns[4] = {glm::vec3(-12.2f, 5.65f, -9.0f), glm::vec3(12.2f, 5.65f, -9.0f),
                                   glm::vec3(-19.2f, 5.10f, 1.8f), glm::vec3(19.2f, 5.10f, 1.8f)};
    for (const glm::vec3& p : lanterns) {
        addCylinder(glm::vec3(p.x, (H + p.y + 0.3f) * 0.5f, p.z), 0.075f, H - (p.y + 0.3f), kIron, false, 0.4f, 0.0f);
        addTorus(glm::vec3(p.x, p.y + 0.42f, p.z), 0.34f, 0.8f, glm::vec3(0.0f), kIron, false, 0.45f, 0.0f);
        addBox(glm::vec3(p.x, p.y + 0.26f, p.z), glm::vec3(0.30f, 0.09f, 0.30f), kIron, false, 0.45f, 0.0f);
        addSphere(glm::vec3(p.x, p.y, p.z), glm::vec3(0.40f), glm::vec4(1.0f, 0.66f, 0.30f, 1.0f), false, 0.3f, 1.25f);
        addBox(glm::vec3(p.x, p.y - 0.24f, p.z), glm::vec3(0.18f, 0.08f, 0.18f), kIron, false, 0.45f, 0.0f);
    }
}

} // namespace kese
