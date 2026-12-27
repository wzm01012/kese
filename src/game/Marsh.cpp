#include "game/Marsh.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

namespace kese {
namespace {

constexpr float kPi = 3.14159265358979f;

const Mesh* meshForKind(int kind);

glm::mat4 boxMat(const glm::vec3& center, const glm::vec3& size) {
    return glm::translate(glm::mat4(1.0f), center) * glm::scale(glm::mat4(1.0f), size);
}



// —— 调色板（参考图：绿褐沼泽 + 苔藓 + 湿泥 + 少量暗水）——
const glm::vec4 kCliffDark(0.34f, 0.36f, 0.31f, 1.0f);
const glm::vec4 kCliffMid(0.43f, 0.44f, 0.38f, 1.0f);
const glm::vec4 kCliffWarm(0.50f, 0.47f, 0.38f, 1.0f);
const glm::vec4 kCliffLight(0.57f, 0.56f, 0.48f, 1.0f);
const glm::vec4 kMoss(0.28f, 0.40f, 0.19f, 1.0f);
const glm::vec4 kMossDark(0.19f, 0.29f, 0.13f, 1.0f);
const glm::vec4 kGrass(0.32f, 0.41f, 0.22f, 1.0f);
const glm::vec4 kGrassDark(0.24f, 0.32f, 0.17f, 1.0f);
const glm::vec4 kGrassDry(0.44f, 0.42f, 0.25f, 1.0f);
const glm::vec4 kMud(0.33f, 0.27f, 0.18f, 1.0f);
const glm::vec4 kMudDark(0.23f, 0.19f, 0.13f, 1.0f);
const glm::vec4 kMudWet(0.27f, 0.24f, 0.16f, 1.0f);
const glm::vec4 kWater(0.22f, 0.40f, 0.34f, 0.78f);
const glm::vec4 kWaterEdge(0.28f, 0.44f, 0.30f, 0.58f);
const glm::vec4 kWaterBottom(0.17f, 0.26f, 0.20f, 1.0f);
const glm::vec4 kToxicWater(0.20f, 0.56f, 0.16f, 0.82f);
const glm::vec4 kToxicBottom(0.12f, 0.31f, 0.10f, 1.0f);
const glm::vec4 kWoodMid(0.34f, 0.24f, 0.14f, 1.0f);
const glm::vec4 kWoodDark(0.23f, 0.15f, 0.09f, 1.0f);
const glm::vec4 kWoodPale(0.42f, 0.31f, 0.18f, 1.0f);
const glm::vec4 kStone(0.42f, 0.44f, 0.39f, 1.0f);
const glm::vec4 kStoneMoss(0.34f, 0.38f, 0.26f, 1.0f);
const glm::vec4 kReed(0.45f, 0.52f, 0.24f, 1.0f);
const glm::vec4 kReedDry(0.52f, 0.49f, 0.27f, 1.0f);
const glm::vec4 kReedHead(0.36f, 0.28f, 0.16f, 1.0f);

float hash01(int i, int j, int salt) {
    unsigned int h = static_cast<unsigned int>(i) * 374761393u + static_cast<unsigned int>(j) * 668265263u +
                     static_cast<unsigned int>(salt) * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return static_cast<float>(h & 0xFFFFFFu) / static_cast<float>(0xFFFFFFu);
}

// 把本地 +Y 轴对齐到 a→b 的圆柱/圆锥矩阵（网格：直径 1、高 1、轴向 Y）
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

const Mesh* meshForKind(int kind) {
    switch (kind) {
    case 1: return &prims::cylinder();
    case 2: return &prims::sphere();
    case 3: return &prims::cone();
    case 4: return &prims::torus();
    default: return &prims::cube();
    }
}

// ============================================================================
//  V1.10.35：地面贴片分层工具
//  雾沼地板由「草地基底 + 草皮斑块 + 湿泥条 + 泥径」四层薄片叠成。原来的问题是同一层内
//  所有贴片都放在**完全相同的高度**、而它们又刻意互相叠压（92 块草皮、34 条湿泥、泥径
//  每段还特意 +0.55 m 去接缝），于是重叠处的顶面**严格共面**——深度值一样，谁先画谁后画
//  都能过深度测试，镜头一动就出现整片抖动的条纹（用户报的「地板穿模闪烁」）。
//  修法：构建完成后跑一趟 normalizeGroundPlates()——把贴着地面的薄片按自然高度从低到高排，
//  与已摆放的片重叠就抬到「对方 + kDecalStep」之上，从几何上彻底消除共面，
//  而不是靠调 near/far 或深度偏移去掩盖（那样换机位还会复发）。
// ============================================================================
constexpr float kFloorBaseTop = 0.060f;   // 草地基底顶面（addBox 0.005 ± 0.055）
constexpr float kDecalStep = 0.004f;      // 重叠贴片之间的顶面最小高差（远大于深度精度）

struct FloorDecal {
    float x = 0.0f;
    float z = 0.0f;
    float sizeX = 1.0f;
    float sizeZ = 1.0f;
    float yawDeg = 0.0f;
    glm::vec4 color{0.5f, 0.5f, 0.5f, 1.0f};
    float radius = 0.0f;    // XZ 包围半径（旋转后仍包得住，宁可多判重叠）
};

// 圆形包围判定：比 AABB 保守，重叠时一定判出来，避免漏抬升导致共面
bool overlapsXZ(const FloorDecal& a, const FloorDecal& b) {
    const float dx = a.x - b.x;
    const float dz = a.z - b.z;
    const float sum = a.radius + b.radius;
    return dx * dx + dz * dz < sum * sum;
}

} // namespace

// ============================================================================
//  构建
// ============================================================================
void Marsh::build(const GameParams& params) {
    mPieces.clear();
    mSolids.clear();
    mWaters.clear();
    mRipples.clear();
    mSpawns.clear();
    mReedCount = 0;
    mBridgeCount = 0;
    mCliffCount = 0;

    mWidth = 48.0f;
    mDepth = 34.0f;
    mHeight = 11.5f;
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

    // 先放水：地面铺草时要按水塘 / 溪流挖空
    buildWater();
    buildFloor();
    buildCliffs();
    buildBridge();
    buildProps();
    buildReeds();

    // V1.10.35：所有构件摆完，最后统一把「贴地薄片」的高度归一化——
    // 凡与已摆放薄片重叠的一律抬到对方上方 kDecalStep，彻底消除共面（地板穿模闪烁的根因）。
    normalizeGroundPlates(kDecalStep);
}

glm::vec3 Marsh::spawn(int index) const {
    if (mSpawns.empty()) return glm::vec3(0.0f);
    const int n = static_cast<int>(mSpawns.size());
    const glm::vec3 p = mSpawns[static_cast<size_t>(((index % n) + n) % n)];
    return glm::vec3(p.x * mScale.x, 0.0f, p.z * mScale.z);
}

int Marsh::toxicWaterCount() const {
    return static_cast<int>(std::count_if(mWaters.begin(), mWaters.end(), [](const Water& w) { return w.toxic; }));
}

bool Marsh::isToxic(const glm::vec3& worldPos) const {
    const float localX = worldPos.x / glm::max(mScale.x, 0.001f);
    const float localZ = worldPos.z / glm::max(mScale.z, 0.001f);
    for (const Water& w : mWaters) {
        if (!w.toxic) continue;
        const float dx = (localX - w.pos.x) / (w.radiusX * 0.92f);
        const float dz = (localZ - w.pos.z) / (w.radiusZ * 0.92f);
        if (dx * dx + dz * dz <= 1.0f) return true;
    }
    return false;
}

void Marsh::collectSolids(std::vector<Aabb>& out) const {
    out.reserve(out.size() + mSolids.size());
    for (const Aabb& box : mSolids) {
        Aabb scaled;
        scaled.min = box.min * mScale;
        scaled.max = box.max * mScale;
        out.push_back(scaled);
    }
}

void Marsh::buildRenderObjects(std::vector<RenderObject>& opaque, std::vector<RenderObject>& transparent,
                               float time, const glm::vec3& cameraPos) const {
    (void)cameraPos;
    const size_t opaqueBegin = opaque.size();
    const size_t transparentBegin = transparent.size();

    opaque.reserve(opaque.size() + mPieces.size() + 96);
    for (const Piece& piece : mPieces) {
        RenderObject obj;
        obj.mesh = meshForKind(piece.mesh);
        obj.model = piece.model;
        obj.color = piece.color;
        obj.alpha = piece.color.a;
        obj.emissive = piece.emissive;
        obj.specular = piece.specular;
        obj.castShadow = piece.castShadow;
        if (piece.color.a >= 0.999f) {
            opaque.push_back(obj);
        } else {
            transparent.push_back(obj);
        }
    }

    emitRipples(transparent, time);
    emitSpores(transparent, time);
    emitToxicBubbles(transparent, time);

    for (size_t i = opaqueBegin; i < opaque.size(); ++i) opaque[i].model = mScaleMat * opaque[i].model;
    for (size_t i = transparentBegin; i < transparent.size(); ++i) transparent[i].model = mScaleMat * transparent[i].model;
}

// ============================================================================
//  构建辅助
// ============================================================================
void Marsh::addBox(const glm::vec3& center, const glm::vec3& size, const glm::vec4& color, bool castShadow,
                   float specular, float emissive) {
    mPieces.push_back({0, boxMat(center, size), color, specular, emissive, castShadow});
}

void Marsh::addBoxYaw(const glm::vec3& center, const glm::vec3& size, float yawDeg, const glm::vec4& color,
                      bool castShadow, float specular, float emissive) {
    glm::mat4 m = glm::translate(glm::mat4(1.0f), center);
    m = glm::rotate(m, glm::radians(yawDeg), glm::vec3(0.0f, 1.0f, 0.0f));
    m = glm::scale(m, size);
    mPieces.push_back({0, m, color, specular, emissive, castShadow});
}

void Marsh::addBoxRotZ(const glm::vec3& center, const glm::vec3& size, float rotZDeg, const glm::vec4& color,
                       bool castShadow, float specular, float emissive) {
    glm::mat4 m = glm::translate(glm::mat4(1.0f), center);
    m = glm::rotate(m, glm::radians(rotZDeg), glm::vec3(0.0f, 0.0f, 1.0f));
    m = glm::scale(m, size);
    mPieces.push_back({0, m, color, specular, emissive, castShadow});
}

void Marsh::addCylinder(const glm::vec3& center, float diameter, float height, const glm::vec4& color,
                        bool castShadow, float specular, float emissive) {
    mPieces.push_back({1, boxMat(center, glm::vec3(diameter, height, diameter)), color, specular, emissive,
                       castShadow});
}

void Marsh::addDiscXZ(const glm::vec3& center, float sizeX, float sizeZ, float thickness, const glm::vec4& color,
                      bool castShadow, float specular, float emissive) {
    mPieces.push_back({1, boxMat(center, glm::vec3(sizeX, thickness, sizeZ)), color, specular, emissive,
                       castShadow});
}

void Marsh::addSphere(const glm::vec3& center, const glm::vec3& diameterXYZ, const glm::vec4& color,
                      bool castShadow, float specular, float emissive) {
    mPieces.push_back({2, boxMat(center, diameterXYZ), color, specular, emissive, castShadow});
}

void Marsh::addCone(const glm::vec3& center, float diameter, float height, const glm::vec4& color,
                    bool castShadow, float specular, float emissive) {
    mPieces.push_back({3, boxMat(center, glm::vec3(diameter, height, diameter)), color, specular, emissive,
                       castShadow});
}

void Marsh::addTorus(const glm::vec3& center, float diameter, float flatY, const glm::vec3& rotDeg,
                     const glm::vec4& color, bool castShadow, float specular, float emissive) {
    glm::mat4 m = glm::translate(glm::mat4(1.0f), center);
    m = glm::rotate(m, glm::radians(rotDeg.x), glm::vec3(1.0f, 0.0f, 0.0f));
    m = glm::rotate(m, glm::radians(rotDeg.y), glm::vec3(0.0f, 1.0f, 0.0f));
    m = glm::rotate(m, glm::radians(rotDeg.z), glm::vec3(0.0f, 0.0f, 1.0f));
    m = glm::scale(m, glm::vec3(diameter, diameter * flatY, diameter));
    mPieces.push_back({4, m, color, specular, emissive, castShadow});
}

void Marsh::addBeam(const glm::vec3& a, const glm::vec3& b, float diameter, const glm::vec4& color,
                    bool castShadow, float specular, float emissive) {
    mPieces.push_back({1, alignYMat(a, b, diameter), color, specular, emissive, castShadow});
}

void Marsh::addSolidBox(const glm::vec3& center, const glm::vec3& size) {
    mSolids.push_back({center - size * 0.5f, center + size * 0.5f});
}

void Marsh::addWater(const glm::vec3& center, float radiusX, float radiusZ, float depth, bool toxic) {
    // 水下暗绿泥底 + 半透明水面（透明件由渲染队列统一远到近排序）
    // V1.10.35：泥底原来是 0.035 厚、中心 0.058，下半截插进草地基底（顶面 0.060）形成交叠面；
    // 改成薄板并整体抬到基底之上（底面 0.062 / 顶面 0.073），与水面 0.118 保持层距。
    addDiscXZ(glm::vec3(center.x, 0.0675f, center.z), radiusX * 2.0f, radiusZ * 2.0f, 0.011f,
              toxic ? kToxicBottom : kWaterBottom, false, 0.05f);
    addDiscXZ(glm::vec3(center.x, 0.118f, center.z), radiusX * 2.0f, radiusZ * 2.0f, 0.02f,
              toxic ? kToxicWater : ((depth > 0.7f) ? kWater : kWaterEdge), false, 0.70f);
    Water w;
    w.pos = glm::vec3(center.x, 0.118f, center.z);
    w.radiusX = radiusX;
    w.radiusZ = radiusZ;
    w.phase = static_cast<float>(mWaters.size()) * 0.7f;
    w.toxic = toxic;
    mWaters.push_back(w);
}

void Marsh::addReedClump(const glm::vec3& base, int blades, int seed) {
    for (int b = 0; b < blades; ++b) {
        const float ox = (hash01(seed, b, 11) - 0.5f) * 0.55f;
        const float oz = (hash01(seed, b, 13) - 0.5f) * 0.55f;
        const float hgt = 0.75f + 0.85f * hash01(seed, b, 17);
        const float lean = (hash01(seed, b, 19) - 0.5f) * 12.0f;
        const glm::vec4 c = glm::mix(kReed, kReedDry, hash01(seed, b, 23));
        addBoxRotZ(glm::vec3(base.x + ox, base.y + hgt * 0.5f, base.z + oz),
                   glm::vec3(0.045f + 0.03f * hash01(seed, b, 29), hgt, 0.045f), lean, c, false, 0.04f);
        if (b % 2 == 0) {
            addCylinder(glm::vec3(base.x + ox + lean * 0.004f, base.y + hgt + 0.10f, base.z + oz), 0.085f, 0.22f,
                        kReedHead, false, 0.05f);
        }
        ++mReedCount;
    }
}

void Marsh::addBoulder(const glm::vec3& base, float size, int seed, bool solid) {
    const glm::vec4 c = glm::mix(kStone, kStoneMoss, hash01(seed, 1, 31));
    addSphere(glm::vec3(base.x, base.y + size * 0.36f, base.z),
              glm::vec3(size * (1.0f + 0.35f * hash01(seed, 2, 37)), size * (0.72f + 0.3f * hash01(seed, 3, 41)),
                        size * (0.9f + 0.3f * hash01(seed, 4, 43))),
              c, true, 0.18f);
    // 顶上的一撮苔藓 / 草
    addBoxRotZ(glm::vec3(base.x, base.y + size * 0.72f, base.z), glm::vec3(size * 0.7f, 0.06f, size * 0.6f),
               hash01(seed, 5, 47) * 90.0f, glm::mix(kMoss, kMossDark, hash01(seed, 6, 53)), false, 0.05f);
    if (solid) addSolidBox(glm::vec3(base.x, base.y + size * 0.4f, base.z), glm::vec3(size * 1.1f, size * 0.8f, size));
}

// ============================================================================
//  地面：草地 / 湿泥 / 踩出来的泥径（按水塘与溪流挖空）
// ============================================================================
void Marsh::buildFloor() {
    auto inWater = [&](float x, float z, float margin) {
        for (const Water& w : mWaters) {
            const float dx = (x - w.pos.x) / (w.radiusX + margin);
            const float dz = (z - w.pos.z) / (w.radiusZ + margin);
            if (dx * dx + dz * dz <= 1.0f) return true;
        }
        return false;
    };

    // 连续草地基底（避免方格棋盘感；水下由不透明泥底盖住）
    addBox(glm::vec3(0.0f, 0.005f, 0.0f), glm::vec3(47.8f, 0.11f, 33.8f), kGrassDark, false, 0.04f);

    // V1.10.35：三层贴片都先收集、再按重叠关系分层抬升（层内保证顶面差 ≥ kDecalStep），
    // 最后统一提交几何。层序（自下而上）：草皮/湿泥斑块 → 湿泥条/苔藓条 → 泥径。
    constexpr float kGrassDecalT = 0.010f;
    constexpr float kStripDecalT = 0.008f;
    constexpr float kPathDecalT = 0.009f;
    // 贴片按「层自然高度」提交（顶面 = topY），重叠导致的共面由 build() 末尾的
    // normalizeGroundPlates() 统一抬升解决——那一趟对所有贴地薄片生效（含岸边湿泥）。
    auto emitLayer = [&](const std::vector<FloorDecal>& layer, float topY, float thickness, float specular) {
        for (const FloorDecal& d : layer) {
            addBoxYaw(glm::vec3(d.x, topY - thickness * 0.5f, d.z), glm::vec3(d.sizeX, thickness, d.sizeZ),
                      d.yawDeg, d.color, false, specular);
        }
    };
    auto makeDecal = [](float px, float pz, float sx, float sz, float yaw, const glm::vec4& c) {
        FloorDecal d;
        d.x = px;
        d.z = pz;
        d.sizeX = sx;
        d.sizeZ = sz;
        d.yawDeg = yaw;
        d.color = c;
        d.radius = 0.5f * std::sqrt(sx * sx + sz * sz);
        return d;
    };

    // —— 层 1：不规则草皮 / 湿泥斑块（大块互相叠压，颜色在绿-褐之间过渡）——
    std::vector<FloorDecal> grassLayer;
    for (int i = 0; i < 92; ++i) {
        const float px = -22.4f + 44.8f * hash01(i, 3, 71);
        const float pz = -15.6f + 31.2f * hash01(i, 5, 73);
        if (inWater(px, pz, 0.45f)) continue;
        const float sx = 1.9f + 3.3f * hash01(i, 7, 79);
        const float sz = 1.7f + 2.9f * hash01(i, 9, 83);
        const float yaw = hash01(i, 11, 89) * 180.0f;
        const float kind = hash01(i, 13, 97);
        glm::vec4 c;
        if (kind < 0.42f) {
            c = glm::mix(kGrass, kGrassDark, hash01(i, 15, 101));
        } else if (kind < 0.66f) {
            c = glm::mix(kMudWet, kMud, hash01(i, 17, 103));
        } else if (kind < 0.86f) {
            c = glm::mix(kGrassDry, kGrass, hash01(i, 19, 107));
        } else {
            c = glm::mix(kMoss, kMossDark, hash01(i, 21, 109));
        }
        const float shade = 0.92f + 0.12f * hash01(i, 23, 113);
        grassLayer.push_back(makeDecal(px, pz, sx, sz, yaw, glm::vec4(glm::vec3(c) * shade, 1.0f)));
    }

    // —— 层 2：泥径两侧的湿泥斑与苔藓条 ——
    std::vector<FloorDecal> stripLayer;
    for (int i = 0; i < 34; ++i) {
        const float px = -21.5f + 43.0f * hash01(i, 25, 127);
        const float pz = -15.2f + 30.0f * hash01(i, 27, 131);
        if (inWater(px, pz, 0.2f)) continue;
        const glm::vec4 c = (i % 3 == 0) ? glm::mix(kMoss, kMossDark, hash01(i, 29, 137))
                                         : glm::mix(kMudWet, kMud, hash01(i, 31, 139));
        stripLayer.push_back(makeDecal(px, pz, 0.9f + 1.8f * hash01(i, 33, 149), 0.5f + 1.1f * hash01(i, 35, 151),
                                       hash01(i, 37, 157) * 180.0f, c));
    }

    // —— 层 3：踩出来的泥径，从出生点蜿蜒到场地深处（压在最上层，避免被泥斑盖住）——
    const glm::vec2 path[] = {{0.0f, 14.4f}, {0.6f, 10.6f}, {-1.0f, 6.8f}, {-2.4f, 3.0f},
                             {-1.2f, -0.6f}, {1.4f, -4.6f}, {0.4f, -8.8f}, {-2.0f, -13.2f}};
    std::vector<FloorDecal> pathLayer;
    for (size_t i = 0; i + 1 < sizeof(path) / sizeof(path[0]); ++i) {
        const glm::vec2 a = path[i];
        const glm::vec2 b = path[i + 1];
        const glm::vec2 d = b - a;
        const float len = std::sqrt(d.x * d.x + d.y * d.y);
        if (len < 0.01f) continue;
        const float yaw = glm::degrees(std::atan2(d.x, d.y));
        const int steps = std::max(1, static_cast<int>(len / 1.4f));
        for (int s = 0; s < steps; ++s) {
            const float t = (static_cast<float>(s) + 0.5f) / static_cast<float>(steps);
            const float px = a.x + d.x * t;
            const float pz = a.y + d.y * t;
            if (inWater(px, pz, -0.15f)) continue;
            pathLayer.push_back(makeDecal(px, pz, 2.2f + 0.4f * hash01(i, s, 59), len / steps + 0.55f,
                                          yaw + (hash01(i, s, 61) - 0.5f) * 8.0f,
                                          glm::mix(kMud, kMudWet, hash01(i, s, 67))));
        }
    }
    // 自然顶面比草地基底（0.060）高 12 / 20 / 29 mm，底面也不会与基底顶面共面
    emitLayer(grassLayer, 0.072f, kGrassDecalT, 0.04f);
    emitLayer(stripLayer, 0.080f, kStripDecalT, 0.05f);
    emitLayer(pathLayer, 0.089f, kPathDecalT, 0.05f);
}

namespace {
struct FlatPieceInfo {
    float x = 0.0f;
    float z = 0.0f;
    float radius = 0.0f;
    float bottom = 0.0f;
    float top = 0.0f;
    float halfY = 0.0f;
};

bool isFloorDecalMat(const glm::mat4& m, bool castShadow) {
    // 注意：addBox / addBoxYaw 把 size 直接写进缩放，m[1] 的列长是**整高**，半高要除 2
    const float halfY = 0.5f * glm::length(glm::vec3(m[1]));
    const float centerY = m[3].y;
    // 只算「贴地的、不投影的薄片」= 地面贴片；桥面木板（castShadow）与水面（圆柱）不算
    return !castShadow && halfY > 0.0f && halfY <= 0.0125f && centerY < 0.25f;
}

FlatPieceInfo flatInfo(const glm::mat4& m) {
    FlatPieceInfo info;
    const float halfY = 0.5f * glm::length(glm::vec3(m[1]));
    info.x = m[3].x;
    info.z = m[3].z;
    info.radius = 0.5f * std::sqrt(glm::length(glm::vec3(m[0])) * glm::length(glm::vec3(m[0])) +
                                   glm::length(glm::vec3(m[2])) * glm::length(glm::vec3(m[2])));
    info.bottom = m[3].y - halfY;
    info.top = m[3].y + halfY;
    info.halfY = halfY;
    return info;
}
} // namespace

// ============================================================================
//  V1.10.35：贴地薄片高度归一化
//  把所有「不投影的贴地薄片」（草皮 / 湿泥条 / 泥径 / 岸边湿泥…）按自然顶面从低到高排序，
//  逐片与已摆放的片做重叠检测：重叠就抬到「已摆放片顶面 + kDecalStep」。
//  结果：任意两片重叠的贴片顶面高差 ≥ 4 mm（深度精度约 0.3 mm @20 m），不可能再抖动。
// ============================================================================
void Marsh::normalizeGroundPlates(float step) {
    struct Item {
        size_t index = 0;
        float x = 0.0f;
        float z = 0.0f;
        float radius = 0.0f;
        float halfY = 0.0f;
        float naturalTop = 0.0f;
        float top = 0.0f;
    };
    std::vector<Item> items;
    for (size_t i = 0; i < mPieces.size(); ++i) {
        const Piece& p = mPieces[i];
        if (p.mesh != 0 || !isFloorDecalMat(p.model, p.castShadow)) continue;
        const FlatPieceInfo info = flatInfo(p.model);
        items.push_back({i, info.x, info.z, info.radius, info.halfY, info.top, info.top});
    }
    std::stable_sort(items.begin(), items.end(),
                     [](const Item& a, const Item& b) { return a.naturalTop < b.naturalTop; });
    for (size_t i = 0; i < items.size(); ++i) {
        for (size_t j = 0; j < i; ++j) {
            if (std::abs(items[j].top - items[i].top) > 4.0f * step && items[j].top < items[i].top) continue;
            const float dx = items[i].x - items[j].x;
            const float dz = items[i].z - items[j].z;
            const float sum = items[i].radius + items[j].radius;
            if (dx * dx + dz * dz >= sum * sum) continue;
            items[i].top = std::max(items[i].top, items[j].top + step);
        }
        mPieces[items[i].index].model[3].y = items[i].top - items[i].halfY;
    }
    mGroundPlateTop = 0.0f;
    for (const Item& it : items) mGroundPlateTop = std::max(mGroundPlateTop, it.top);
}

// ============================================================================
//  V1.10.35：贴地叠面自检
//  把「薄、低」的构件当作地面贴片（半高 ≤ 0.012、中心高 < 0.25），
//  统计其中「XZ 投影重叠且顶面高差 < gap」的对数——修好后应为 0。
// ============================================================================
int Marsh::coplanarFloorPairs(float gap) const {
    std::vector<FlatPieceInfo> flats;
    for (const Piece& p : mPieces) {
        if (p.mesh != 0 || !isFloorDecalMat(p.model, p.castShadow)) continue;
        flats.push_back(flatInfo(p.model));
    }
    int pairs = 0;
    for (size_t i = 0; i < flats.size(); ++i) {
        for (size_t j = i + 1; j < flats.size(); ++j) {
            if (std::abs(flats[i].top - flats[j].top) >= gap) continue;
            const float dx = flats[i].x - flats[j].x;
            const float dz = flats[i].z - flats[j].z;
            const float sum = flats[i].radius + flats[j].radius;
            if (dx * dx + dz * dz < sum * sum) ++pairs;
        }
    }
    return pairs;
}

float Marsh::floorDecalMinBottom() const {
    float lowest = 1.0e9f;
    for (const Piece& p : mPieces) {
        if (p.mesh != 0 || !isFloorDecalMat(p.model, p.castShadow)) continue;
        lowest = std::min(lowest, flatInfo(p.model).bottom);
    }
    return lowest > 1.0e8f ? 0.0f : lowest;
}

float Marsh::floorDecalMaxTop() const {
    float highest = -1.0e9f;
    for (const Piece& p : mPieces) {
        if (p.mesh != 0 || !isFloorDecalMat(p.model, p.castShadow)) continue;
        highest = std::max(highest, flatInfo(p.model).top);
    }
    return highest < -1.0e8f ? 0.0f : highest;
}

int Marsh::floorDecalCount() const {
    int n = 0;
    for (const Piece& p : mPieces) {
        if (p.mesh == 0 && isFloorDecalMat(p.model, p.castShadow)) ++n;
    }
    return n;
}

// ============================================================================
//  边界：天然悬崖 / 岩壁围合（连续碰撞环 + 参差岩体）
// ============================================================================
void Marsh::buildCliffs() {
    // —— 连续碰撞环：四面各一条，保证玩家 / 敌人不可能走出去 ——
    addSolidBox(glm::vec3(-24.0f, 4.5f, 0.0f), glm::vec3(1.6f, 9.0f, 34.4f));
    addSolidBox(glm::vec3(24.0f, 4.5f, 0.0f), glm::vec3(1.6f, 9.0f, 34.4f));
    addSolidBox(glm::vec3(0.0f, 4.5f, -17.0f), glm::vec3(48.0f, 9.0f, 1.6f));
    addSolidBox(glm::vec3(0.0f, 4.5f, 17.0f), glm::vec3(48.0f, 9.0f, 1.6f));

    // 连续崖壁基底（内表面 x=±23.2 / z=±16.2）：任何角度都看不到天空缝
    addBox(glm::vec3(-24.0f, 1.10f, 0.0f), glm::vec3(1.6f, 2.2f, 34.4f), kCliffMid, true, 0.12f);
    addBox(glm::vec3(24.0f, 1.10f, 0.0f), glm::vec3(1.6f, 2.2f, 34.4f), kCliffMid, true, 0.12f);
    addBox(glm::vec3(0.0f, 1.10f, -17.0f), glm::vec3(48.0f, 2.2f, 1.6f), kCliffMid, true, 0.12f);
    addBox(glm::vec3(0.0f, 1.10f, 17.0f), glm::vec3(48.0f, 2.2f, 1.6f), kCliffMid, true, 0.12f);

    auto rockColor = [&](int seed) {
        const float h = hash01(seed, 0, 103);
        if (h < 0.30f) return kCliffDark;
        if (h < 0.62f) return kCliffMid;
        if (h < 0.86f) return kCliffWarm;
        return kCliffLight;
    };

    // 崖壁由三层巨石叠成（底 / 中 / 顶）：圆润岩体互相咬合，比方块更像天然崖壁
    for (int side = 0; side < 2; ++side) {
        const float sx = (side == 0) ? -1.0f : 1.0f;
        for (int i = 0; i < 12; ++i) {   // 底层：贴地、密集、互压
            const float z = -15.2f + static_cast<float>(i) * 2.78f + (hash01(i, side, 107) - 0.5f) * 0.9f;
            addBoulder(glm::vec3(sx * (23.98f - 0.16f * hash01(i, side, 109)), 0.0f, z),
                       2.15f + 0.85f * hash01(i, side, 113), i * 3 + side + 31, false);
            ++mCliffCount;
        }
        for (int i = 0; i < 10; ++i) {   // 中层：压在底层缝上
            const float z = -14.4f + static_cast<float>(i) * 3.34f + (hash01(i, side, 127) - 0.5f) * 1.0f;
            addBoulder(glm::vec3(sx * (24.30f + 0.15f * hash01(i, side, 131)), 0.50f + 0.22f * hash01(i, side, 137), z),
                       2.35f + 0.85f * hash01(i, side, 139), i * 5 + side + 71, false);
            ++mCliffCount;
        }
        for (int i = 0; i < 8; ++i) {    // 顶层（崖脊）
            const float z = -13.5f + static_cast<float>(i) * 4.05f + (hash01(i, side, 143) - 0.5f) * 1.1f;
            addBoulder(glm::vec3(sx * (24.48f + 0.18f * hash01(i, side, 147)), 1.45f + 0.28f * hash01(i, side, 149), z),
                       2.55f + 0.95f * hash01(i, side, 151), i * 7 + side + 101, false);
            ++mCliffCount;
        }
        // 少量尖岩高出崖脊，避免顶部是一条平滑的圆弧
        for (int i = 0; i < 4; ++i) {
            const float z = -11.5f + static_cast<float>(i) * 7.3f + hash01(i, side, 157) * 2.0f;
            const float h = 0.9f + 1.2f * hash01(i, side, 163);
            addCone(glm::vec3(sx * (24.70f + 0.20f * hash01(i, side, 167)), 3.20f + h * 0.5f, z),
                    2.4f + 1.2f * hash01(i, side, 173), h, rockColor(i + side * 5), true, 0.12f);
        }
    }

    for (int side = 0; side < 2; ++side) {
        const float sz = (side == 0) ? -1.0f : 1.0f;
        for (int i = 0; i < 15; ++i) {   // 底层
            const float x = -21.2f + static_cast<float>(i) * 3.03f + (hash01(i, side, 179) - 0.5f) * 1.0f;
            addBoulder(glm::vec3(x, 0.0f, sz * (17.00f - 0.16f * hash01(i, side, 181))),
                       2.15f + 0.85f * hash01(i, side, 191), i * 3 + side + 141, false);
            ++mCliffCount;
        }
        for (int i = 0; i < 13; ++i) {   // 中层
            const float x = -20.4f + static_cast<float>(i) * 3.40f + (hash01(i, side, 193) - 0.5f) * 1.2f;
            addBoulder(glm::vec3(x, 0.50f + 0.22f * hash01(i, side, 197), sz * (17.30f + 0.15f * hash01(i, side, 199))),
                       2.35f + 0.85f * hash01(i, side, 211), i * 5 + side + 181, false);
            ++mCliffCount;
        }
        for (int i = 0; i < 11; ++i) {   // 顶层
            const float x = -19.5f + static_cast<float>(i) * 3.95f + (hash01(i, side, 223) - 0.5f) * 1.2f;
            addBoulder(glm::vec3(x, 1.45f + 0.28f * hash01(i, side, 227), sz * (17.48f + 0.18f * hash01(i, side, 229))),
                       2.55f + 0.95f * hash01(i, side, 233), i * 7 + side + 211, false);
            ++mCliffCount;
        }
        for (int i = 0; i < 5; ++i) {
            const float x = -16.0f + static_cast<float>(i) * 8.2f + hash01(i, side, 239) * 2.5f;
            const float h = 0.9f + 1.2f * hash01(i, side, 241);
            addCone(glm::vec3(x, 3.20f + h * 0.5f, sz * (17.70f + 0.20f * hash01(i, side, 251))),
                    2.4f + 1.2f * hash01(i, side, 257), h, rockColor(i + side * 7 + 2), true, 0.12f);
        }
    }

    // 四角：两摞更大的岩体，堵住两条崖壁的接缝
    const float cx[2] = {-22.4f, 22.4f};
    const float cz[2] = {-15.7f, 15.7f};
    for (int ix = 0; ix < 2; ++ix) {
        for (int iz = 0; iz < 2; ++iz) {
            addBoulder(glm::vec3(cx[ix], 0.0f, cz[iz]), 3.4f + 0.8f * hash01(ix, iz, 263), ix * 2 + iz + 271, false);
            addBoulder(glm::vec3(cx[ix], 1.9f, cz[iz]), 3.0f + 0.8f * hash01(ix, iz, 269), ix * 2 + iz + 277, false);
            for (int k = 0; k < 2; ++k) {
                const float h = 0.9f + 1.2f * hash01(ix * 2 + iz, k, 281);
                addCone(glm::vec3(cx[ix] + (static_cast<float>(k) - 0.5f) * 2.0f, 3.9f + h * 0.5f, cz[iz]),
                        2.2f + 1.0f * hash01(ix * 2 + iz, k, 283), h, rockColor(ix + iz + 23), true, 0.12f);
            }
            ++mCliffCount;
        }
    }

    // 悬崖上的爬藤（让岩壁不是光秃秃的石头）
    for (int i = 0; i < 22; ++i) {
        const int side = i % 4;
        glm::vec3 p(0.0f);
        const float t = hash01(i, 1, 257);
        if (side == 0) p = glm::vec3(-23.1f, 0.0f, -15.0f + 30.0f * t);
        else if (side == 1) p = glm::vec3(23.1f, 0.0f, -15.0f + 30.0f * t);
        else if (side == 2) p = glm::vec3(-21.0f + 42.0f * t, 0.0f, -16.1f);
        else p = glm::vec3(-21.0f + 42.0f * t, 0.0f, 16.1f);
        const float top = 2.2f + 3.2f * hash01(i, 2, 263);
        const float bottom = 0.4f + 1.0f * hash01(i, 3, 269);
        addBox(glm::vec3(p.x, (top + bottom) * 0.5f, p.z), glm::vec3(0.10f, top - bottom, 0.10f), kMossDark, false,
               0.04f);
        for (int k = 0; k < 3; ++k) {
            const float y = bottom + (top - bottom) * (static_cast<float>(k) + 0.5f) / 3.0f;
            addBoxYaw(glm::vec3(p.x, y, p.z), glm::vec3(0.34f, 0.12f, 0.34f), hash01(i, k, 271) * 180.0f,
                      glm::mix(kMoss, kGrass, hash01(i, k, 277)), false, 0.04f);
        }
    }
}

// ============================================================================
//  水：两个小水塘 + 一条蜿蜒浅溪（水量刻意压低，主体仍是草地 / 泥地）
// ============================================================================
void Marsh::buildWater() {
    // 两个较深的绿色水塘是毒区，浅溪仍可安全通行
    // 水塘 A（左侧较大）
    addWater(glm::vec3(-12.2f, 0.0f, 2.4f), 4.1f, 2.9f, 0.9f, true);
    mRipples.push_back({{-13.2f, 0.135f, 2.0f}, 2.1f, 1.5f, 0.0f, 0.42f});
    mRipples.push_back({{-10.6f, 0.135f, 3.3f}, 1.5f, 1.1f, 1.7f, 0.55f});
    // 水塘 B（右侧较小，同为毒区）
    addWater(glm::vec3(11.2f, 0.0f, -7.2f), 3.3f, 2.3f, 0.8f, true);
    mRipples.push_back({{11.9f, 0.135f, -6.7f}, 1.6f, 1.2f, 0.9f, 0.48f});

    // 浅溪：从水塘 A 东侧出发，向东南汇入水塘 B，再往南流出（互相叠压的椭圆水面）
    const glm::vec2 stream[] = {{-8.4f, 1.8f}, {-6.0f, 1.0f}, {-3.6f, 0.0f}, {-1.2f, -1.0f},
                               {1.2f, -2.1f}, {3.6f, -3.1f}, {6.0f, -4.2f}, {8.4f, -5.4f},
                               {10.2f, -6.4f}, {12.6f, -8.8f}, {13.4f, -11.4f}};
    for (size_t i = 0; i < sizeof(stream) / sizeof(stream[0]); ++i) {
        const float rx = 1.05f + 0.35f * hash01(static_cast<int>(i), 1, 281);
        const float rz = 0.95f + 0.30f * hash01(static_cast<int>(i), 2, 283);
        addWater(glm::vec3(stream[i].x, 0.0f, stream[i].y), rx, rz, 0.3f);
        if (i % 3 == 1) {
            mRipples.push_back({{stream[i].x, 0.135f, stream[i].y}, rx * 0.6f, rz * 0.6f,
                                static_cast<float>(i) * 0.6f, 0.6f});
        }
    }

    // 岸边湿泥 / 碎石（让水陆边界不是一个生硬的椭圆）
    for (size_t i = 0; i < sizeof(stream) / sizeof(stream[0]); ++i) {
        for (int k = 0; k < 2; ++k) {
            const float ang = hash01(static_cast<int>(i), k, 287) * 6.2831853f;
            const float px = stream[i].x + std::cos(ang) * (1.15f + 0.35f * hash01(static_cast<int>(i), k, 293));
            const float pz = stream[i].y + std::sin(ang) * (1.05f + 0.30f * hash01(static_cast<int>(i), k, 307));
            addBoxYaw(glm::vec3(px, 0.088f, pz), glm::vec3(0.55f + 0.5f * hash01(static_cast<int>(i), k, 311),
                                                          0.016f, 0.42f + 0.4f * hash01(static_cast<int>(i), k, 313)),
                      hash01(static_cast<int>(i), k, 317) * 180.0f, glm::mix(kMudWet, kMud, hash01(static_cast<int>(i), k, 331)),
                      false, 0.05f);
        }
    }

    // 水塘岸线碎石与睡莲
    auto shore = [&](const glm::vec3& c, float rx, float rz, int seed) {
        for (int i = 0; i < 10; ++i) {
            const float a = static_cast<float>(i) / 10.0f * 6.2831853f + hash01(seed, i, 337) * 0.35f;
            const float px = c.x + std::cos(a) * (rx + 0.25f);
            const float pz = c.z + std::sin(a) * (rz + 0.20f);
            const float s = 0.22f + 0.35f * hash01(seed, i, 347);
            addSphere(glm::vec3(px, 0.10f + s * 0.2f, pz), glm::vec3(s * 1.3f, s * 0.7f, s), 
                      glm::mix(kStone, kStoneMoss, hash01(seed, i, 349)), false, 0.16f);
        }
        for (int i = 0; i < 5; ++i) {
            const float a = hash01(seed, i, 353) * 6.2831853f;
            const float r = 0.25f + 0.65f * hash01(seed, i, 359);
            addDiscXZ(glm::vec3(c.x + std::cos(a) * rx * r, 0.136f, c.z + std::sin(a) * rz * r), 
                      0.36f + 0.34f * hash01(seed, i, 367), 0.34f + 0.30f * hash01(seed, i, 373), 0.014f,
                      glm::mix(kGrass, kMoss, hash01(seed, i, 379)), false, 0.12f);
        }
    };
    shore(glm::vec3(-12.2f, 0.0f, 2.4f), 4.1f, 2.9f, 3);
    shore(glm::vec3(11.2f, 0.0f, -7.2f), 3.3f, 2.3f, 5);
}

// ============================================================================
//  跨水木桥（横跨浅溪，桥面高于水面）
// ============================================================================
void Marsh::buildBridge() {
    const glm::vec3 center(5.2f, 0.0f, -4.3f);
    const float yaw = 24.5f;   // 桥体长轴大致垂直溪流方向
    const float theta = glm::radians(yaw);
    auto local = [&](float lx, float lz) {
        return glm::vec3(center.x + lx * std::cos(theta) + lz * std::sin(theta), 0.0f,
                         center.z - lx * std::sin(theta) + lz * std::cos(theta));
    };

    // 两根支撑原木（横跨桥宽）
    for (int s = -1; s <= 1; s += 2) {
        const glm::vec3 a = local(-1.42f, static_cast<float>(s) * 1.62f);
        const glm::vec3 b = local(1.42f, static_cast<float>(s) * 1.62f);
        addBeam(glm::vec3(a.x, 0.13f, a.z), glm::vec3(b.x, 0.13f, b.z), 0.24f, kWoodDark, true, 0.15f);
    }
    // 桥面木板
    for (int i = 0; i < 8; ++i) {
        const float lz = -1.75f + static_cast<float>(i) * 0.50f;
        const glm::vec3 p = local(0.0f, lz);
        addBoxYaw(glm::vec3(p.x, 0.235f, p.z), glm::vec3(2.30f, 0.10f, 0.42f), yaw,
                  (i % 2 == 0) ? kWoodPale : kWoodMid, true, 0.14f);
        // 木板缝
        addBoxYaw(glm::vec3(p.x, 0.292f, p.z - 0.23f), glm::vec3(2.26f, 0.012f, 0.05f), yaw, kWoodDark, false, 0.08f);
    }
    // 两侧护栏：立柱 + 横杆
    for (int s = -1; s <= 1; s += 2) {
        for (int i = 0; i < 3; ++i) {
            const float lz = -1.85f + static_cast<float>(i) * 1.85f;
            const glm::vec3 p = local(static_cast<float>(s) * 1.02f, lz);
            addCylinder(glm::vec3(p.x, 0.55f, p.z), 0.13f, 0.72f, kWoodDark, true, 0.14f);
            addSphere(glm::vec3(p.x, 0.92f, p.z), glm::vec3(0.15f), kWoodPale, false, 0.15f);
        }
        const glm::vec3 a = local(static_cast<float>(s) * 1.02f, -1.9f);
        const glm::vec3 b = local(static_cast<float>(s) * 1.02f, 1.9f);
        addBeam(glm::vec3(a.x, 0.80f, a.z), glm::vec3(b.x, 0.80f, b.z), 0.11f, kWoodPale, true, 0.14f);
        addBeam(glm::vec3(a.x, 0.50f, a.z), glm::vec3(b.x, 0.50f, b.z), 0.075f, kWoodMid, true, 0.12f);
    }
    // 桥头踏石
    for (int s = -1; s <= 1; s += 2) {
        const glm::vec3 p = local(0.0f, static_cast<float>(s) * 2.25f);
        addBoxYaw(glm::vec3(p.x, 0.14f, p.z), glm::vec3(2.4f, 0.16f, 0.7f), yaw, kMudWet, false, 0.05f);
    }
    mBridgeCount = 1;
}

// ============================================================================
//  倒木 / 树桩 / 石块 / 草丛
// ============================================================================
void Marsh::buildProps() {
    // 倒木 1（玩家出生点左前方，可当矮掩体）
    {
        const glm::vec3 a(-6.4f, 0.34f, 8.4f);
        const glm::vec3 b(2.2f, 0.34f, 7.2f);
        addBeam(a, b, 0.44f, kWoodDark, true, 0.12f);
        addBeam(a + glm::vec3(0.0f, 0.10f, 0.0f), b + glm::vec3(0.0f, 0.10f, 0.0f), 0.30f, kWoodMid, true, 0.12f);
        // 断口年轮
        addDiscXZ(a, 0.44f, 0.44f, 0.05f, kWoodPale, false, 0.1f);
        addSolidBox((a + b) * 0.5f, glm::vec3(8.6f, 0.66f, 0.66f));
        // 倒木上的苔藓与蘑菇
        for (int i = 0; i < 5; ++i) {
            const float t = (static_cast<float>(i) + 0.5f) / 5.0f;
            const glm::vec3 p = a + (b - a) * t;
            addBoxYaw(glm::vec3(p.x, 0.55f, p.z), glm::vec3(0.5f + 0.3f * hash01(i, 1, 383), 0.05f, 0.32f),
                      hash01(i, 2, 389) * 90.0f, glm::mix(kMoss, kMossDark, hash01(i, 3, 397)), false, 0.04f);
            addCylinder(glm::vec3(p.x + 0.2f, 0.60f, p.z + 0.25f), 0.13f, 0.09f, kWoodPale, false, 0.1f);
        }
    }
    // 倒木 2（左后，装饰）
    {
        const glm::vec3 a(-17.4f, 0.30f, -11.6f);
        const glm::vec3 b(-9.6f, 0.30f, -12.7f);
        addBeam(a, b, 0.38f, kWoodDark, true, 0.12f);
        addBeam(a + glm::vec3(0.0f, 0.08f, 0.0f), b + glm::vec3(0.0f, 0.08f, 0.0f), 0.26f, kWoodMid, true, 0.12f);
        addSolidBox((a + b) * 0.5f, glm::vec3(7.9f, 0.58f, 0.58f));
    }
    // 倒木 3（右前，横在水塘 B 外侧）
    {
        const glm::vec3 a(13.6f, 0.30f, 4.0f);
        const glm::vec3 b(18.8f, 0.30f, 7.6f);
        addBeam(a, b, 0.36f, kWoodDark, true, 0.12f);
        addBeam(a + glm::vec3(0.0f, 0.07f, 0.0f), b + glm::vec3(0.0f, 0.07f, 0.0f), 0.24f, kWoodMid, true, 0.12f);
    }

    // 树桩（砍断的枯木）
    const glm::vec2 stumps[] = {{-14.8f, 11.2f}, {9.6f, 11.8f}, {-6.0f, -7.4f}, {16.4f, -1.0f}};
    for (int i = 0; i < 4; ++i) {
        const float h = 0.55f + 0.45f * hash01(i, 5, 401);
        addCylinder(glm::vec3(stumps[i].x, h * 0.5f, stumps[i].y), 0.62f + 0.2f * hash01(i, 7, 409), h, kWoodDark,
                    true, 0.12f);
        addDiscXZ(glm::vec3(stumps[i].x, h + 0.01f, stumps[i].y), 0.58f, 0.58f, 0.03f, kWoodPale, false, 0.1f);
        addSolidBox(glm::vec3(stumps[i].x, h * 0.5f, stumps[i].y), glm::vec3(0.7f, h, 0.7f));
    }

    // 散落石块（部分是可绕的掩体）
    const glm::vec3 boulders[] = {
        {-5.0f, 0.0f, 2.0f}, {3.0f, 0.0f, 5.6f}, {-9.4f, 0.0f, -5.2f}, {15.0f, 0.0f, 8.6f},
        {-18.2f, 0.0f, 5.4f}, {18.0f, 0.0f, -12.4f}, {-3.0f, 0.0f, -10.6f}, {7.8f, 0.0f, 9.0f},
        {0.4f, 0.0f, -2.0f}, {-19.0f, 0.0f, -3.6f}, {13.0f, 0.0f, 0.6f}, {-9.0f, 0.0f, 13.0f},
        {20.4f, 0.0f, 3.8f}, {-14.6f, 0.0f, -14.0f}, {2.0f, 0.0f, -14.2f}, {6.0f, 0.0f, -13.0f},
    };
    for (int i = 0; i < static_cast<int>(sizeof(boulders) / sizeof(boulders[0])); ++i) {
        const float size = 0.55f + 0.85f * hash01(i, 11, 419);
        const bool solid = (i % 5 == 1);
        addBoulder(boulders[i], size, i + 11, solid);
    }

    // 草丛（成组的小锥体，低矮、不挡路）
    for (int i = 0; i < 30; ++i) {
        const float px = -21.0f + 42.0f * hash01(i, 13, 421);
        const float pz = -14.4f + 28.2f * hash01(i, 17, 431);
        if (std::abs(px) > 21.0f || std::abs(pz) > 14.6f) continue;
        const int blades = 3;
        for (int b = 0; b < blades; ++b) {
            const float ox = (hash01(i, b, 433) - 0.5f) * 0.62f;
            const float oz = (hash01(i, b, 439) - 0.5f) * 0.62f;
            const float hgt = 0.20f + 0.30f * hash01(i, b, 443);
            addCone(glm::vec3(px + ox, 0.07f + hgt * 0.5f, pz + oz), 0.10f + 0.06f * hash01(i, b, 449), hgt,
                    glm::vec4(glm::mix(glm::vec3(kGrass), glm::vec3(kGrassDry), hash01(i, b, 457)), 1.0f), false,
                    0.04f);
        }
    }
}

// ============================================================================
//  芦苇：水边成丛，压住水陆交界
// ============================================================================
void Marsh::buildReeds() {
    // 水塘 A 岸边
    for (int i = 0; i < 8; ++i) {
        const float a = static_cast<float>(i) / 8.0f * 6.2831853f + 0.3f;
        const glm::vec3 p(-12.2f + std::cos(a) * 4.35f, 0.0f, 2.4f + std::sin(a) * 3.15f);
        addReedClump(p, 4 + (i % 2), i + 1);
    }
    // 水塘 B 岸边
    for (int i = 0; i < 7; ++i) {
        const float a = static_cast<float>(i) / 7.0f * 6.2831853f + 0.8f;
        const glm::vec3 p(11.2f + std::cos(a) * 3.55f, 0.0f, -7.2f + std::sin(a) * 2.55f);
        addReedClump(p, 4 + (i % 2), 20 + i);
    }
    // 溪流两岸
    const glm::vec2 stream[] = {{-6.0f, 1.0f}, {-1.2f, -1.0f}, {3.6f, -3.1f}, {8.4f, -5.4f}, {13.4f, -11.4f}};
    for (int i = 0; i < 5; ++i) {
        const glm::vec2 p = stream[i];
        addReedClump(glm::vec3(p.x + 1.25f, 0.0f, p.y + 0.55f), 4, 40 + i * 2);
        addReedClump(glm::vec3(p.x - 1.15f, 0.0f, p.y - 0.65f), 3, 41 + i * 2);
    }
}

// ============================================================================
//  每帧动态特效
// ============================================================================
void Marsh::emitRipples(std::vector<RenderObject>& transparent, float time) const {
    for (const Ripple& r : mRipples) {
        const float phase = std::fmod(time * r.speed + r.phase, 1.0f);
        const float scale = 0.30f + 0.55f * phase;
        const float fade = (1.0f - phase) * 0.20f + 0.03f;

        RenderObject ring;
        ring.mesh = &prims::torus();
        ring.color = glm::vec4(0.66f, 0.80f, 0.70f, fade);
        ring.alpha = fade;
        ring.emissive = 0.10f;
        ring.castShadow = false;
        glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(r.pos.x, 0.138f, r.pos.z));
        m = glm::scale(m, glm::vec3(r.radiusX * 2.0f * scale, 1.0f, r.radiusZ * 2.0f * scale));
        ring.model = m;
        transparent.push_back(ring);

        // 中心的一点反光
        RenderObject glint;
        glint.mesh = &prims::sphere();
        glint.color = glm::vec4(0.78f, 0.90f, 0.78f, fade * 0.6f);
        glint.alpha = fade * 0.6f;
        glint.emissive = 0.25f;
        glint.castShadow = false;
        glint.model = boxMat(glm::vec3(r.pos.x, 0.140f, r.pos.z), glm::vec3(0.08f, 0.02f, 0.08f));
        transparent.push_back(glint);
    }
}

