#include "game/Courtyard.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

namespace kese {
namespace {

constexpr float kPi = 3.14159265358979f;

const Mesh* meshForKind(int kind);

// —— 调色板（参考图：暖阳 + 青苔，石面偏暖白，阴影偏青）——
const glm::vec4 kStoneLight(0.78f, 0.71f, 0.58f, 1.0f);
const glm::vec4 kStoneMid(0.68f, 0.61f, 0.49f, 1.0f);
const glm::vec4 kStoneWarm(0.74f, 0.64f, 0.48f, 1.0f);
const glm::vec4 kStoneDark(0.50f, 0.44f, 0.35f, 1.0f);
const glm::vec4 kStoneCool(0.55f, 0.55f, 0.47f, 1.0f);
const glm::vec4 kMortar(0.28f, 0.26f, 0.21f, 1.0f);
const glm::vec4 kMoss(0.33f, 0.47f, 0.22f, 1.0f);
const glm::vec4 kMossDark(0.22f, 0.34f, 0.16f, 1.0f);
const glm::vec4 kGrass(0.40f, 0.56f, 0.24f, 1.0f);
const glm::vec4 kWoodMid(0.47f, 0.30f, 0.16f, 1.0f);
const glm::vec4 kWoodDark(0.31f, 0.19f, 0.10f, 1.0f);
const glm::vec4 kWoodPale(0.60f, 0.42f, 0.24f, 1.0f);
const glm::vec4 kIron(0.20f, 0.19f, 0.18f, 1.0f);
const glm::vec4 kBannerRed(0.60f, 0.13f, 0.13f, 1.0f);
const glm::vec4 kBannerRedDark(0.44f, 0.09f, 0.09f, 1.0f);
const glm::vec4 kGold(0.95f, 0.74f, 0.28f, 1.0f);

const glm::vec3 kFlameCore(1.00f, 0.92f, 0.62f);
const glm::vec3 kFlameEdge(1.00f, 0.48f, 0.14f);

float hash01(int i, int j, int salt) {
    unsigned int h = static_cast<unsigned int>(i) * 374761393u + static_cast<unsigned int>(j) * 668265263u +
                     static_cast<unsigned int>(salt) * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return static_cast<float>(h & 0xFFFFFFu) / static_cast<float>(0xFFFFFFu);
}

glm::mat4 boxMat(const glm::vec3& center, const glm::vec3& size) {
    return glm::translate(glm::mat4(1.0f), center) * glm::scale(glm::mat4(1.0f), size);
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

} // namespace

// ============================================================================
//  构建
// ============================================================================
void Courtyard::build(const GameParams& params) {
    mPieces.clear();
    mSolids.clear();
    mTorches.clear();
    mShafts.clear();
    mPools.clear();
    mSpawns.clear();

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

    buildFloor();
    buildWalls();
    buildColumns();
    buildGateway();
    buildDoor();
    buildProps();
    buildVines();
    buildTorches();

    // —— 阳光光束：从右后方高处斜射进庭院（宽端在地面）——
    auto shaft = [&](const glm::vec3& apex, const glm::vec3& base, float dia, float alpha) {
        Shaft s;
        s.apex = apex;
        s.base = base;
        s.diameter = dia;
        s.alpha = alpha;
        mShafts.push_back(s);
    };
    shaft(glm::vec3(11.0f, 10.6f, -7.5f), glm::vec3(4.2f, 0.05f, -1.2f), 6.4f, 0.055f);
    shaft(glm::vec3(16.5f, 10.2f, -2.0f), glm::vec3(10.6f, 0.05f, 5.2f), 5.2f, 0.045f);
    shaft(glm::vec3(-4.0f, 5.2f, -16.2f), glm::vec3(-1.4f, 0.05f, -9.6f), 4.2f, 0.065f);
    shaft(glm::vec3(-14.0f, 10.8f, 4.0f), glm::vec3(-17.8f, 0.05f, 10.4f), 4.0f, 0.035f);

    // —— 地面光斑（阳光落点，暖色）——
    auto pool = [&](const glm::vec3& p, float r, const glm::vec3& c, float a) {
        mPools.push_back({p, r, c, a});
    };
    pool(glm::vec3(4.2f, 0.11f, -1.2f), 4.2f, glm::vec3(1.0f, 0.86f, 0.52f), 0.13f);
    pool(glm::vec3(10.6f, 0.11f, 5.2f), 3.4f, glm::vec3(1.0f, 0.84f, 0.48f), 0.10f);
    pool(glm::vec3(-1.4f, 0.11f, -9.6f), 2.8f, glm::vec3(1.0f, 0.90f, 0.62f), 0.12f);
    pool(glm::vec3(-17.8f, 0.11f, 10.4f), 2.6f, glm::vec3(1.0f, 0.86f, 0.52f), 0.08f);
    pool(glm::vec3(0.0f, 0.11f, 12.4f), 3.0f, glm::vec3(1.0f, 0.82f, 0.50f), 0.07f);
}

glm::vec3 Courtyard::spawn(int index) const {
    if (mSpawns.empty()) return glm::vec3(0.0f);
    const int n = static_cast<int>(mSpawns.size());
    const glm::vec3 p = mSpawns[static_cast<size_t>(((index % n) + n) % n)];
    return glm::vec3(p.x * mScale.x, 0.0f, p.z * mScale.z);
}

void Courtyard::collectSolids(std::vector<Aabb>& out) const {
    out.reserve(out.size() + mSolids.size());
    for (const Aabb& box : mSolids) {
        Aabb scaled;
        scaled.min = box.min * mScale;
        scaled.max = box.max * mScale;
        out.push_back(scaled);
    }
}

void Courtyard::buildRenderObjects(std::vector<RenderObject>& opaque, std::vector<RenderObject>& transparent,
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

    emitShafts(transparent);
    emitSunPools(transparent, time);
    emitTorches(transparent, time);
    emitDust(transparent, time);

    for (size_t i = opaqueBegin; i < opaque.size(); ++i) opaque[i].model = mScaleMat * opaque[i].model;
    for (size_t i = transparentBegin; i < transparent.size(); ++i) transparent[i].model = mScaleMat * transparent[i].model;
}

// ============================================================================
//  构建辅助
// ============================================================================
void Courtyard::addBox(const glm::vec3& center, const glm::vec3& size, const glm::vec4& color, bool castShadow,
                       float specular, float emissive) {
    mPieces.push_back({0, boxMat(center, size), color, specular, emissive, castShadow});
}

void Courtyard::addBoxYaw(const glm::vec3& center, const glm::vec3& size, float yawDeg, const glm::vec4& color,
                          bool castShadow, float specular, float emissive) {
    glm::mat4 m = glm::translate(glm::mat4(1.0f), center);
    m = glm::rotate(m, glm::radians(yawDeg), glm::vec3(0.0f, 1.0f, 0.0f));
    m = glm::scale(m, size);
    mPieces.push_back({0, m, color, specular, emissive, castShadow});
}

void Courtyard::addBoxRotZ(const glm::vec3& center, const glm::vec3& size, float rotZDeg, const glm::vec4& color,
                           bool castShadow, float specular, float emissive) {
    glm::mat4 m = glm::translate(glm::mat4(1.0f), center);
    m = glm::rotate(m, glm::radians(rotZDeg), glm::vec3(0.0f, 0.0f, 1.0f));
    m = glm::scale(m, size);
    mPieces.push_back({0, m, color, specular, emissive, castShadow});
}

void Courtyard::addCylinder(const glm::vec3& center, float diameter, float height, const glm::vec4& color,
                            bool castShadow, float specular, float emissive) {
    mPieces.push_back({1, boxMat(center, glm::vec3(diameter, height, diameter)), color, specular, emissive,
                       castShadow});
}

void Courtyard::addSphere(const glm::vec3& center, const glm::vec3& diameterXYZ, const glm::vec4& color,
                          bool castShadow, float specular, float emissive) {
    mPieces.push_back({2, boxMat(center, diameterXYZ), color, specular, emissive, castShadow});
}

void Courtyard::addCone(const glm::vec3& center, float diameter, float height, const glm::vec4& color,
                        bool castShadow, float specular, float emissive) {
    mPieces.push_back({3, boxMat(center, glm::vec3(diameter, height, diameter)), color, specular, emissive,
                       castShadow});
}

void Courtyard::addTorus(const glm::vec3& center, float diameter, float flatY, const glm::vec3& rotDeg,
                         const glm::vec4& color, bool castShadow, float specular, float emissive) {
    glm::mat4 m = glm::translate(glm::mat4(1.0f), center);
    m = glm::rotate(m, glm::radians(rotDeg.x), glm::vec3(1.0f, 0.0f, 0.0f));
    m = glm::rotate(m, glm::radians(rotDeg.y), glm::vec3(0.0f, 1.0f, 0.0f));
    m = glm::rotate(m, glm::radians(rotDeg.z), glm::vec3(0.0f, 0.0f, 1.0f));
    m = glm::scale(m, glm::vec3(diameter, diameter * flatY, diameter));
    mPieces.push_back({4, m, color, specular, emissive, castShadow});
}

void Courtyard::addBeam(const glm::vec3& a, const glm::vec3& b, float diameter, const glm::vec4& color,
                        bool castShadow, float specular, float emissive) {
    mPieces.push_back({1, alignYMat(a, b, diameter), color, specular, emissive, castShadow});
}

void Courtyard::addSolidBox(const glm::vec3& center, const glm::vec3& size) {
    mSolids.push_back({center - size * 0.5f, center + size * 0.5f});
}

// ============================================================================
//  地面：鹅卵石 / 石板铺装（大石板 + 缝隙 + 苔藓 + 草簇）
// ============================================================================
void Courtyard::buildFloor() {
    // 灰浆底（缝隙里能看到的深色）
    addBox(glm::vec3(0.0f, -0.07f, 0.0f), glm::vec3(47.6f, 0.16f, 33.6f), kMortar, false, 0.05f);

    const float cellX = 2.7f;
    const float cellZ = 2.35f;
    const int cols = 17;
    const int rows = 14;
    for (int ix = 0; ix < cols; ++ix) {
        for (int iz = 0; iz < rows; ++iz) {
            const float h = hash01(ix, iz, 7);
            if (h < 0.018f) continue;   // 少量缺板：露出灰浆，做出废墟感
            const float cx = -22.95f + (static_cast<float>(ix) + 0.5f) * cellX + (hash01(ix, iz, 11) - 0.5f) * 0.18f;
            const float cz = -16.45f + (static_cast<float>(iz) + 0.5f) * cellZ + (hash01(ix, iz, 13) - 0.5f) * 0.16f;
            const float sx = cellX - 0.14f + (hash01(ix, iz, 17) - 0.5f) * 0.20f;
            const float sz = cellZ - 0.14f + (hash01(ix, iz, 19) - 0.5f) * 0.20f;
            const float yaw = (hash01(ix, iz, 23) - 0.5f) * 5.0f;

            glm::vec4 base = glm::mix(kStoneLight, kStoneMid, hash01(ix, iz, 29));
            const float green = hash01(ix, iz, 31);
            if (green > 0.86f) {
                base = glm::mix(base, glm::vec4(0.56f, 0.56f, 0.38f, 1.0f), 0.45f);   // 局部泛青苔
            } else if (green < 0.12f) {
                base = glm::mix(base, kStoneCool, 0.35f);
            }
            const float shade = 0.92f + 0.14f * hash01(ix, iz, 37);
            base = glm::vec4(glm::vec3(base) * shade, 1.0f);

            // 石板顶面高度略有起伏（0.10 ~ 0.13），避免整片同一平面显得塑料
            const float topY = 0.10f + 0.03f * hash01(ix, iz, 41);
            addBoxYaw(glm::vec3(cx, topY * 0.5f, cz), glm::vec3(sx, topY, sz), yaw, base, false, 0.12f);
        }
    }

    // 缝隙里的苔藓条（贴地薄片）
    for (int i = 0; i < 26; ++i) {
        const float t = static_cast<float>(i) / 26.0f;
        const float ang = t * 6.2831853f * 1.6f;
        const float rad = 3.0f + 18.5f * hash01(i, 3, 53);
        const float px = std::cos(ang) * rad;
        const float pz = std::sin(ang) * rad * 0.68f;
        const float sx = 1.2f + 2.4f * hash01(i, 5, 59);
        const float sz = 0.5f + 1.1f * hash01(i, 7, 61);
        const glm::vec4 c = glm::mix(kMoss, kMossDark, hash01(i, 9, 67));
        addBoxYaw(glm::vec3(px, 0.115f, pz), glm::vec3(sx, 0.02f, sz), hash01(i, 11, 71) * 180.0f, c, false,
                  0.05f);
    }

    // 草簇（小锥体，成组出现）
    for (int i = 0; i < 18; ++i) {
        const float px = -21.0f + 42.0f * hash01(i, 13, 73);
        const float pz = -14.6f + 28.0f * hash01(i, 17, 79);
        const int blades = 2 + static_cast<int>(hash01(i, 19, 83) * 2.0f);
        for (int b = 0; b < blades; ++b) {
            const float ox = (hash01(i, b, 89) - 0.5f) * 0.42f;
            const float oz = (hash01(i, b, 97) - 0.5f) * 0.42f;
            const float hgt = 0.22f + 0.24f * hash01(i, b, 101);
            addCone(glm::vec3(px + ox, 0.11f + hgt * 0.5f, pz + oz), 0.10f + 0.06f * hash01(i, b, 103), hgt,
                    glm::vec4(glm::mix(glm::vec3(kGrass), glm::vec3(kMossDark), hash01(i, b, 107)), 1.0f), false,
                    0.05f);
        }
    }
}

// ============================================================================
//  围墙：石墙 + 砌块 + 压顶 + 角堡 + 内侧苔藓
// ============================================================================
void Courtyard::buildWalls() {
    // —— 左右墙（内表面 x = ±23.4）——
    for (int s = 0; s < 2; ++s) {
        const float sx = (s == 0) ? -1.0f : 1.0f;
        addBox(glm::vec3(sx * 23.9f, 2.8f, 0.0f), glm::vec3(1.0f, 5.6f, 34.0f), kStoneMid, false, 0.14f);
        addSolidBox(glm::vec3(sx * 23.9f, 2.8f, 0.0f), glm::vec3(1.0f, 5.6f, 34.0f));
        // 压顶
        addBox(glm::vec3(sx * 23.75f, 5.72f, 0.0f), glm::vec3(1.35f, 0.28f, 34.2f), kStoneLight, true, 0.18f);

        // 砌块层（三层，交错半格）
        for (int row = 0; row < 3; ++row) {
            const float y = 1.05f + static_cast<float>(row) * 1.55f;
            const int count = 13;
            for (int i = 0; i < count; ++i) {
                const float z = -16.45f + (static_cast<float>(i) + 0.5f) * 2.53f +
                                ((row % 2 == 0) ? 0.0f : 1.26f);
                if (z > 16.4f) continue;
                const float shade = 0.88f + 0.22f * hash01(i, row, s * 13 + 3);
                const glm::vec4 c = glm::vec4(glm::vec3(kStoneLight) * shade, 1.0f);
                addBox(glm::vec3(sx * 23.32f, y, z), glm::vec3(0.18f, 1.28f, 2.38f), c, false, 0.16f);
            }
        }
        // 墙脚苔藓带
        for (int i = 0; i < 8; ++i) {
            const float z = -14.5f + static_cast<float>(i) * 3.9f + hash01(i, s, 5) * 1.2f;
            const glm::vec4 c = glm::mix(kMoss, kMossDark, hash01(i, s, 7));
            addBox(glm::vec3(sx * 23.20f, 0.16f + hash01(i, s, 9) * 0.2f, z),
                   glm::vec3(0.16f, 0.22f + 0.3f * hash01(i, s, 11), 1.6f + 1.6f * hash01(i, s, 13)), c, false,
                   0.05f);
        }
    }

    // —— 后墙（北面，z = -16.5）：比侧墙更高，中间留出拱门洞口 ——
    // 洞口 x ∈ [-5.6, -2.4]，高 4.6；用「左段 + 右段 + 门楣」拼出来
    struct Seg {
        float x0, x1;
    };
    const Seg segs[2] = {{-24.0f, -5.6f}, {-2.4f, 24.0f}};
    for (const Seg& seg : segs) {
        const float cx = (seg.x0 + seg.x1) * 0.5f;
        const float w = seg.x1 - seg.x0;
        addBox(glm::vec3(cx, 3.7f, -16.6f), glm::vec3(w, 7.4f, 1.0f), kStoneMid, false, 0.14f);
        addSolidBox(glm::vec3(cx, 3.7f, -16.6f), glm::vec3(w, 7.4f, 1.0f));
        addBox(glm::vec3(cx, 7.52f, -16.55f), glm::vec3(w + 0.4f, 0.26f, 1.3f), kStoneLight, true, 0.18f);
    }
    // 门楣
    addBox(glm::vec3(-4.0f, 5.65f, -16.6f), glm::vec3(3.2f, 3.5f, 1.0f), kStoneMid, false, 0.14f);
    addSolidBox(glm::vec3(-4.0f, 5.65f, -16.6f), glm::vec3(3.2f, 3.5f, 1.0f));

    // 后墙砌块
    for (int row = 0; row < 3; ++row) {
        const float y = 1.2f + static_cast<float>(row) * 1.6f;
        for (int i = 0; i < 16; ++i) {
            const float x = -23.6f + (static_cast<float>(i) + 0.5f) * 2.95f;
            if (x > -6.4f && x < -1.6f) continue;   // 洞口位置不放砌块
            const float shade = 0.88f + 0.22f * hash01(i, row, 71);
            addBox(glm::vec3(x, y, -16.05f), glm::vec3(2.8f, 1.32f, 0.18f),
                   glm::vec4(glm::vec3(kStoneLight) * shade, 1.0f), false, 0.16f);
        }
    }

    // —— 南墙（玩家背后）：矮护墙，像参考图前景 ——
    addBox(glm::vec3(0.0f, 1.05f, 16.7f), glm::vec3(48.0f, 2.1f, 1.0f), kStoneMid, false, 0.14f);
    addSolidBox(glm::vec3(0.0f, 1.05f, 16.7f), glm::vec3(48.0f, 2.1f, 1.0f));
    addBox(glm::vec3(0.0f, 2.24f, 16.7f), glm::vec3(48.4f, 0.28f, 1.35f), kStoneLight, true, 0.18f);
    for (int i = 0; i < 12; ++i) {
        const float x = -21.5f + static_cast<float>(i) * 3.9f;
        const float shade = 0.9f + 0.2f * hash01(i, 0, 91);
        addBox(glm::vec3(x, 0.62f, 16.12f), glm::vec3(3.6f, 1.16f, 0.18f),
               glm::vec4(glm::vec3(kStoneLight) * shade, 1.0f), false, 0.16f);
    }

    // —— 四角堡（方柱 + 顶部苔藓）——
    const float cornerX[2] = {-22.3f, 22.3f};
    const float cornerZ[2] = {-15.2f, 15.2f};
    for (int ix = 0; ix < 2; ++ix) {
        for (int iz = 0; iz < 2; ++iz) {
            const glm::vec3 c(cornerX[ix], 3.2f, cornerZ[iz]);
            addBox(c, glm::vec3(2.1f, 6.4f, 2.1f), kStoneDark, true, 0.14f);
            addSolidBox(c, glm::vec3(2.1f, 6.4f, 2.1f));
            addBox(c + glm::vec3(0.0f, 3.28f, 0.0f), glm::vec3(2.42f, 0.24f, 2.42f), kStoneLight, true, 0.18f);
            addBox(c + glm::vec3(0.0f, 3.42f, 0.0f), glm::vec3(1.7f, 0.22f, 1.7f), kMoss, false, 0.05f);
            // 墙面爬藤（贴向庭院的一侧）
            const float inward = (ix == 0) ? 1.0f : -1.0f;
            addBox(c + glm::vec3(inward * 1.02f, 0.4f, 0.0f), glm::vec3(0.1f, 1.5f, 1.5f), kMossDark, false, 0.05f);
        }
    }
}

// ============================================================================
//  石柱 + 红底金纹旗帜
// ============================================================================
void Courtyard::buildColumns() {
    const glm::vec2 spot[4] = {{-8.8f, -6.6f}, {8.8f, -6.6f}, {-8.8f, 6.6f}, {8.8f, 6.6f}};
    for (int i = 0; i < 4; ++i) {
        const float cx = spot[i].x;
        const float cz = spot[i].y;

        // 基座
        addBox(glm::vec3(cx, 0.16f, cz), glm::vec3(1.52f, 0.32f, 1.52f), kStoneLight, true, 0.16f);
        addBox(glm::vec3(cx, 0.42f, cz), glm::vec3(1.28f, 0.24f, 1.28f), kStoneMid, true, 0.16f);
        // 柱身
        addCylinder(glm::vec3(cx, 2.52f, cz), 0.94f, 4.0f, kStoneWarm, true, 0.14f);
        // 柱头
        addBox(glm::vec3(cx, 4.62f, cz), glm::vec3(1.14f, 0.22f, 1.14f), kStoneMid, true, 0.16f);
        addBox(glm::vec3(cx, 4.86f, cz), glm::vec3(1.40f, 0.26f, 1.40f), kStoneLight, true, 0.18f);
        addSolidBox(glm::vec3(cx, 2.6f, cz), glm::vec3(1.34f, 5.2f, 1.34f));

        // 苔藓 / 藤蔓（柱身上几处绿色附着）
        for (int m = 0; m < 3; ++m) {
            const float ang = hash01(i, m, 3) * 6.2831853f;
            const float y = 1.0f + 2.6f * hash01(i, m, 5);
            const glm::vec4 c = glm::mix(kMoss, kMossDark, hash01(i, m, 7));
            addBox(glm::vec3(cx + std::cos(ang) * 0.48f, y, cz + std::sin(ang) * 0.48f),
                   glm::vec3(0.20f, 0.55f + 0.7f * hash01(i, m, 11), 0.20f), c, false, 0.05f);
        }

        // 旗帜：统一朝向玩家常来的 +z 方向（与参考图一致，四面旗都能看到正面）
        const glm::vec3 off(0.0f, 0.0f, 0.54f);
        const float yaw = 0.0f;
        const float face = 1.0f;
        const glm::vec3 bc = glm::vec3(cx, 0.0f, cz) + off;

        // 横杆 + 铜帽
        addBeam(bc + glm::vec3(-0.62f, 4.42f, 0.0f), bc + glm::vec3(0.62f, 4.42f, 0.0f), 0.07f, kWoodDark, true,
                0.3f);
        addSphere(bc + glm::vec3(-0.62f, 4.42f, 0.0f), glm::vec3(0.14f), kGold, true, 0.5f, 0.25f);
        addSphere(bc + glm::vec3(0.62f, 4.42f, 0.0f), glm::vec3(0.14f), kGold, true, 0.5f, 0.25f);

        // 布面：上宽下窄 + 底部尖角
        addBoxYaw(bc + glm::vec3(0.0f, 3.62f, 0.0f), glm::vec3(0.98f, 1.54f, 0.05f), yaw, kBannerRed, true, 0.08f);
        addBoxYaw(bc + glm::vec3(0.0f, 2.72f, 0.0f), glm::vec3(0.80f, 0.30f, 0.05f), yaw, kBannerRedDark, true,
                  0.08f);
        addBoxRotZ(bc + glm::vec3(0.0f, 2.42f, 0.0f), glm::vec3(0.56f, 0.56f, 0.05f), 45.0f, kBannerRed, true, 0.08f);
        // 金色纹章
        addBoxYaw(bc + glm::vec3(0.0f, 3.64f, face * 0.04f), glm::vec3(0.20f, 0.44f, 0.03f), yaw, kGold, false,
                  0.5f, 0.55f);
        addBoxYaw(bc + glm::vec3(0.0f, 3.64f, face * 0.04f), glm::vec3(0.42f, 0.16f, 0.03f), yaw, kGold, false,
                  0.5f, 0.55f);
        // 布面上的褶皱暗条
        addBoxYaw(bc + glm::vec3(-0.30f, 3.60f, face * 0.03f), glm::vec3(0.08f, 1.48f, 0.02f), yaw,
                  kBannerRedDark, false, 0.05f);
        addBoxYaw(bc + glm::vec3(0.30f, 3.60f, face * 0.03f), glm::vec3(0.08f, 1.48f, 0.02f), yaw,
                  kBannerRedDark, false, 0.05f);
    }
}

// ============================================================================
//  后墙拱门 + 通向高处的台阶 + 门外阳光
// ============================================================================
void Courtyard::buildGateway() {
    const float gx = -4.0f;

    // 门外的天光（透过洞口能看到的高亮面，自发光当“太阳”）
    addBox(glm::vec3(gx, 2.6f, -18.6f), glm::vec3(9.0f, 7.2f, 0.2f), glm::vec4(1.0f, 0.95f, 0.78f, 1.0f), false,
           0.0f, 1.55f);
    addBox(glm::vec3(gx, 2.0f, -18.4f), glm::vec3(4.2f, 3.6f, 0.2f), glm::vec4(1.0f, 1.0f, 0.92f, 1.0f), false,
           0.0f, 2.20f);
    // 洞口内侧两侧的石壁（让洞口有厚度）
    addBox(glm::vec3(gx - 1.68f, 2.3f, -16.1f), glm::vec3(0.36f, 4.6f, 1.2f), kStoneLight, true, 0.16f);
    addBox(glm::vec3(gx + 1.68f, 2.3f, -16.1f), glm::vec3(0.36f, 4.6f, 1.2f), kStoneLight, true, 0.16f);

    // 拱券：一圈楔形石（半圆）
    for (int i = 0; i < 9; ++i) {
        const float a = kPi * (static_cast<float>(i) + 0.5f) / 9.0f;
        const float rx = 1.72f;
        const float ry = 1.42f;
        const float px = gx + std::cos(a) * rx;
        const float py = 4.42f + std::sin(a) * ry;
        addBoxRotZ(glm::vec3(px, py, -16.05f), glm::vec3(0.62f, 0.42f, 0.5f),
                   glm::degrees(a) - 90.0f, (i % 2 == 0) ? kStoneLight : kStoneWarm, true, 0.16f);
    }
    // 拱顶石
    addBox(glm::vec3(gx, 5.88f, -16.05f), glm::vec3(0.66f, 0.5f, 0.56f), kStoneLight, true, 0.2f);

    // 台阶（朝洞口升高）
    const int steps = 4;
    for (int i = 0; i < steps; ++i) {
        const float h = 0.22f * static_cast<float>(i + 1);
        const float z = -15.25f + static_cast<float>(steps - 1 - i) * 0.62f;
        addBox(glm::vec3(gx, h * 0.5f, z), glm::vec3(4.4f, h, 0.62f), (i % 2 == 0) ? kStoneMid : kStoneWarm, true,
               0.16f);
        // 台阶前沿的浅色磨边
        addBox(glm::vec3(gx, h + 0.012f, z - 0.24f), glm::vec3(4.4f, 0.03f, 0.14f), kStoneLight, false, 0.2f);
    }
    addSolidBox(glm::vec3(gx, 0.44f, -14.3f), glm::vec3(4.4f, 0.88f, 2.6f));

    // 台阶两侧的断墙
    addBox(glm::vec3(gx - 2.7f, 0.8f, -14.6f), glm::vec3(0.8f, 1.6f, 2.4f), kStoneDark, true, 0.14f);
    addBox(glm::vec3(gx + 2.7f, 0.62f, -14.9f), glm::vec3(0.8f, 1.24f, 2.0f), kStoneDark, true, 0.14f);
    addSolidBox(glm::vec3(gx - 2.7f, 0.8f, -14.6f), glm::vec3(0.8f, 1.6f, 2.4f));
    addSolidBox(glm::vec3(gx + 2.7f, 0.62f, -14.9f), glm::vec3(0.8f, 1.24f, 2.0f));

    // 拱门两侧的火把托架（夜里的第二光源，白天也留暖点）
    addBox(glm::vec3(gx - 2.3f, 3.0f, -16.05f), glm::vec3(0.12f, 0.5f, 0.12f), kIron, false, 0.4f);
    mTorches.push_back({glm::vec3(gx - 2.3f, 3.28f, -15.85f), glm::vec3(0.0f, 1.0f, 0.25f), 0.4f});
    addBox(glm::vec3(gx + 2.3f, 3.0f, -16.05f), glm::vec3(0.12f, 0.5f, 0.12f), kIron, false, 0.4f);
    mTorches.push_back({glm::vec3(gx + 2.3f, 3.28f, -15.85f), glm::vec3(0.0f, 1.0f, 0.25f), 2.1f});
}

// ============================================================================
//  右侧墙上的木门（拱形门框 + 铁箍 + 红底金纹横幅）
// ============================================================================
void Courtyard::buildDoor() {
    const float dx = 23.24f;
    const float dz = 2.0f;

    // 门框（石质，凸出墙面）
    addBox(glm::vec3(dx - 0.10f, 2.05f, dz - 1.55f), glm::vec3(0.34f, 4.1f, 0.42f), kStoneLight, true, 0.18f);
    addBox(glm::vec3(dx - 0.10f, 2.05f, dz + 1.55f), glm::vec3(0.34f, 4.1f, 0.42f), kStoneLight, true, 0.18f);
    addBox(glm::vec3(dx - 0.10f, 4.22f, dz), glm::vec3(0.34f, 0.44f, 3.5f), kStoneLight, true, 0.18f);
    // 门楣上方的拱石
    for (int i = 0; i < 5; ++i) {
        const float a = kPi * (static_cast<float>(i) + 0.5f) / 5.0f;
        addBoxRotZ(glm::vec3(dx - 0.12f, 4.2f + std::sin(a) * 0.72f, dz + std::cos(a) * 1.35f),
                   glm::vec3(0.3f, 0.34f, 0.72f), glm::degrees(a) - 90.0f, kStoneWarm, true, 0.16f);
    }

    // 门扇（木板 + 竖缝 + 铁箍 + 门钉）
    addBox(glm::vec3(dx - 0.02f, 1.9f, dz), glm::vec3(0.16f, 3.7f, 2.6f), kWoodMid, true, 0.18f);
    for (int i = 0; i < 5; ++i) {
        const float z = dz - 1.0f + static_cast<float>(i) * 0.5f;
        addBox(glm::vec3(dx - 0.11f, 1.9f, z), glm::vec3(0.05f, 3.6f, 0.07f), kWoodDark, false, 0.1f);
    }
    addBox(glm::vec3(dx - 0.12f, 1.02f, dz), glm::vec3(0.06f, 0.20f, 2.5f), kIron, false, 0.45f);
    addBox(glm::vec3(dx - 0.12f, 2.94f, dz), glm::vec3(0.06f, 0.20f, 2.5f), kIron, false, 0.45f);
    for (int i = 0; i < 6; ++i) {
        const float z = dz - 1.15f + static_cast<float>(i) * 0.46f;
        addSphere(glm::vec3(dx - 0.15f, 1.02f, z), glm::vec3(0.10f), kIron, false, 0.5f);
        addSphere(glm::vec3(dx - 0.15f, 2.94f, z), glm::vec3(0.10f), kIron, false, 0.5f);
    }
    addSphere(glm::vec3(dx - 0.18f, 1.86f, dz + 0.92f), glm::vec3(0.16f), kGold, false, 0.55f, 0.2f);

    // 门上方的红色横幅
    addBox(glm::vec3(dx - 0.14f, 5.05f, dz), glm::vec3(0.05f, 1.5f, 1.55f), kBannerRed, true, 0.08f);
    addBox(glm::vec3(dx - 0.17f, 5.05f, dz), glm::vec3(0.04f, 0.55f, 0.22f), kGold, false, 0.5f, 0.5f);
    addBox(glm::vec3(dx - 0.17f, 5.05f, dz), glm::vec3(0.04f, 0.22f, 0.55f), kGold, false, 0.5f, 0.5f);

    // 门边火把
    addBox(glm::vec3(dx - 0.14f, 3.1f, dz + 2.35f), glm::vec3(0.10f, 0.46f, 0.10f), kIron, false, 0.4f);
    mTorches.push_back({glm::vec3(dx - 0.34f, 3.38f, dz + 2.35f), glm::vec3(-1.0f, 0.55f, 0.0f), 1.2f});
}

// ============================================================================
//  庭院杂物：木桶 / 木箱 / 宝箱 / 断柱 / 碎石
// ============================================================================
void Courtyard::buildProps() {
    auto barrel = [&](const glm::vec3& base, float dia, float hgt, float yawDeg, bool solid) {
        addCylinder(base + glm::vec3(0.0f, hgt * 0.5f, 0.0f), dia, hgt, kWoodMid, true, 0.16f);
        // 上下两道铁箍（略粗的短圆柱，比环网格更像桶箍）
        addCylinder(base + glm::vec3(0.0f, hgt * 0.24f, 0.0f), dia * 1.04f, 0.10f, kIron, false, 0.45f);
        addCylinder(base + glm::vec3(0.0f, hgt * 0.78f, 0.0f), dia * 1.04f, 0.10f, kIron, false, 0.45f);
        // 桶盖 + 桶身木条
        addCylinder(base + glm::vec3(0.0f, hgt + 0.02f, 0.0f), dia * 0.92f, 0.06f, kWoodPale, false, 0.2f);
        for (int i = 0; i < 5; ++i) {
            const float a = yawDeg * 0.01745f + static_cast<float>(i) * 1.2566f;
            addBox(glm::vec3(base.x + std::cos(a) * dia * 0.5f, base.y + hgt * 0.5f, base.z + std::sin(a) * dia * 0.5f),
                   glm::vec3(0.03f, hgt * 0.9f, 0.05f), kWoodDark, false, 0.1f);
        }
        if (solid) addSolidBox(base + glm::vec3(0.0f, hgt * 0.5f, 0.0f), glm::vec3(dia, hgt, dia));
    };

    auto crate = [&](const glm::vec3& base, float size, float yawDeg, bool solid) {
        const glm::vec3 c = base + glm::vec3(0.0f, size * 0.5f, 0.0f);
        addBoxYaw(c, glm::vec3(size, size, size), yawDeg, kWoodMid, true, 0.16f);
        // 四角包边
        const float e = size * 0.5f;
        for (int sx = -1; sx <= 1; sx += 2) {
            for (int sz = -1; sz <= 1; sz += 2) {
                addBoxYaw(c + glm::vec3(static_cast<float>(sx) * e * 0.94f, 0.0f,
                                        static_cast<float>(sz) * e * 0.94f),
                          glm::vec3(size * 0.14f, size * 1.01f, size * 0.14f), yawDeg, kWoodDark, false, 0.1f);
            }
        }
        // 顶盖缝 + 斜撑
        addBoxYaw(c + glm::vec3(0.0f, e * 0.92f, 0.0f), glm::vec3(size * 1.02f, size * 0.06f, size * 0.14f),
                  yawDeg, kWoodPale, false, 0.14f);
        addBoxYaw(c + glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(size * 1.3f, size * 0.10f, size * 0.12f), yawDeg + 38.0f,
                  kWoodDark, false, 0.1f);
        if (solid) addSolidBox(c, glm::vec3(size, size, size));
    };

    // 木桶（沿墙分布；两只作为掩体）
    barrel(glm::vec3(-20.1f, 0.0f, 12.6f), 0.86f, 1.04f, 12.0f, false);
    barrel(glm::vec3(-18.7f, 0.0f, 13.5f), 0.78f, 0.94f, 63.0f, true);
    barrel(glm::vec3(19.4f, 0.0f, 11.2f), 0.84f, 1.02f, 24.0f, false);
    barrel(glm::vec3(20.5f, 0.0f, -3.4f), 0.80f, 0.96f, 88.0f, true);
    barrel(glm::vec3(-19.6f, 0.0f, -12.4f), 0.88f, 1.06f, 41.0f, false);
    barrel(glm::vec3(11.6f, 0.0f, -14.4f), 0.76f, 0.92f, 7.0f, false);
    barrel(glm::vec3(14.9f, 1.02f, -14.5f), 0.70f, 0.86f, 31.0f, false);   // 叠放在上面的小桶

    // 木箱
    crate(glm::vec3(-12.7f, 0.0f, 13.7f), 1.10f, 6.0f, false);
    crate(glm::vec3(-12.7f, 1.10f, 13.6f), 0.86f, 22.0f, false);   // 叠箱
    crate(glm::vec3(-16.4f, 0.0f, -13.4f), 1.02f, 15.0f, false);
    crate(glm::vec3(16.9f, 0.0f, 13.1f), 1.16f, 33.0f, true);
    crate(glm::vec3(7.1f, 0.0f, 14.1f), 0.92f, 51.0f, false);
    crate(glm::vec3(21.1f, 0.0f, 5.4f), 0.98f, 18.0f, true);

    // 宝箱（木箱 + 圆弧盖 + 金饰）
    {
        const glm::vec3 base(-13.6f, 0.0f, 11.6f);
        addBox(base + glm::vec3(0.0f, 0.36f, 0.0f), glm::vec3(1.24f, 0.72f, 0.86f), kWoodMid, true, 0.18f);
        addBoxRotZ(base + glm::vec3(0.0f, 0.82f, 0.0f), glm::vec3(1.28f, 0.30f, 0.90f), 0.0f, kWoodPale, true, 0.2f);
        addBox(base + glm::vec3(0.0f, 0.98f, 0.44f), glm::vec3(1.28f, 0.14f, 0.10f), kGold, false, 0.55f, 0.25f);
        addBox(base + glm::vec3(0.0f, 0.36f, 0.45f), glm::vec3(0.26f, 0.30f, 0.08f), kGold, false, 0.55f, 0.3f);
    }

    // 断柱残骸（中央偏左，作为掩体）
    {
        const glm::vec3 c(-2.6f, 0.0f, 8.2f);
        addBox(c + glm::vec3(0.0f, 0.20f, 0.0f), glm::vec3(1.5f, 0.40f, 1.5f), kStoneLight, true, 0.16f);
        addCylinder(c + glm::vec3(0.0f, 0.85f, 0.0f), 0.92f, 1.0f, kStoneWarm, true, 0.14f);
        addBoxRotZ(c + glm::vec3(0.10f, 1.42f, 0.0f), glm::vec3(0.94f, 0.22f, 0.94f), 8.0f, kStoneMid, true, 0.16f);
        addSolidBox(c + glm::vec3(0.0f, 0.75f, 0.0f), glm::vec3(1.5f, 1.5f, 1.5f));
        // 散落的碎石
        for (int i = 0; i < 5; ++i) {
            const float a = hash01(i, 1, 131) * 6.2831853f;
            const float r = 0.9f + 0.8f * hash01(i, 2, 137);
            addBoxRotZ(c + glm::vec3(std::cos(a) * r, 0.16f, std::sin(a) * r),
                       glm::vec3(0.36f + 0.3f * hash01(i, 3, 139), 0.30f, 0.34f),
                       hash01(i, 4, 149) * 60.0f, kStoneDark, false, 0.14f);
        }
    }

    // 散落的单块石头（纯装饰，不挡路）
    for (int i = 0; i < 9; ++i) {
        const float x = -19.0f + 38.0f * hash01(i, 5, 151);
        const float z = -12.5f + 25.0f * hash01(i, 6, 157);
        addBoxRotZ(glm::vec3(x, 0.15f, z), glm::vec3(0.28f + 0.26f * hash01(i, 7, 163), 0.24f, 0.26f),
                   hash01(i, 8, 167) * 90.0f, glm::mix(kStoneMid, kStoneDark, hash01(i, 9, 173)), false, 0.12f);
    }
}

// ============================================================================
//  藤蔓 / 常春藤（墙面、墙顶垂下的藤条）
// ============================================================================
void Courtyard::buildVines() {
    auto leaf = [&](const glm::vec3& p, float size, float yawDeg, float rollDeg, int seed) {
        const glm::vec4 c = glm::mix(kMoss, kGrass, hash01(seed, 1, 179));
        addBoxYaw(glm::vec3(p.x, p.y, p.z), glm::vec3(size * 0.55f, size * 0.16f, size),
                  yawDeg, c, false, 0.05f);
        (void)rollDeg;
    };

    // 墙面常春藤：左右墙 + 后墙，各生成若干丛
    for (int wall = 0; wall < 3; ++wall) {
        for (int cluster = 0; cluster < 4; ++cluster) {
            float ax = 0.0f;
            float az = 0.0f;
            float nx = 0.0f;
            float nz = 0.0f;
            if (wall == 0) {          // 左墙（内表面朝 +x）
                ax = -23.2f;
                az = -13.0f + static_cast<float>(cluster) * 6.2f + hash01(cluster, wall, 181) * 2.0f;
                nx = 1.0f;
            } else if (wall == 1) {   // 右墙（内表面朝 -x）
                ax = 23.2f;
                az = -12.0f + static_cast<float>(cluster) * 6.0f + hash01(cluster, wall, 191) * 2.0f;
                nx = -1.0f;
            } else {                  // 后墙（内表面朝 +z）
                ax = -21.0f + static_cast<float>(cluster) * 10.0f + hash01(cluster, wall, 193) * 3.0f;
                az = -16.0f;
                nz = 1.0f;
            }

            // 主藤：从墙顶垂下来
            const float top = 5.2f - 1.4f * hash01(cluster, wall, 197);
            const float bottom = 0.9f + 1.6f * hash01(cluster, wall, 199);
            addBeam(glm::vec3(ax, top, az), glm::vec3(ax + nx * 0.05f, bottom, az + nz * 0.05f), 0.06f, kMossDark,
                    false, 0.05f);

            const int leaves = 6 + static_cast<int>(hash01(cluster, wall, 211) * 3.0f);
            for (int i = 0; i < leaves; ++i) {
                const float t = static_cast<float>(i) / static_cast<float>(std::max(leaves - 1, 1));
                const float y = bottom + (top - bottom) * t;
                const float offA = hash01(cluster * 17 + i, wall, 223) * 6.2831853f;
                const float spread = 0.35f + 0.85f * hash01(cluster * 19 + i, wall, 227);
                const glm::vec3 p(ax + nx * (0.10f + 0.06f * hash01(i, cluster, 229)) + std::cos(offA) * spread *
                                         (1.0f - std::abs(nx)),
                                  y, az + nz * (0.10f + 0.06f * hash01(i, cluster, 233)) +
                                         std::sin(offA) * spread * (1.0f - std::abs(nz)));
                leaf(p, 0.30f + 0.34f * hash01(i, cluster, 239),
                     hash01(i, cluster, 241) * 180.0f, 0.0f, cluster * 31 + i);
            }
        }
    }

    // 墙顶垂下的长藤（参考图上沿那一圈绿色）
    for (int i = 0; i < 10; ++i) {
        const float side = (i % 2 == 0) ? -1.0f : 1.0f;
        float x = 0.0f;
        float z = 0.0f;
        float y = 5.35f;
        if (i < 8) {
            x = side * 23.1f;
            z = -14.0f + static_cast<float>(i) * 3.6f;
        } else {
            x = -18.0f + static_cast<float>(i - 8) * 6.0f;
            z = -16.0f;
            y = 7.1f;
        }
        const float len = 0.9f + 1.9f * hash01(i, 0, 251);
        addBeam(glm::vec3(x, y, z), glm::vec3(x, y - len, z), 0.05f, kMossDark, false, 0.05f);
        for (int k = 0; k < 4; ++k) {
            const float t = (static_cast<float>(k) + 0.6f) / 4.4f;
            leaf(glm::vec3(x + (hash01(i, k, 257) - 0.5f) * 0.5f, y - len * t, z + (hash01(i, k, 263) - 0.5f) * 0.5f),
                 0.34f + 0.3f * hash01(i, k, 269), hash01(i, k, 271) * 180.0f, 0.0f, i * 7 + k);
        }
    }
}

// ============================================================================
//  墙上的火把
// ============================================================================
void Courtyard::buildTorches() {
    auto wallTorch = [&](const glm::vec3& wallPoint, const glm::vec3& outDir, float phase) {
        // 托架（伸出来的铁臂）
        addBeam(wallPoint, wallPoint + outDir * 0.42f, 0.07f, kIron, false, 0.4f);
        const glm::vec3 cup = wallPoint + outDir * 0.42f;
        addCylinder(cup + glm::vec3(0.0f, 0.10f, 0.0f), 0.20f, 0.18f, kIron, false, 0.45f);
        // 火把木柄（斜插进杯口）
        addBeam(cup + glm::vec3(0.0f, 0.02f, 0.0f), cup + glm::vec3(0.0f, -0.62f, 0.0f), 0.09f, kWoodDark, false,
                0.15f);
        mTorches.push_back({cup + glm::vec3(0.0f, 0.30f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f), phase});
    };

    wallTorch(glm::vec3(-23.3f, 2.35f, -7.5f), glm::vec3(1.0f, 0.0f, 0.0f), 0.7f);
    wallTorch(glm::vec3(-23.3f, 2.35f, 5.5f), glm::vec3(1.0f, 0.0f, 0.0f), 3.4f);
    wallTorch(glm::vec3(23.3f, 2.35f, -8.5f), glm::vec3(-1.0f, 0.0f, 0.0f), 1.9f);
    wallTorch(glm::vec3(23.3f, 2.35f, 8.5f), glm::vec3(-1.0f, 0.0f, 0.0f), 5.1f);
    wallTorch(glm::vec3(-9.5f, 3.6f, -16.1f), glm::vec3(0.0f, 0.0f, 1.0f), 2.6f);
    wallTorch(glm::vec3(9.5f, 3.6f, -16.1f), glm::vec3(0.0f, 0.0f, 1.0f), 4.3f);
}

// ============================================================================
//  每帧动态特效
// ============================================================================
void Courtyard::emitTorches(std::vector<RenderObject>& transparent, float time) const {
    for (const Torch& t : mTorches) {
        const float flicker = 0.86f + 0.14f * std::sin(time * 11.0f + t.phase) +
                              0.06f * std::sin(time * 23.0f + t.phase * 2.3f);
        const glm::vec3 d = glm::normalize(t.dir);

        RenderObject outer;
        outer.mesh = &prims::cone();
        outer.color = glm::vec4(kFlameEdge, 0.55f);
        outer.alpha = 0.55f;
        outer.emissive = 1.5f;
        outer.castShadow = false;
        glm::mat4 m = glm::translate(glm::mat4(1.0f), t.base + d * (0.20f * flicker));
        m = glm::scale(m, glm::vec3(0.26f * flicker, 0.52f * flicker, 0.26f * flicker));
        outer.model = m;
        transparent.push_back(outer);

        RenderObject core;
        core.mesh = &prims::cone();
        core.color = glm::vec4(kFlameCore, 1.0f);
        core.emissive = 2.4f;
        core.castShadow = false;
        m = glm::translate(glm::mat4(1.0f), t.base + d * (0.14f * flicker));
        m = glm::scale(m, glm::vec3(0.13f * flicker, 0.30f * flicker, 0.13f * flicker));
        core.model = m;
        transparent.push_back(core);

        RenderObject glow;
        glow.mesh = &prims::sphere();
        glow.color = glm::vec4(1.0f, 0.66f, 0.30f, 0.16f);
        glow.alpha = 0.16f;
        glow.emissive = 1.1f;
        glow.castShadow = false;
        m = glm::translate(glm::mat4(1.0f), t.base + d * 0.12f);
        m = glm::scale(m, glm::vec3(1.1f));
        glow.model = m;
        transparent.push_back(glow);
    }
}

void Courtyard::emitShafts(std::vector<RenderObject>& transparent) const {
    for (const Shaft& s : mShafts) {
        RenderObject beam;
        beam.mesh = &prims::cone();
        beam.color = glm::vec4(s.color, s.alpha);
        beam.alpha = s.alpha;
        beam.emissive = 0.85f;
        beam.castShadow = false;
        // 圆锥：底面在本地 -Y、锥尖在 +Y → 用 alignYMat(base, apex) 让宽端落地
        beam.model = alignYMat(s.base, s.apex, s.diameter);
        transparent.push_back(beam);
    }
}

void Courtyard::emitSunPools(std::vector<RenderObject>& transparent, float time) const {
    for (const Patch& p : mPools) {
        const float pulse = 0.85f + 0.15f * std::sin(time * 0.9f + p.pos.x * 0.3f);
        RenderObject disc;
        disc.mesh = &prims::cylinder();
        disc.color = glm::vec4(p.color, p.alpha * pulse);
        disc.alpha = p.alpha * pulse;
        disc.emissive = 0.75f;
        disc.castShadow = false;
        disc.model = boxMat(glm::vec3(p.pos.x, p.pos.y, p.pos.z), glm::vec3(p.radius * 2.0f, 0.02f, p.radius * 2.0f));
        transparent.push_back(disc);
    }
}

void Courtyard::emitDust(std::vector<RenderObject>& transparent, float time) const {
    // 阳光里的浮尘：只出现在光束大致范围内，缓慢上升 + 横向漂移
    for (int i = 0; i < 54; ++i) {
        const int anchor = i % 4;
        const glm::vec3 base = mShafts.empty() ? glm::vec3(0.0f) : mShafts[static_cast<size_t>(anchor)].base;
        const float ang = hash01(i, 1, 277) * 6.2831853f;
        const float radius = 0.6f + 2.4f * hash01(i, 2, 281);
        const float speed = 0.10f + 0.16f * hash01(i, 3, 283);
        const float phase = std::fmod(time * speed + hash01(i, 4, 293), 1.0f);
        const float y = 0.2f + 5.6f * phase;
        const float x = base.x + std::cos(ang) * radius + std::sin(time * 0.32f + i) * 0.35f;
        const float z = base.z + std::sin(ang) * radius + std::cos(time * 0.27f + i * 0.7f) * 0.35f;
        const float size = 0.045f + 0.045f * hash01(i, 5, 307);
        const float fade = (1.0f - phase) * 0.55f + 0.15f;

        RenderObject mote;
        mote.mesh = &prims::sphere();
        mote.color = glm::vec4(1.0f, 0.95f, 0.78f, fade);
        mote.alpha = fade;
        mote.emissive = 1.6f;
        mote.castShadow = false;
        mote.model = boxMat(glm::vec3(x, y, z), glm::vec3(size));
        transparent.push_back(mote);
    }
}

} // namespace kese