void Marsh::emitToxicBubbles(std::vector<RenderObject>& transparent, float time) const {
    for (size_t wi = 0; wi < mWaters.size(); ++wi) {
        const Water& w = mWaters[wi];
        if (!w.toxic) continue;
        for (int i = 0; i < 8; ++i) {
            const float h1 = hash01(i, static_cast<int>(wi), 401);
            const float h2 = hash01(i, static_cast<int>(wi), 409);
            const float h3 = hash01(i, static_cast<int>(wi), 419);
            const float phase = std::fmod(time * (0.18f + 0.09f * h1) + h2, 1.0f);
            const float angle = h3 * 6.2831853f;
            const float radial = 0.18f + 0.58f * h2;
            const float size = 0.10f + 0.15f * phase;
            const float fade = std::sin(phase * 3.14159265f) * 0.42f;
            RenderObject bubble;
            bubble.mesh = &prims::sphere();
            bubble.color = glm::vec4(0.38f, 0.96f, 0.24f, fade);
            bubble.alpha = fade;
            bubble.emissive = 0.75f;
            bubble.specular = 0.35f;
            bubble.castShadow = false;
            bubble.model = boxMat(glm::vec3(w.pos.x + std::cos(angle) * w.radiusX * radial,
                                            0.15f + phase * 0.72f,
                                            w.pos.z + std::sin(angle) * w.radiusZ * radial),
                                  glm::vec3(size));
            transparent.push_back(bubble);
        }
    }
}

void Marsh::emitSpores(std::vector<RenderObject>& transparent, float time) const {
    for (int i = 0; i < 42; ++i) {
        const float ang = hash01(i, 1, 461) * 6.2831853f;
        const float radius = 1.0f + 18.0f * hash01(i, 2, 463);
        const float speed = 0.07f + 0.13f * hash01(i, 3, 467);
        const float phase = std::fmod(time * speed + hash01(i, 4, 479), 1.0f);
        const float y = 0.25f + 2.9f * phase;
        const float x = std::cos(ang) * radius + std::sin(time * 0.22f + i) * 0.5f;
        const float z = std::sin(ang) * radius + std::cos(time * 0.18f + i * 0.7f) * 0.5f;
        const float size = 0.035f + 0.035f * hash01(i, 5, 487);
        const float fade = (1.0f - phase) * 0.42f + 0.08f;

        RenderObject mote;
        mote.mesh = &prims::sphere();
        mote.color = glm::vec4(0.78f, 0.90f, 0.62f, fade);
        mote.alpha = fade;
        mote.emissive = 0.85f;
        mote.castShadow = false;
        mote.model = boxMat(glm::vec3(x, y, z), glm::vec3(size));
        transparent.push_back(mote);
    }
}

} // namespace kese
