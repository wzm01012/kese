#include "game/CityBlock.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

namespace kese {
namespace {

constexpr float kPi = 3.14159265358979f;

// —— 路网尺寸（世界米，未缩放）——
constexpr float kAvenueHalf = 6.6f;    // 南北向大道半宽（x）
constexpr float kStreetHalf = 5.3f;    // 东西向街道半宽（z）
constexpr float kWalkW = 2.7f;         // 人行道宽
constexpr float kWalkX = kAvenueHalf + kWalkW;   // 9.3：街区西 / 东边界
constexpr float kWalkZ = kStreetHalf + kWalkW;   // 8.0：街区北 / 南临街面
constexpr float kRoadY = 0.10f;        // 路面顶
constexpr float kWalkY = 0.24f;        // 人行道顶（路缘高 0.14）
constexpr float kGreenFloorH = 3.4f;   // 底层店面高
constexpr float kUpperFloorH = 2.75f;  // 标准层高

// —— 调色板（参考图：暖色砖楼 + 灰蓝沥青 + 米灰人行道）——
const glm::vec4 kAsphalt(0.215f, 0.220f, 0.240f, 1.0f);
const glm::vec4 kAsphaltLight(0.255f, 0.262f, 0.282f, 1.0f);
const glm::vec4 kAsphaltDark(0.175f, 0.180f, 0.198f, 1.0f);
const glm::vec4 kLineWhite(0.90f, 0.90f, 0.86f, 1.0f);
const glm::vec4 kLineYellow(0.86f, 0.71f, 0.28f, 1.0f);
const glm::vec4 kWalkLight(0.575f, 0.575f, 0.555f, 1.0f);
const glm::vec4 kWalkMid(0.520f, 0.520f, 0.500f, 1.0f);
const glm::vec4 kWalkDark(0.455f, 0.455f, 0.440f, 1.0f);
const glm::vec4 kCurb(0.660f, 0.655f, 0.630f, 1.0f);
const glm::vec4 kStoneTile(0.600f, 0.575f, 0.530f, 1.0f);
const glm::vec4 kStoneTrim(0.690f, 0.665f, 0.615f, 1.0f);
const glm::vec4 kGlass(0.145f, 0.205f, 0.265f, 1.0f);
const glm::vec4 kGlassShop(0.190f, 0.290f, 0.330f, 1.0f);
const glm::vec4 kWindowFrame(0.720f, 0.700f, 0.660f, 1.0f);
const glm::vec4 kMetalDark(0.235f, 0.245f, 0.260f, 1.0f);
const glm::vec4 kMetal(0.380f, 0.395f, 0.410f, 1.0f);
const glm::vec4 kTrunk(0.300f, 0.225f, 0.155f, 1.0f);
const glm::vec4 kLeaf(0.280f, 0.445f, 0.225f, 1.0f);
const glm::vec4 kLeafLight(0.355f, 0.520f, 0.250f, 1.0f);
const glm::vec4 kLeafDark(0.205f, 0.350f, 0.180f, 1.0f);
const glm::vec4 kSoil(0.230f, 0.195f, 0.155f, 1.0f);
const glm::vec4 kHedge(0.245f, 0.375f, 0.205f, 1.0f);
const glm::vec4 kWater(0.240f, 0.420f, 0.480f, 0.66f);
const glm::vec4 kSkyline(0.545f, 0.600f, 0.680f, 1.0f);
const glm::vec4 kSkylineWarm(0.615f, 0.560f, 0.520f, 1.0f);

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

const Mesh* meshForKind(int kind) {
    switch (kind) {
    case 1: return &prims::cylinder();
    case 2: return &prims::sphere();
    case 3: return &prims::cone();
    case 4: return &prims::torus();
    default: return &prims::cube();
    }
}

// 把本地 +Y 轴对齐到 a→b 的圆柱矩阵（网格：直径 1、高 1、轴向 Y）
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

} // namespace

// ============================================================================
//  构建入口
// ============================================================================
void CityBlock::build(const GameParams& params) {
    mAtmosphere = params.cityAtmosphere;   // V1.10.29：黄昏氛围开关
    mPieces.clear();
    mSolids.clear();
    mSpawns.clear();
    mBuildingCount = 0;
    mWindowCount = 0;
    mEnterableCount = 0;
    mCrosswalkCount = 0;
    mLampCount = 0;
    mCarCount = 0;
    mCarRects.clear();
    mTreeCount = 0;
    mBinCount = 0;
    mLotCount = 0;
    mOpenArea = 0.0f;

    mWidth = 48.0f;
    mDepth = 34.0f;
    mHeight = 11.5f;
    mScale = glm::vec3(glm::clamp(params.roomWidth, 12.0f, 90.0f) / mWidth,
                       glm::clamp(params.roomHeight, 3.0f, 24.0f) / mHeight,
                       glm::clamp(params.roomDepth, 12.0f, 90.0f) / mDepth);
    mScaleMat = glm::scale(glm::mat4(1.0f), mScale);

    // 玩家出生在南侧马路中央（z=15.2），面朝路口。
    // V1.10.23：四个出怪点全部挪到马路 / 十字路口这类开阔处（每个点周围 ≥2.5 m 无静态碰撞体），
    // 不再贴楼、不挨停着的车、不进后巷；四点为「西街 / 东街 / 北大道 / 路口中心」，
    // 距楼体（|x|≥9.3 或 |z|≥8.0）与围墙都留足净空，`--verify` 有逐点断言。
    mPlayerSpawn = glm::vec3(0.0f, 0.0f, 15.2f);
    mSpawns = {
        glm::vec3(-14.0f, 0.0f, 0.0f),   // 西侧街道（路口以西 14 m，街心）
        glm::vec3(14.0f, 0.0f, 0.0f),    // 东侧街道（路口以东 14 m，街心）
        glm::vec3(0.0f, 0.0f, -13.0f),   // 北侧大道（楼排之间的大道正中）
        glm::vec3(0.0f, 0.0f, 0.0f),     // 十字路口中心
    };

    buildGround();
    buildRoads();
    buildSidewalks();
    buildMarkings();
    // —— 四个街区的楼排（沿东西向街道成排，转角楼正对南北大道）——
    // V1.10.9：西北街区拆掉最西侧那栋（原 A 栋 x -24..-19.4），腾出的地块做成围墙停车场
    const BuildingSpec northWest[] = {
        {-19.4f, -16.0f, 5, {0.620f, 0.455f, 0.330f, 1.0f}, {0.180f, 0.330f, 0.250f, 1.0f}, 0, 1, 23},
    };
    buildBuildingRow(kWalkZ * -1.0f, -17.0f, 1, northWest, 1);
    // 两个楼排之间的后巷（可走进去的死巷：垃圾箱 / 管道 / 后墙）
    {
        const float ax0 = -16.0f;
        const float ax1 = -14.2f;
        addBox(glm::vec3((ax0 + ax1) * 0.5f, 0.16f, -12.4f), glm::vec3(ax1 - ax0, 0.14f, 8.6f), kAsphaltDark, false,
               0.06f);
        addBox(glm::vec3((ax0 + ax1) * 0.5f, 1.9f, -15.9f), glm::vec3(ax1 - ax0, 3.8f, 0.45f), kWalkDark, true, 0.15f);
        addSolidBox(glm::vec3((ax0 + ax1) * 0.5f, 2.0f, -16.1f), glm::vec3(ax1 - ax0, 4.0f, 0.8f));
        addBox(glm::vec3((ax0 + ax1) * 0.5f, 3.9f, -12.4f), glm::vec3(ax1 - ax0, 0.25f, 8.6f), kMetalDark, false, 0.2f);
        // V1.10.10：把巷底与地图北边界之间的细缝补实（视觉与碰撞都不留缝）
        addBox(glm::vec3((ax0 + ax1) * 0.5f, 1.9f, -16.84f), glm::vec3(ax1 - ax0, 3.8f, 0.32f), kWalkDark, true, 0.15f);
        addSolidBox(glm::vec3((ax0 + ax1) * 0.5f, 2.0f, -16.84f), glm::vec3(ax1 - ax0, 4.0f, 0.34f));
        // 巷子里的垃圾箱与管道
        addBox(glm::vec3(-15.5f, 0.75f, -14.6f), glm::vec3(1.15f, 1.0f, 1.7f), kMetal, true, 0.35f);
        addSolidBox(glm::vec3(-15.5f, 0.75f, -14.6f), glm::vec3(1.2f, 1.5f, 1.75f));
        for (int i = 0; i < 3; ++i) {
            addBeam(glm::vec3(-16.05f + 0.06f, 0.0f, -15.4f + static_cast<float>(i) * 2.4f),
                    glm::vec3(-16.05f + 0.06f, 3.6f, -15.4f + static_cast<float>(i) * 2.4f), 0.14f, kMetal, false,
                    0.3f);
        }
    }
    const BuildingSpec northWestCorner[] = {
        {-14.2f, -9.3f, 4, {0.505f, 0.300f, 0.290f, 1.0f}, {0.160f, 0.290f, 0.460f, 1.0f}, 1, 2, 37},
    };
    buildBuildingRow(-8.0f, -17.0f, 1, northWestCorner, 1);
    // V1.10.9：东北街区拆掉中间那栋（原 E 栋 x 14.5..19.4），做成两栋楼之间的口袋停车场
    const BuildingSpec northEast[] = {
        {9.3f, 14.5f, 5, {0.590f, 0.360f, 0.290f, 1.0f}, {0.230f, 0.230f, 0.250f, 1.0f}, 0, 2, 41},
        {19.4f, 24.0f, 5, {0.470f, 0.315f, 0.300f, 1.0f}, {0.190f, 0.360f, 0.330f, 1.0f}, 0, 1, 67},
    };
    buildBuildingRow(-8.0f, -17.0f, 1, northEast, 2);
    // V1.10.9：西南街区拆掉中间那栋（原 H 栋 x -18.8..-13.6），街角广场向西扩成一片
    const BuildingSpec southWest[] = {
        {-24.0f, -18.8f, 4, {0.575f, 0.335f, 0.275f, 1.0f}, {0.520f, 0.210f, 0.170f, 1.0f}, 0, 3, 71},
    };
    buildBuildingRow(8.0f, 17.0f, -1, southWest, 1);
    // V1.10.9：东南街区拆掉最东侧那栋（原 K 栋 x 19.2..24），做成带围栏的口袋公园
    const BuildingSpec southEast[] = {
        {9.3f, 14.3f, 4, {0.610f, 0.400f, 0.300f, 1.0f}, {0.640f, 0.270f, 0.160f, 1.0f}, 1, 2, 89},
        {14.3f, 19.2f, 5, {0.480f, 0.365f, 0.345f, 1.0f}, {0.200f, 0.320f, 0.430f, 1.0f}, 0, 1, 97},
    };
    buildBuildingRow(8.0f, 17.0f, -1, southEast, 2);
    // 转角楼的临大道侧立面（让南北大道两侧也有窗，而不是光板墙）
    addSideWindows(-9.3f, 1, -16.6f, -8.3f, 12.0f, {0.505f, 0.300f, 0.290f, 1.0f});
    addSideWindows(9.3f, -1, -16.6f, -8.3f, 14.6f, {0.590f, 0.360f, 0.290f, 1.0f});
    addSideWindows(9.3f, -1, 8.3f, 16.6f, 12.0f, {0.610f, 0.400f, 0.300f, 1.0f});

    buildPlaza();
    buildOpenLots();
    buildStreetFurniture();
    buildCars();
    buildSkyline();
    buildPerimeter();
}

glm::vec3 CityBlock::spawn(int index) const {
    if (mSpawns.empty()) return glm::vec3(0.0f);
    const int n = static_cast<int>(mSpawns.size());
    const glm::vec3 p = mSpawns[static_cast<size_t>(((index % n) + n) % n)];
    return glm::vec3(p.x * mScale.x, 0.0f, p.z * mScale.z);
}

void CityBlock::collectSolids(std::vector<Aabb>& out) const {
    out.reserve(out.size() + mSolids.size());
    for (const Aabb& box : mSolids) {
        Aabb scaled;
        scaled.min = box.min * mScale;
        scaled.max = box.max * mScale;
        out.push_back(scaled);
    }
}

void CityBlock::addGlow(const glm::vec3& pos, float size, const glm::vec4& color) {
    if (!mAtmosphere) return;   // V1.10.29：关氛围时不生成光晕
    mGlows.push_back({pos, size, color});
}

void CityBlock::buildRenderObjects(std::vector<RenderObject>& opaque, std::vector<RenderObject>& transparent,
                                   float time, const glm::vec3& cameraPos) const {
    (void)time;
    (void)cameraPos;
    const size_t opaqueBegin = opaque.size();
    const size_t transparentBegin = transparent.size();

    opaque.reserve(opaque.size() + mPieces.size() + 32);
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

    // V1.10.29：灯光 / 招牌的光晕（低 alpha 自发光球，只走透明队列，不进阴影）
    for (const Glow& glow : mGlows) {
        RenderObject halo;
        halo.mesh = &prims::sphere();
        halo.color = glm::vec4(glm::vec3(glow.color), 0.055f);
        halo.alpha = 0.055f;
        halo.emissive = 0.85f;
        halo.specular = 0.0f;
        halo.castShadow = false;
        halo.model = glm::translate(glm::mat4(1.0f), glow.pos) * glm::scale(glm::mat4(1.0f), glm::vec3(glow.size));
        transparent.push_back(halo);
    }

    for (size_t i = opaqueBegin; i < opaque.size(); ++i) opaque[i].model = mScaleMat * opaque[i].model;
    for (size_t i = transparentBegin; i < transparent.size(); ++i) {
        transparent[i].model = mScaleMat * transparent[i].model;
    }
}

// ============================================================================
//  构建辅助
// ============================================================================
void CityBlock::addBox(const glm::vec3& center, const glm::vec3& size, const glm::vec4& color, bool castShadow,
                       float specular, float emissive) {
    mPieces.push_back({0, boxMat(center, size), color, specular, emissive, castShadow});
}

void CityBlock::addBoxYaw(const glm::vec3& center, const glm::vec3& size, float yawDeg, const glm::vec4& color,
                          bool castShadow, float specular, float emissive) {
    glm::mat4 m = glm::translate(glm::mat4(1.0f), center);
    m = glm::rotate(m, glm::radians(yawDeg), glm::vec3(0.0f, 1.0f, 0.0f));
    m = glm::scale(m, size);
    mPieces.push_back({0, m, color, specular, emissive, castShadow});
}

void CityBlock::addBoxRotX(const glm::vec3& center, const glm::vec3& size, float rotXDeg, const glm::vec4& color,
                           bool castShadow, float specular, float emissive) {
    glm::mat4 m = glm::translate(glm::mat4(1.0f), center);
    m = glm::rotate(m, glm::radians(rotXDeg), glm::vec3(1.0f, 0.0f, 0.0f));
    m = glm::scale(m, size);
    mPieces.push_back({0, m, color, specular, emissive, castShadow});
}

void CityBlock::addBoxRotZ(const glm::vec3& center, const glm::vec3& size, float rotZDeg, const glm::vec4& color,
                           bool castShadow, float specular, float emissive) {
    glm::mat4 m = glm::translate(glm::mat4(1.0f), center);
    m = glm::rotate(m, glm::radians(rotZDeg), glm::vec3(0.0f, 0.0f, 1.0f));
    m = glm::scale(m, size);
    mPieces.push_back({0, m, color, specular, emissive, castShadow});
}

void CityBlock::addCylinder(const glm::vec3& center, float diameter, float height, const glm::vec4& color,
                            bool castShadow, float specular, float emissive) {
    mPieces.push_back({1, boxMat(center, glm::vec3(diameter, height, diameter)), color, specular, emissive,
                       castShadow});
}

void CityBlock::addDiscXZ(const glm::vec3& center, float sizeX, float sizeZ, float thickness, const glm::vec4& color,
                          bool castShadow, float specular, float emissive) {
    mPieces.push_back({1, boxMat(center, glm::vec3(sizeX, thickness, sizeZ)), color, specular, emissive,
                       castShadow});
}

void CityBlock::addSphere(const glm::vec3& center, const glm::vec3& diameterXYZ, const glm::vec4& color,
                          bool castShadow, float specular, float emissive) {
    mPieces.push_back({2, boxMat(center, diameterXYZ), color, specular, emissive, castShadow});
}

void CityBlock::addCone(const glm::vec3& center, float diameter, float height, const glm::vec4& color,
                        bool castShadow, float specular, float emissive) {
    mPieces.push_back({3, boxMat(center, glm::vec3(diameter, height, diameter)), color, specular, emissive,
                       castShadow});
}

void CityBlock::addBeam(const glm::vec3& a, const glm::vec3& b, float diameter, const glm::vec4& color,
                        bool castShadow, float specular, float emissive) {
    mPieces.push_back({1, alignYMat(a, b, diameter), color, specular, emissive, castShadow});
}

void CityBlock::addSolidBox(const glm::vec3& center, const glm::vec3& size) {
    mSolids.push_back({center - size * 0.5f, center + size * 0.5f});
}

void CityBlock::addSolidAabb(const glm::vec3& mn, const glm::vec3& mx) {
    mSolids.push_back({mn, mx});
}

// ============================================================================
//  地面 / 路面 / 人行道
// ============================================================================
void CityBlock::buildGround() {
    // 场地基底（人行道底下的一层，避免缝隙里看到天空）
    addBox(glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(48.0f, 0.10f, 34.0f), kAsphaltDark, false, 0.04f);
    // 远景城市地面：把地平线补满，不让视角外面露出清屏色
    addBox(glm::vec3(0.0f, -0.06f, 0.0f), glm::vec3(150.0f, 0.10f, 120.0f), glm::vec4(0.32f, 0.33f, 0.31f, 1.0f),
           false, 0.03f);
}

void CityBlock::buildRoads() {
    // 南北大道（x∈[-6.6,6.6]）
    addBox(glm::vec3(0.0f, kRoadY * 0.5f, 0.0f), glm::vec3(kAvenueHalf * 2.0f, kRoadY, 34.0f), kAsphalt, false, 0.10f);
    // 东西街道（z∈[-5.3,5.3]），路口与大道重叠处同高，不会打架（同一平面只留下一层）
    addBox(glm::vec3(-(kAvenueHalf + 24.0f) * 0.5f, kRoadY * 0.5f, 0.0f),
           glm::vec3(24.0f - kAvenueHalf, kRoadY, kStreetHalf * 2.0f), kAsphalt, false, 0.10f);
    addBox(glm::vec3((kAvenueHalf + 24.0f) * 0.5f, kRoadY * 0.5f, 0.0f),
           glm::vec3(24.0f - kAvenueHalf, kRoadY, kStreetHalf * 2.0f), kAsphalt, false, 0.10f);

    // 路面修补斑块（沥青补丁 / 磨损），让大片路面不是一个纯色平面
    for (int i = 0; i < 42; ++i) {
        const float px = -23.0f + 46.0f * hash01(i, 1, 211);
        const float pz = -16.0f + 32.0f * hash01(i, 3, 223);
        const bool onAvenue = std::abs(px) < kAvenueHalf;
        const bool onStreet = std::abs(pz) < kStreetHalf;
        if (!onAvenue && !onStreet) continue;
        const float sx = 0.9f + 2.6f * hash01(i, 5, 227);
        const float sz = 0.7f + 2.2f * hash01(i, 7, 229);
        const glm::vec4 c = glm::mix(kAsphaltLight, kAsphaltDark, hash01(i, 9, 233));
        addBoxYaw(glm::vec3(px, kRoadY + 0.002f, pz), glm::vec3(sx, 0.006f, sz), hash01(i, 11, 239) * 180.0f, c, false,
                  0.07f);
    }
    // 井盖
    addCylinder(glm::vec3(-2.3f, kRoadY + 0.012f, 2.1f), 1.05f, 0.03f, glm::vec4(0.26f, 0.26f, 0.26f, 1.0f), false,
                0.45f);
    addCylinder(glm::vec3(3.4f, kRoadY + 0.012f, -9.6f), 0.95f, 0.03f, glm::vec4(0.26f, 0.26f, 0.26f, 1.0f), false,
                0.45f);
}

void CityBlock::buildSidewalks() {
    // 大道两侧（z 从 ±5.3 到 ±17，转角由这段覆盖）
    for (int sx = -1; sx <= 1; sx += 2) {
        const float cx = static_cast<float>(sx) * (kAvenueHalf + kWalkW * 0.5f);
        for (int sz = -1; sz <= 1; sz += 2) {
            const float z0 = static_cast<float>(sz) * kStreetHalf;
            const float z1 = static_cast<float>(sz) * 17.0f;
            const float zc = (z0 + z1) * 0.5f;
            addBox(glm::vec3(cx, kWalkY * 0.5f, zc), glm::vec3(kWalkW, kWalkY, std::abs(z1 - z0)), kWalkMid, false,
                   0.08f);
        }
    }
    // 街道两侧（x 从 ±9.3 到 ±24）
    for (int sz = -1; sz <= 1; sz += 2) {
        const float cz = static_cast<float>(sz) * (kStreetHalf + kWalkW * 0.5f);
        for (int sx = -1; sx <= 1; sx += 2) {
            const float x0 = static_cast<float>(sx) * kWalkX;
            const float x1 = static_cast<float>(sx) * 24.0f;
            const float xc = (x0 + x1) * 0.5f;
            addBox(glm::vec3(xc, kWalkY * 0.5f, cz), glm::vec3(std::abs(x1 - x0), kWalkY, kWalkW), kWalkMid, false,
                   0.08f);
        }
    }

    // 人行道分块（浅 / 深灰交替，铺装感）
    for (int i = 0; i < 84; ++i) {
        const float px = -23.6f + 47.2f * hash01(i, 1, 241);
        const float pz = -16.6f + 33.2f * hash01(i, 3, 251);
        const bool onAvenueWalk = std::abs(std::abs(px) - (kAvenueHalf + kWalkW * 0.5f)) < kWalkW * 0.5f;
        const bool onStreetWalk = std::abs(std::abs(pz) - (kStreetHalf + kWalkW * 0.5f)) < kWalkW * 0.5f;
        if (!onAvenueWalk && !onStreetWalk) continue;
        if (onAvenueWalk && std::abs(pz) < kStreetHalf) continue;
        if (onStreetWalk && std::abs(px) < kAvenueHalf) continue;
        const glm::vec4 c = glm::mix(kWalkLight, kWalkDark, hash01(i, 5, 257));
        addBox(glm::vec3(px, kWalkY + 0.006f, pz),
               glm::vec3(1.1f + 0.9f * hash01(i, 7, 263), 0.012f, 1.1f + 0.9f * hash01(i, 9, 269)), c, false, 0.06f);
    }

    // 路缘石：沿所有路面边界（比人行道略高一点，形成清楚的台阶线）
    const float curbY = kWalkY + 0.005f;
    for (int sx = -1; sx <= 1; sx += 2) {
        const float cx = static_cast<float>(sx) * (kAvenueHalf + 0.09f);
        for (int sz = -1; sz <= 1; sz += 2) {
            const float z0 = static_cast<float>(sz) * kStreetHalf;
            const float z1 = static_cast<float>(sz) * 17.0f;
            addBox(glm::vec3(cx, curbY * 0.5f, (z0 + z1) * 0.5f), glm::vec3(0.18f, curbY, std::abs(z1 - z0)), kCurb,
                   false, 0.22f);
        }
    }
    for (int sz = -1; sz <= 1; sz += 2) {
        const float cz = static_cast<float>(sz) * (kStreetHalf + 0.09f);
        for (int sx = -1; sx <= 1; sx += 2) {
            const float x0 = static_cast<float>(sx) * kAvenueHalf;
            const float x1 = static_cast<float>(sx) * 24.0f;
            addBox(glm::vec3((x0 + x1) * 0.5f, curbY * 0.5f, cz), glm::vec3(std::abs(x1 - x0), curbY, 0.18f), kCurb,
                   false, 0.22f);
        }
    }
}

// ============================================================================
//  路面标线：双黄线 / 车道虚线 / 斑马线 / 停止线
// ============================================================================
void CityBlock::buildMarkings() {
    const float my = kRoadY + 0.012f;

    // 双黄中心线（路口与斑马线范围内不画）
    for (int s = -1; s <= 1; s += 2) {
        const float z0 = static_cast<float>(s) * 7.3f;
        const float z1 = static_cast<float>(s) * 16.8f;
        for (int k = -1; k <= 1; k += 2) {
            addBox(glm::vec3(static_cast<float>(k) * 0.20f, my, (z0 + z1) * 0.5f),
                   glm::vec3(0.12f, 0.02f, std::abs(z1 - z0)), kLineYellow, false, 0.18f);
        }
        const float x0 = static_cast<float>(s) * 8.6f;
        const float x1 = static_cast<float>(s) * 23.6f;
        for (int k = -1; k <= 1; k += 2) {
            addBox(glm::vec3((x0 + x1) * 0.5f, my, static_cast<float>(k) * 0.20f),
                   glm::vec3(std::abs(x1 - x0), 0.02f, 0.12f), kLineYellow, false, 0.18f);
        }
    }

    // 车道虚线（大道 x=±3.4，街道 z=±2.65）
    for (int lane = -1; lane <= 1; lane += 2) {
        for (int s = -1; s <= 1; s += 2) {
            for (float z = 16.2f * static_cast<float>(s); std::abs(z) > kStreetHalf + 1.4f;
                 z -= 3.6f * static_cast<float>(s)) {
                if (std::abs(z) > 16.4f) continue;
                addBox(glm::vec3(static_cast<float>(lane) * 3.4f, my, z), glm::vec3(0.14f, 0.02f, 2.2f), kLineWhite,
                       false, 0.15f);
            }
            for (float x = 23.4f * static_cast<float>(s); std::abs(x) > kAvenueHalf + 1.4f;
                 x -= 3.6f * static_cast<float>(s)) {
                if (std::abs(x) > 23.6f) continue;
                addBox(glm::vec3(x, my, static_cast<float>(lane) * 2.65f), glm::vec3(2.2f, 0.02f, 0.14f), kLineWhite,
                       false, 0.15f);
            }
        }
    }

    // 斑马线 ×4：贴在路口四个方向的道路上（路口框外侧），围成一圈
    for (int s = -1; s <= 1; s += 2) {
        // 横跨大道（南北两个方向）
        const float cz = static_cast<float>(s) * 6.2f;
        for (int i = 0; i < 11; ++i) {
            const float cx = -5.5f + static_cast<float>(i) * 1.10f;
            addBox(glm::vec3(cx, my + 0.002f, cz), glm::vec3(0.46f, 0.02f, 2.05f), kLineWhite, false, 0.15f);
        }
        // 横跨街道（东西两个方向）
        const float cx2 = static_cast<float>(s) * 7.5f;
        for (int i = 0; i < 9; ++i) {
            const float cz2 = -4.4f + static_cast<float>(i) * 1.10f;
            addBox(glm::vec3(cx2, my + 0.002f, cz2), glm::vec3(2.05f, 0.02f, 0.46f), kLineWhite, false, 0.15f);
        }
        ++mCrosswalkCount;
        ++mCrosswalkCount;
    }

    // 停止线（斑马线外侧的一条白杠，按右侧通行的车道方向摆放）
    addBox(glm::vec3(3.3f, my + 0.002f, 7.55f), glm::vec3(5.6f, 0.02f, 0.42f), kLineWhite, false, 0.15f);
    addBox(glm::vec3(-3.3f, my + 0.002f, -7.55f), glm::vec3(5.6f, 0.02f, 0.42f), kLineWhite, false, 0.15f);
    addBox(glm::vec3(8.85f, my + 0.002f, 2.6f), glm::vec3(0.42f, 0.02f, 4.7f), kLineWhite, false, 0.15f);
    addBox(glm::vec3(-8.85f, my + 0.002f, -2.6f), glm::vec3(0.42f, 0.02f, 4.7f), kLineWhite, false, 0.15f);
}

// ============================================================================
//  楼房
// ============================================================================
void CityBlock::buildBuildingRow(float zFront, float zBack, int dir, const BuildingSpec* specs, int count) {
    for (int i = 0; i < count; ++i) addBuilding(specs[i], zFront, zBack, dir);
}

void CityBlock::addBuilding(const BuildingSpec& spec, float zFront, float zBack, int dir) {
    const float xa = spec.xa;
    const float xb = spec.xb;
    const float w = xb - xa;
    const float cx = (xa + xb) * 0.5f;
    const float depth = std::abs(zBack - zFront);
    const float zc = (zFront + zBack) * 0.5f;
    const float height = kGreenFloorH + kUpperFloorH * static_cast<float>(spec.floors - 1) + 0.45f;
    const glm::vec4 trim(0.700f, 0.680f, 0.640f, 1.0f);
    const int s = spec.seed;

    ++mBuildingCount;

    if (spec.shop == 1) {
        // 可进入店铺：底层留出门洞与进深 3.0 m 的室内，二层以上是整块楼体
        const float pier = 0.55f;
        const float inA = xa + pier;
        const float inB = xb - pier;
        // dir 是立面朝外的方向，室内朝楼体内部退（沿 -dir 方向进深 3m）
        const float zIn = zFront - static_cast<float>(dir) * 3.0f;
        const float ceiling = kGreenFloorH - 0.1f;

        // 上部楼体（视觉）
        addBox(glm::vec3(cx, (ceiling + 0.10f + height) * 0.5f, zc),
               glm::vec3(w, height - ceiling - 0.10f, depth), spec.body, true, 0.14f);
        // 后段实体（碰撞 + 视觉）
        addBox(glm::vec3(cx, height * 0.5f, (zIn + zBack) * 0.5f),
               glm::vec3(w, height, std::abs(zBack - zIn)), spec.body, true, 0.14f);
        addSolidAabb(glm::vec3(xa, 0.0f, std::min(zIn, zBack)), glm::vec3(xb, height, std::max(zIn, zBack)));
        // 两侧墙垛
        for (int side = 0; side < 2; ++side) {
            const float pa = (side == 0) ? xa : (xb - pier);
            addBox(glm::vec3(pa + pier * 0.5f, ceiling * 0.5f, (zFront + zIn) * 0.5f),
                   glm::vec3(pier, ceiling, std::abs(zIn - zFront)), spec.body, true, 0.14f);
            addSolidAabb(glm::vec3(pa, 0.0f, std::min(zFront, zIn)), glm::vec3(pa + pier, height,
                                                                              std::max(zFront, zIn)));
        }

        // 室内：暖色地板 / 天花 / 后墙货架 / 柜台 / 吊灯
        const float izc = (zFront + zIn) * 0.5f;
        addBox(glm::vec3(cx, kWalkY + 0.03f, izc), glm::vec3(w - pier * 2.0f, 0.06f, 3.0f),
               glm::vec4(0.470f, 0.390f, 0.300f, 1.0f), false, 0.20f);
        addBox(glm::vec3(cx, ceiling - 0.03f, izc), glm::vec3(w - pier * 2.0f, 0.06f, 3.0f),
               glm::vec4(0.720f, 0.700f, 0.660f, 1.0f), false, 0.14f);
        // 后墙：三排货架（贴着室内一侧的后墙）
        for (int sh = 0; sh < 3; ++sh) {
            const float y = 0.75f + static_cast<float>(sh) * 0.85f;
            addBox(glm::vec3(cx, y, zIn + static_cast<float>(dir) * 0.16f), glm::vec3(w - pier * 2.0f - 0.4f, 0.10f,
                                                                                       0.30f),
                   glm::vec4(0.560f, 0.440f, 0.300f, 1.0f), false, 0.18f);
            for (int k = 0; k < 4; ++k) {
                const float gx = inA + 0.45f + static_cast<float>(k) * (inB - inA - 0.9f) / 3.0f;
                addBox(glm::vec3(gx, y + 0.20f, zIn + static_cast<float>(dir) * 0.16f), glm::vec3(0.30f, 0.30f, 0.22f),
                       glm::mix(glm::vec4(0.78f, 0.34f, 0.26f, 1.0f), glm::vec4(0.30f, 0.48f, 0.68f, 1.0f),
                                hash01(s, sh * 4 + k, 271)),
                       false, 0.20f);
            }
        }
        // 柜台（矮、可绕行）
        addBox(glm::vec3(cx, 0.72f, zIn + static_cast<float>(dir) * 1.05f), glm::vec3(w - pier * 2.0f - 0.5f, 0.92f,
                                                                                       0.60f),
               glm::vec4(0.420f, 0.300f, 0.210f, 1.0f), true, 0.25f);
        addSolidBox(glm::vec3(cx, 0.72f, zIn + static_cast<float>(dir) * 1.05f),
                    glm::vec3(w - pier * 2.0f - 0.5f, 0.92f, 0.60f));
        // 吊灯
        for (int k = -1; k <= 1; k += 2) {
            const float lx = cx + static_cast<float>(k) * (w * 0.24f);
            addBeam(glm::vec3(lx, ceiling - 0.05f, izc), glm::vec3(lx, 2.75f, izc), 0.05f, kMetalDark, false, 0.3f);
            addSphere(glm::vec3(lx, 2.66f, izc), glm::vec3(0.30f, 0.22f, 0.30f),
                      glm::vec4(1.0f, 0.93f, 0.78f, 1.0f), false, 0.3f, 0.75f);
        }
        // 门头：雨棚 + 招牌 + 侧挂招牌
        addBox(glm::vec3(cx, 3.02f, zFront + static_cast<float>(dir) * 0.55f),
               glm::vec3(w - 0.20f, 0.10f, 1.15f), spec.awning, true, 0.22f);
        addBox(glm::vec3(cx, 3.10f, zFront + static_cast<float>(dir) * 1.10f),
               glm::vec3(w - 0.20f, 0.26f, 0.12f), glm::mix(spec.awning, glm::vec4(1.0f, 0.96f, 0.86f, 1.0f), 0.55f),
               false, 0.20f);
        addBox(glm::vec3(cx, 3.62f, zFront + static_cast<float>(dir) * 0.10f),
               glm::vec3(w - 0.7f, 0.86f, 0.16f), glm::vec4(0.180f, 0.200f, 0.230f, 1.0f), false, 0.25f);
        for (int k = 0; k < 3; ++k) {
            const float lx = cx - (w - 0.7f) * 0.30f + static_cast<float>(k) * (w - 0.7f) * 0.30f;
            addBox(glm::vec3(lx, 3.62f, zFront + static_cast<float>(dir) * 0.19f), glm::vec3(0.42f, 0.34f, 0.05f),
                   glm::vec4(0.95f, 0.90f, 0.72f, 1.0f), false, 0.1f, 0.45f);
        }
        // 侧挂招牌（垂直于立面，伸向街道）
        addBox(glm::vec3(xb - 0.35f, 3.30f, zFront + static_cast<float>(dir) * 0.75f),
               glm::vec3(0.10f, 0.72f, 1.20f), glm::vec4(0.24f, 0.44f, 0.52f, 1.0f), false, 0.2f, 0.25f);
        ++mEnterableCount;
    } else {
        // 普通楼体：整栋实心（含店面）
        addBox(glm::vec3(cx, height * 0.5f, zc), glm::vec3(w, height, depth), spec.body, true, 0.14f);
        addSolidBox(glm::vec3(cx, height * 0.5f, zc), glm::vec3(w, height, depth));
        if (spec.shop == 0) addShopFront(spec, zFront, dir, height);
        else {
            // 纯砖墙：卷帘门 + 侧门 + 通风格栅
            addBox(glm::vec3(cx, 1.55f, zFront + static_cast<float>(dir) * 0.07f),
                   glm::vec3(w * 0.62f, 3.0f, 0.14f), glm::vec4(0.430f, 0.440f, 0.430f, 1.0f), false, 0.35f);
            for (int k = 0; k < 5; ++k) {
                addBox(glm::vec3(cx, 0.55f + static_cast<float>(k) * 0.58f, zFront + static_cast<float>(dir) * 0.14f),
                       glm::vec3(w * 0.62f, 0.05f, 0.03f), glm::vec4(0.330f, 0.335f, 0.330f, 1.0f), false, 0.3f);
            }
            addBox(glm::vec3(xa + 0.9f, 1.15f, zFront + static_cast<float>(dir) * 0.08f),
                   glm::vec3(0.95f, 2.2f, 0.12f), glm::vec4(0.280f, 0.230f, 0.190f, 1.0f), false, 0.25f);
        }
    }

    // 上部楼层的窗与层线
    addUpperFloors(spec, zFront, dir, height);

    // 顶部女儿墙 + 屋顶细节
    addBox(glm::vec3(cx, height - 0.12f, zc), glm::vec3(w + 0.26f, 0.34f, depth + 0.26f), trim, true, 0.18f);
    addBox(glm::vec3(cx, height + 0.16f, zc), glm::vec3(w + 0.10f, 0.20f, depth + 0.10f), glm::mix(spec.body, trim, 0.5f),
           true, 0.16f);
    addRoofDetail(spec, zFront, zBack, dir, height);
}

// 普通店面：橱窗 + 玻璃门 + 雨棚 + 招牌
void CityBlock::addShopFront(const BuildingSpec& spec, float zFront, int dir, float height) {
    (void)height;
    const float w = spec.xb - spec.xa;
    const float cx = (spec.xa + spec.xb) * 0.5f;
    const float zf = zFront + static_cast<float>(dir) * 0.06f;

    // 橱窗玻璃（贯穿大部分宽度）
    addBox(glm::vec3(cx, 1.55f, zf), glm::vec3(w - 0.90f, 2.05f, 0.10f), kGlassShop, false, 0.72f, 0.05f);
    // 窗框竖梃
    for (int k = 0; k <= 3; ++k) {
        const float mx = spec.xa + 0.45f + static_cast<float>(k) * (w - 0.90f) / 3.0f;
        addBox(glm::vec3(mx, 1.55f, zf + static_cast<float>(dir) * 0.03f), glm::vec3(0.10f, 2.10f, 0.08f),
               kMetalDark, false, 0.4f);
    }
    // 玻璃下的基座（深色石材）
    addBox(glm::vec3(cx, 0.42f, zFront + static_cast<float>(dir) * 0.09f), glm::vec3(w - 0.50f, 0.62f, 0.16f),
           glm::vec4(0.360f, 0.340f, 0.310f, 1.0f), false, 0.3f);
    // 店门
    addBox(glm::vec3(cx, 1.45f, zf + static_cast<float>(dir) * 0.04f), glm::vec3(0.95f, 2.5f, 0.10f),
           glm::vec4(0.220f, 0.280f, 0.320f, 1.0f), false, 0.65f);
    // 雨棚（横条纹，逐条上色）
    const float aw = w - 0.30f;
    for (int k = 0; k < 6; ++k) {
        const float seg = aw / 6.0f;
        const float ax = spec.xa + 0.15f + seg * (static_cast<float>(k) + 0.5f);
        const glm::vec4 c = (k % 2 == 0) ? spec.awning
                                         : glm::mix(spec.awning, glm::vec4(0.96f, 0.94f, 0.88f, 1.0f), 0.62f);
        addBox(glm::vec3(ax, 2.94f, zFront + static_cast<float>(dir) * 0.62f), glm::vec3(seg + 0.01f, 0.10f, 1.20f), c,
               true, 0.22f);
    }
    // 雨棚外缘的垂边
    addBox(glm::vec3(cx, 2.78f, zFront + static_cast<float>(dir) * 1.20f), glm::vec3(aw, 0.24f, 0.10f),
           glm::mix(spec.awning, glm::vec4(0.95f, 0.93f, 0.86f, 1.0f), 0.45f), false, 0.2f);
    // 招牌板 + 抽象的白色字块
    addBox(glm::vec3(cx, 3.58f, zFront + static_cast<float>(dir) * 0.12f), glm::vec3(w - 0.60f, 0.88f, 0.16f),
           glm::vec4(0.165f, 0.185f, 0.215f, 1.0f), false, 0.26f);
    for (int k = 0; k < 4; ++k) {
        const float lx = cx - (w - 0.60f) * 0.33f + static_cast<float>(k) * (w - 0.60f) * 0.22f;
        addBox(glm::vec3(lx, 3.58f, zFront + static_cast<float>(dir) * 0.21f), glm::vec3(0.36f, 0.30f, 0.05f),
               glm::vec4(0.96f, 0.93f, 0.78f, 1.0f), false, 0.1f,
               mAtmosphere ? 0.62f : 0.40f);   // V1.10.29：招牌霓虹更亮
    }
    // V1.10.29：招牌外的一层柔光（暖白偏店铺色）
    addGlow(glm::vec3(cx, 3.58f, zFront + static_cast<float>(dir) * 0.42f), 1.85f,
            glm::mix(spec.awning, glm::vec4(1.0f, 0.92f, 0.74f, 1.0f), 0.60f));
    // 侧挂灯箱
    if (hash01(spec.seed, 3, 277) > 0.45f) {
        addBox(glm::vec3(spec.xa + 0.28f, 3.30f, zFront + static_cast<float>(dir) * 0.72f),
               glm::vec3(0.10f, 0.66f, 1.05f), glm::mix(spec.awning, glm::vec4(1.0f, 1.0f, 1.0f, 1.0f), 0.35f), false,
               0.2f, mAtmosphere ? 0.70f : 0.30f);
        addGlow(glm::vec3(spec.xa + 0.22f, 3.30f, zFront + static_cast<float>(dir) * 0.74f), 1.00f,
                glm::mix(spec.awning, glm::vec4(1.0f, 0.95f, 0.82f, 1.0f), 0.55f));
    }
}

// 上部楼层：窗格 + 层线 + 少量防火梯
void CityBlock::addUpperFloors(const BuildingSpec& spec, float zFront, int dir, float height) {
    const float w = spec.xb - spec.xa;
    const float cx = (spec.xa + spec.xb) * 0.5f;
    const float zWin = zFront + static_cast<float>(dir) * 0.05f;
    const glm::vec4 body = spec.body;
    const glm::vec4 frame = glm::mix(body, glm::vec4(0.86f, 0.84f, 0.80f, 1.0f), 0.70f);

    for (int f = 1; f < spec.floors; ++f) {
        const float y = kGreenFloorH + kUpperFloorH * (static_cast<float>(f) - 1.0f) + 1.32f;
        if (y + 0.75f > height) break;
        // 层线（阳台线脚）
        addBox(glm::vec3(cx, y - 1.02f, zFront + static_cast<float>(dir) * 0.05f), glm::vec3(w + 0.12f, 0.10f, 0.14f),
               frame, false, 0.2f);
        const int n = std::clamp(static_cast<int>(w / 1.55f), 2, 4);
        for (int k = 0; k < n; ++k) {
            const float t = (static_cast<float>(k) + 0.5f) / static_cast<float>(n);
            const float wx = spec.xa + w * t;
            // V1.10.29：黄昏时约 1/3 的住户窗亮灯（暖色自发光），不额外增加几何
            const bool lit = mAtmosphere && hash01(spec.seed, k + f * 7, 613) > 0.66f;
            const glm::vec4 winColor = lit ? glm::vec4(1.0f, 0.86f, 0.62f, 1.0f) : glm::vec4(kGlass);
            addBox(glm::vec3(wx, y, zWin), glm::vec3(0.62f, 1.18f, 0.10f), winColor, false, 0.80f,
                   lit ? 0.55f : 0.02f);
            addBox(glm::vec3(wx, y - 0.66f, zWin + static_cast<float>(dir) * 0.03f), glm::vec3(0.80f, 0.09f, 0.18f),
                   frame, false, 0.22f);
            addBox(glm::vec3(wx, y + 0.66f, zWin + static_cast<float>(dir) * 0.02f), glm::vec3(0.78f, 0.09f, 0.16f),
                   frame, false, 0.22f);
            ++mWindowCount;
        }
    }

    // 防火梯：三层平台 + 竖杆 + 斜梯
    if (spec.roof == 2) {
        const float fw = std::min(w * 0.58f, 2.6f);
        const float fx = cx - w * 0.16f;
        for (int k = 0; k < 3; ++k) {
            const float y = kGreenFloorH + 1.0f + static_cast<float>(k) * kUpperFloorH;
            addBox(glm::vec3(fx, y, zFront + static_cast<float>(dir) * 0.45f), glm::vec3(fw, 0.08f, 1.00f),
                   kMetalDark, true, 0.35f);
            for (int r = 0; r < 4; ++r) {
                const float rx = fx - fw * 0.5f + fw * (static_cast<float>(r) + 0.5f) / 4.0f;
                addBox(glm::vec3(rx, y + 0.42f, zFront + static_cast<float>(dir) * 0.88f),
                       glm::vec3(0.05f, 0.84f, 0.05f), kMetalDark, false, 0.35f);
            }
            addBox(glm::vec3(fx, y + 0.84f, zFront + static_cast<float>(dir) * 0.88f), glm::vec3(fw, 0.06f, 0.06f),
                   kMetalDark, false, 0.35f);
            if (k < 2) {
                addBeam(glm::vec3(fx + fw * 0.36f, y + 0.05f, zFront + static_cast<float>(dir) * 0.75f),
                        glm::vec3(fx + fw * 0.36f, y + kUpperFloorH - 0.05f,
                                  zFront + static_cast<float>(dir) * 0.30f),
                        0.07f, kMetalDark, false, 0.3f);
            }
        }
    }
}

void CityBlock::addSideWindows(float xFace, int dirX, float za, float zb, float height, const glm::vec4& body) {
    const float len = std::abs(zb - za);
    const int cols = std::clamp(static_cast<int>(len / 2.0f), 2, 4);
    const glm::vec4 frame = glm::mix(body, glm::vec4(0.86f, 0.84f, 0.80f, 1.0f), 0.68f);
    const int floors = std::max(1, static_cast<int>((height - kGreenFloorH) / kUpperFloorH));
    for (int f = 0; f < floors; ++f) {
        const float y = kGreenFloorH + kUpperFloorH * static_cast<float>(f) + 1.32f;
        if (y + 0.7f > height) break;
        for (int k = 0; k < cols; ++k) {
            const float t = (static_cast<float>(k) + 0.5f) / static_cast<float>(cols);
            const float wz = za + (zb - za) * t;
            addBox(glm::vec3(xFace + static_cast<float>(dirX) * 0.05f, y, wz), glm::vec3(0.10f, 1.18f, 0.62f), kGlass,
                   false, 0.80f, 0.02f);
            addBox(glm::vec3(xFace + static_cast<float>(dirX) * 0.08f, y - 0.66f, wz), glm::vec3(0.18f, 0.09f, 0.80f),
                   frame, false, 0.22f);
            ++mWindowCount;
        }
    }
}

void CityBlock::addRoofDetail(const BuildingSpec& spec, float zFront, float zBack, int dir, float height) {
    const float cx = (spec.xa + spec.xb) * 0.5f;
    const float zc = (zFront + zBack) * 0.5f;
    const float w = spec.xb - spec.xa;
    if (spec.roof == 1) {
        // 屋顶木质水塔（纽约公寓楼标配）+ 支架
        const float tx = cx + w * 0.12f;
        const float tz = zc;
        for (int k = 0; k < 4; ++k) {
            const float ox = ((k & 1) == 0) ? -0.7f : 0.7f;
            const float oz = ((k & 2) == 0) ? -0.7f : 0.7f;
            addBeam(glm::vec3(tx + ox, height + 0.3f, tz + oz), glm::vec3(tx + ox * 0.8f, height + 1.5f, tz + oz * 0.8f),
                    0.12f, kMetalDark, false, 0.3f);
        }
        addCylinder(glm::vec3(tx, height + 2.6f, tz), 2.00f, 2.20f, glm::vec4(0.420f, 0.300f, 0.190f, 1.0f), true,
                    0.16f);
        for (int k = 0; k < 3; ++k) {
            addCylinder(glm::vec3(tx, height + 1.65f + static_cast<float>(k) * 0.75f, tz), 2.06f, 0.10f, kMetalDark,
                        false, 0.3f);
        }
        addCone(glm::vec3(tx, height + 3.90f, tz), 2.10f, 0.55f, glm::vec4(0.330f, 0.240f, 0.160f, 1.0f), true, 0.16f);
    } else if (spec.roof == 3) {
        // 屋顶加建小房 + 烟囱
        addBox(glm::vec3(cx + w * 0.16f, height + 0.95f, zc), glm::vec3(2.10f, 1.90f, 2.30f),
               glm::mix(spec.body, glm::vec4(0.72f, 0.70f, 0.66f, 1.0f), 0.45f), true, 0.16f);
        addBox(glm::vec3(cx + w * 0.16f, height + 1.94f, zc), glm::vec3(2.30f, 0.14f, 2.50f),
               glm::vec4(0.34f, 0.33f, 0.32f, 1.0f), true, 0.2f);
        addBox(glm::vec3(cx - w * 0.26f, height + 0.62f, zc - 1.0f), glm::vec3(0.52f, 1.24f, 0.52f),
               glm::vec4(0.420f, 0.330f, 0.280f, 1.0f), true, 0.16f);
    } else {
        // 屋顶通风口 / 空调箱
        addBox(glm::vec3(cx - w * 0.18f, height + 0.42f, zc + 0.8f), glm::vec3(1.10f, 0.62f, 0.90f), kMetal, true,
               0.3f);
    }
}

// ============================================================================
//  街角小广场（西南街区）
// ============================================================================
void CityBlock::buildPlaza() {
    const float x0 = -13.6f;
    const float x1 = -9.3f;
    const float z0 = 8.0f;
    const float z1 = 14.3f;
    const float cx = (x0 + x1) * 0.5f;
    const float cz = (z0 + z1) * 0.5f;

    // 铺装基底 + 分格石砖
    addBox(glm::vec3(cx, kWalkY * 0.5f + 0.02f, cz), glm::vec3(x1 - x0, kWalkY + 0.04f, z1 - z0), kStoneTile, false,
           0.12f);
    for (int i = 0; i < 24; ++i) {
        const float px = x0 + 0.6f + (x1 - x0 - 1.2f) * hash01(i, 1, 281);
        const float pz = z0 + 0.6f + (z1 - z0 - 1.2f) * hash01(i, 3, 283);
        const glm::vec4 c = glm::mix(kStoneTrim, kStoneTile, hash01(i, 5, 293));
        addBox(glm::vec3(px, kWalkY + 0.05f, pz), glm::vec3(1.0f, 0.02f, 1.0f),
               c, false, 0.16f);
    }
    // 广场边界矮石墩
    for (int i = 0; i < 4; ++i) {
        const float bx = x0 + 0.9f + static_cast<float>(i) * (x1 - x0 - 1.8f) / 3.0f;
        addCylinder(glm::vec3(bx, kWalkY + 0.30f, z0 + 0.22f), 0.26f, 0.60f, kStoneTrim, true, 0.2f);
    }
    // 花池（V1.10.10：从广场中央移到临街北缘，让东西向通行不再绕）
    addBox(glm::vec3(x0 + 1.45f, kWalkY + 0.36f, z0 + 0.85f), glm::vec3(2.0f, 0.72f, 0.90f), kStoneTrim, true, 0.2f);
    addSolidBox(glm::vec3(x0 + 1.45f, kWalkY + 0.36f, z0 + 0.85f), glm::vec3(2.0f, 0.72f, 0.90f));
    addBox(glm::vec3(x0 + 1.45f, kWalkY + 0.80f, z0 + 0.85f), glm::vec3(1.82f, 0.26f, 0.76f), kHedge, true, 0.1f);
    for (int i = 0; i < 3; ++i) {
        addSphere(glm::vec3(x0 + 0.95f + static_cast<float>(i) * 0.5f, kWalkY + 1.02f, z0 + 0.85f),
                  glm::vec3(0.44f, 0.36f, 0.40f), glm::mix(kLeaf, kLeafLight, hash01(i, 7, 307)), false, 0.1f);
    }
    // 广场树（靠东南角，避开中间通道）
    addTree(glm::vec3(x1 - 0.9f, kWalkY, z1 - 1.0f), 131);
    // 长椅 ×1（贴南侧楼墙；原来 2 张都挪走，中央通道留空）
    addBench(glm::vec3(x0 + 1.0f, kWalkY, z1 - 0.8f), 0.0f);
    // 街角小型喷泉（水盘半透明 → 走透明队列）
    const glm::vec3 fc(x0 + 2.9f, kWalkY, z0 + 2.1f);
    addCylinder(glm::vec3(fc.x, fc.y + 0.21f, fc.z), 2.10f, 0.42f, kStoneTrim, true, 0.2f);
    addSolidBox(glm::vec3(fc.x, fc.y + 0.21f, fc.z), glm::vec3(2.16f, 0.46f, 2.16f));
    addDiscXZ(glm::vec3(fc.x, fc.y + 0.42f, fc.z), 1.84f, 1.84f, 0.05f,
              glm::vec4(0.240f, 0.400f, 0.470f, 0.72f), false, 0.65f);
    addCylinder(glm::vec3(fc.x, fc.y + 0.62f, fc.z), 0.36f, 0.72f, kStoneTrim, true, 0.2f);
    addSphere(glm::vec3(fc.x, fc.y + 1.02f, fc.z), glm::vec3(0.44f, 0.30f, 0.44f), kStoneTrim, false, 0.25f);

    // 广场南侧的低层小楼（把广场围起来，同时挡住南边界）
    BuildingSpec back;
    back.xa = x0;
    back.xb = x1;
    back.floors = 2;
    back.body = glm::vec4(0.545f, 0.410f, 0.330f, 1.0f);
    back.awning = glm::vec4(0.240f, 0.360f, 0.300f, 1.0f);
    back.shop = 0;
    back.roof = 0;
    back.seed = 137;
    addBuilding(back, 14.3f, 17.0f, -1);
}

// ============================================================================
//  V1.10.9：拆楼腾出来的空地——西北 / 东北围墙停车场、东南口袋公园、
//  西南广场向西扩建；全部可走，边界用砖墙 / 铁栏补齐，不留出地图的缺口
// ============================================================================
void CityBlock::buildOpenLots() {
    const glm::vec4 parkingAsphalt = glm::mix(kAsphaltLight, kAsphalt, 0.55f);

    // —— ① 西北角停车场（原 A 栋：x -24..-19.4，z -17..-8）——
    {
        const float x0 = -24.0f;
        const float x1 = -19.4f;
        const float z0 = -17.0f;
        const float z1 = -8.0f;
        addBox(glm::vec3((x0 + x1) * 0.5f, 0.10f, (z0 + z1) * 0.5f), glm::vec3(x1 - x0, 0.10f, z1 - z0),
               parkingAsphalt, false, 0.10f);
        // 车位线（垂直于临街面，两侧各一排）
        for (int i = 0; i < 4; ++i) {
            const float lz = z0 + 1.2f + static_cast<float>(i) * 2.55f;
            addBox(glm::vec3(x0 + 2.3f, 0.108f, lz), glm::vec3(4.0f, 0.02f, 0.12f), kLineWhite, false, 0.12f);
        }
        addBox(glm::vec3(x0 + 0.35f, 0.108f, (z0 + z1) * 0.5f), glm::vec3(0.12f, 0.02f, z1 - z0 - 2.4f), kLineWhite,
               false, 0.12f);
        addCar(glm::vec3(-21.6f, 0.10f, -13.2f), 0.0f, glm::vec4(0.520f, 0.190f, 0.180f, 1.0f));
        // 大垃圾箱 + 落叶堆
        addBox(glm::vec3(-23.1f, 0.92f, -15.9f), glm::vec3(1.30f, 1.24f, 1.85f), glm::vec4(0.300f, 0.400f, 0.320f, 1.0f),
               true, 0.25f);
        addSolidBox(glm::vec3(-23.1f, 0.92f, -15.9f), glm::vec3(1.35f, 1.24f, 1.90f));
        addBox(glm::vec3(-22.9f, 1.57f, -15.9f), glm::vec3(1.36f, 0.10f, 1.90f), kMetalDark, false, 0.3f);
        // 围墙（西 + 北），把地图边缘补齐
        addBoundaryWall(glm::vec3(x0 + 0.18f, 1.30f, -12.5f), glm::vec3(0.36f, 2.6f, 9.0f));
        addBoundaryWall(glm::vec3((x0 + x1) * 0.5f, 1.30f, z0 + 0.18f), glm::vec3(4.6f, 2.6f, 0.36f));
        // 停车场标识（蓝底白 P 牌）
        addBeam(glm::vec3(x1 - 0.45f, 0.10f, z1 - 0.55f), glm::vec3(x1 - 0.45f, 2.55f, z1 - 0.55f), 0.10f,
                kMetalDark, false, 0.3f);
        addBox(glm::vec3(x1 - 0.45f, 2.62f, z1 - 0.55f), glm::vec3(0.62f, 0.62f, 0.06f),
               glm::vec4(0.180f, 0.330f, 0.620f, 1.0f), false, 0.2f, 0.18f);
        addBox(glm::vec3(x1 - 0.45f, 2.62f, z1 - 0.50f), glm::vec3(0.12f, 0.34f, 0.04f),
               glm::vec4(0.96f, 0.96f, 0.94f, 1.0f), false, 0.1f, 0.3f);
        addSolidBox(glm::vec3(x1 - 0.45f, 1.3f, z1 - 0.55f), glm::vec3(0.22f, 2.6f, 0.22f));
        addTree(glm::vec3(-23.2f, 0.10f, -9.2f), 191);
        // 空地补点景：长椅 + 西墙花池（不然拆完楼只剩一片沥青）
        addBench(glm::vec3(-20.5f, 0.10f, -9.0f), 0.0f);
        addBox(glm::vec3(-23.35f, 0.40f, -12.2f), glm::vec3(0.85f, 0.60f, 3.20f), kStoneTrim, true, 0.2f);
        addSolidBox(glm::vec3(-23.35f, 0.40f, -12.2f), glm::vec3(0.85f, 0.60f, 3.20f));
        addBox(glm::vec3(-23.35f, 0.84f, -12.2f), glm::vec3(0.76f, 0.30f, 3.05f), kHedge, false, 0.08f);
        mLotCount++;
        mOpenArea += (x1 - x0) * (z1 - z0);
    }

    // —— ② 东北口袋停车场（原 E 栋：x 14.5..19.4，z -17..-8）——
    {
        const float x0 = 14.5f;
        const float x1 = 19.4f;
        const float z0 = -17.0f;
        const float z1 = -8.0f;
        addBox(glm::vec3((x0 + x1) * 0.5f, 0.10f, (z0 + z1) * 0.5f), glm::vec3(x1 - x0, 0.10f, z1 - z0),
               parkingAsphalt, false, 0.10f);
        for (int i = 0; i < 3; ++i) {
            const float lz = z0 + 1.4f + static_cast<float>(i) * 2.8f;
            addBox(glm::vec3((x0 + x1) * 0.5f - 0.2f, 0.108f, lz), glm::vec3(4.2f, 0.02f, 0.12f), kLineWhite, false,
                   0.12f);
        }
        addCar(glm::vec3(17.2f, 0.10f, -12.3f), 270.0f, glm::vec4(0.720f, 0.480f, 0.200f, 1.0f));
        addBoundaryWall(glm::vec3((x0 + x1) * 0.5f, 1.30f, z0 + 0.18f), glm::vec3(4.9f, 2.6f, 0.36f));
        // 临街侧的花池（中间留出入口）
        for (int s = -1; s <= 1; s += 2) {
            const float px = (x0 + x1) * 0.5f + static_cast<float>(s) * 1.95f;
            addBox(glm::vec3(px, 0.48f, z1 - 0.55f), glm::vec3(1.0f, 0.48f, 0.85f), kStoneTrim, true, 0.2f);
            addSolidBox(glm::vec3(px, 0.48f, z1 - 0.55f), glm::vec3(1.0f, 0.48f, 0.85f));
            addSphere(glm::vec3(px, 0.82f, z1 - 0.55f), glm::vec3(0.92f, 0.42f, 0.78f), kHedge, false, 0.1f);
        }
        addTree(glm::vec3(18.6f, 0.10f, -15.8f), 193);
        addBin(glm::vec3(15.2f, 0.10f, -8.7f), 197);
        mLotCount++;
        mOpenArea += (x1 - x0) * (z1 - z0);
    }

    // —— ③ 东南口袋公园（原 K 栋：x 19.2..24，z 8..17）——
    {
        const float x0 = 19.2f;
        const float x1 = 24.0f;
        const float z0 = 8.0f;
        const float z1 = 17.0f;
        addBox(glm::vec3((x0 + x1) * 0.5f, kWalkY * 0.5f + 0.02f, (z0 + z1) * 0.5f),
               glm::vec3(x1 - x0, kWalkY + 0.04f, z1 - z0), kStoneTile, false, 0.12f);
        for (int i = 0; i < 10; ++i) {
            const float px = x0 + 0.5f + (x1 - x0 - 1.0f) * hash01(i, 1, 401);
            const float pz = z0 + 0.5f + (z1 - z0 - 1.0f) * hash01(i, 3, 409);
            addBox(glm::vec3(px, kWalkY + 0.05f, pz), glm::vec3(1.1f, 0.02f, 1.1f),
                   glm::mix(kStoneTrim, kStoneTile, hash01(i, 5, 419)), false, 0.16f);
        }
        addFenceRun(glm::vec3(x1 - 0.06f, 0.0f, (z0 + z1) * 0.5f), z1 - z0, false, 1.35f);
        addFenceRun(glm::vec3((x0 + x1) * 0.5f, 0.0f, z1 - 0.06f), x1 - x0, true, 1.35f);
        // 栏杆外的绿篱（视觉，不加碰撞，避免和栏杆重叠成双层阻挡）
        addBox(glm::vec3(x1 - 0.24f, 0.62f, (z0 + z1) * 0.5f), glm::vec3(0.34f, 0.72f, z1 - z0 - 0.5f), kHedge,
               false, 0.08f);
        addBox(glm::vec3((x0 + x1) * 0.5f, 0.62f, z1 - 0.24f), glm::vec3(x1 - x0 - 0.5f, 0.72f, 0.34f), kHedge,
               false, 0.08f);
        addTree(glm::vec3(21.4f, kWalkY, 11.4f), 199);
        addTree(glm::vec3(22.6f, kWalkY, 15.0f), 211);
        addBench(glm::vec3(20.4f, kWalkY, 15.6f), 0.0f);
        addBench(glm::vec3(23.1f, kWalkY, 12.8f), 270.0f);
        addBox(glm::vec3(19.9f, kWalkY + 0.30f, 9.0f), glm::vec3(1.1f, 0.60f, 1.1f), kStoneTrim, true, 0.2f);
        addSolidBox(glm::vec3(19.9f, kWalkY + 0.30f, 9.0f), glm::vec3(1.1f, 0.60f, 1.1f));
        addSphere(glm::vec3(19.9f, kWalkY + 0.72f, 9.0f), glm::vec3(1.0f, 0.60f, 1.0f), kLeafLight, false, 0.1f);
        mLotCount++;
        mOpenArea += (x1 - x0) * (z1 - z0);
    }

    // —— ④ 西南广场向西扩建（原 H 栋：x -18.8..-13.6，z 8..17）——
    {
        const float x0 = -18.8f;
        const float x1 = -13.6f;
        const float z0 = 8.0f;
        const float z1 = 17.0f;
        addBox(glm::vec3((x0 + x1) * 0.5f, kWalkY * 0.5f + 0.02f, (z0 + z1) * 0.5f),
               glm::vec3(x1 - x0, kWalkY + 0.04f, z1 - z0), kStoneTile, false, 0.12f);
        for (int i = 0; i < 12; ++i) {
            const float px = x0 + 0.5f + (x1 - x0 - 1.0f) * hash01(i, 7, 421);
            const float pz = z0 + 0.5f + (z1 - z0 - 1.0f) * hash01(i, 9, 431);
            addBox(glm::vec3(px, kWalkY + 0.05f, pz), glm::vec3(1.0f, 0.02f, 1.0f),
                   glm::mix(kStoneTrim, kStoneTile, hash01(i, 11, 433)), false, 0.16f);
        }
        addFenceRun(glm::vec3((x0 + x1) * 0.5f, 0.0f, z1 - 0.06f), x1 - x0, true, 1.35f);
        addBox(glm::vec3((x0 + x1) * 0.5f, 0.62f, z1 - 0.24f), glm::vec3(x1 - x0 - 0.5f, 0.72f, 0.34f), kHedge,
               false, 0.08f);
        // V1.10.10：树 / 长椅 / 小卖亭全部靠边，中央留出东西向通道
        addTree(glm::vec3(-18.2f, kWalkY, 9.6f), 223);
        addTree(glm::vec3(-14.6f, kWalkY, 15.6f), 227);
        addBench(glm::vec3(-13.9f, kWalkY, 9.0f), 180.0f);
        addBench(glm::vec3(-18.3f, kWalkY, 16.1f), 180.0f);
        // 广场小卖亭（实心小体块，挪到西南角贴围栏，不挡通道）
        const glm::vec3 kio(-17.6f, kWalkY, 15.6f);
        addBox(glm::vec3(kio.x, kio.y + 1.20f, kio.z), glm::vec3(1.95f, 2.40f, 1.95f),
               glm::vec4(0.300f, 0.440f, 0.390f, 1.0f), true, 0.2f);
        addSolidBox(glm::vec3(kio.x, kio.y + 1.20f, kio.z), glm::vec3(2.0f, 2.4f, 2.0f));
        addBox(glm::vec3(kio.x, kio.y + 2.48f, kio.z), glm::vec3(2.20f, 0.16f, 2.20f),
               glm::vec4(0.620f, 0.240f, 0.180f, 1.0f), true, 0.2f);
        addBox(glm::vec3(kio.x, kio.y + 1.62f, kio.z + 1.02f), glm::vec3(1.30f, 0.62f, 0.10f),
               glm::vec4(0.96f, 0.90f, 0.72f, 1.0f), false, 0.2f, 0.30f);
        addBox(glm::vec3(kio.x, kio.y + 0.62f, kio.z + 1.02f), glm::vec3(1.50f, 0.85f, 0.10f), kGlassShop, false,
               0.55f);
        mLotCount++;
        mOpenArea += (x1 - x0) * (z1 - z0);
    }
}

// 砖砌围墙：墙体 + 浅色压顶 + 碰撞（用于补地图边缘）
void CityBlock::addBoundaryWall(const glm::vec3& center, const glm::vec3& size) {
    addBox(center, size, glm::vec4(0.455f, 0.345f, 0.300f, 1.0f), true, 0.14f);
    addBox(glm::vec3(center.x, center.y + size.y * 0.5f + 0.06f, center.z),
           glm::vec3(size.x + 0.10f, 0.12f, size.z + 0.10f), glm::vec4(0.640f, 0.620f, 0.575f, 1.0f), false, 0.2f);
    // 墙垛，隔一段加一个，避免整面墙是一块平板
    const bool alongZ = size.z > size.x;
    const int piers = static_cast<int>((alongZ ? size.z : size.x) / 3.0f);
    for (int i = 0; i <= piers; ++i) {
        const float t = (piers > 0) ? (static_cast<float>(i) / static_cast<float>(piers)) : 0.5f;
        const glm::vec3 pc = alongZ
                                 ? glm::vec3(center.x, center.y, center.z - size.z * 0.5f + size.z * t)
                                 : glm::vec3(center.x - size.x * 0.5f + size.x * t, center.y, center.z);
        addBox(glm::vec3(pc.x, pc.y + 0.02f, pc.z),
               alongZ ? glm::vec3(size.x + 0.16f, size.y + 0.14f, 0.42f)
                      : glm::vec3(0.42f, size.y + 0.14f, size.z + 0.16f),
               glm::vec4(0.500f, 0.385f, 0.330f, 1.0f), true, 0.14f);
    }
    addSolidBox(center, size);
}

// 铁栏围栏：竖杆 + 上下横杆 + 薄碰撞（补地图边缘，比砖墙更通透）
void CityBlock::addFenceRun(const glm::vec3& center, float length, bool alongX, float height) {
    const int bars = std::max(2, static_cast<int>(length / 0.48f));
    const glm::vec4 railColor(0.185f, 0.215f, 0.225f, 1.0f);
    for (int i = 0; i <= bars; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(bars);
        const float off = (t - 0.5f) * length;
        const glm::vec3 p = alongX ? glm::vec3(center.x + off, center.y, center.z)
                                   : glm::vec3(center.x, center.y, center.z + off);
        addBox(glm::vec3(p.x, center.y + height * 0.5f, p.z), glm::vec3(0.06f, height, 0.06f), railColor, false, 0.35f);
    }
    for (int r = 0; r < 2; ++r) {
        const float y = center.y + (r == 0 ? 0.18f : height - 0.08f);
        addBox(glm::vec3(center.x, y, center.z),
               alongX ? glm::vec3(length, 0.07f, 0.07f) : glm::vec3(0.07f, 0.07f, length), railColor, false, 0.35f);
    }
    addSolidBox(glm::vec3(center.x, center.y + height * 0.5f, center.z),
                alongX ? glm::vec3(length, height, 0.12f) : glm::vec3(0.12f, height, length));
}

// ============================================================================
//  V1.10.10：地图外圈明显边界——四个路口尽端各一道地界墙（2.6 m 混凝土板墙 +
//  砖砌墙垛 + 顶部连续橙色警示带 + 中央铁门 + 两侧警示牌），与东西/南北两侧的
//  楼体、停车场围墙、广场铁栏首尾相接，整张图没有可钻的细缝
// ============================================================================
void CityBlock::buildPerimeter() {
    // 南北尽端（南北大道 13.2 m + 两侧人行道各 2.7 m = 18.6 m）
    addPerimeterWall(glm::vec3(0.0f, 1.30f, 16.82f), 18.6f, true, 2.6f);
    addPerimeterWall(glm::vec3(0.0f, 1.30f, -16.82f), 18.6f, true, 2.6f);
    // 东西尽端（东西街道 10.6 m + 两侧人行道各 2.7 m = 16.0 m）
    addPerimeterWall(glm::vec3(-23.82f, 1.30f, 0.0f), 16.0f, false, 2.6f);
    addPerimeterWall(glm::vec3(23.82f, 1.30f, 0.0f), 16.0f, false, 2.6f);
    // 中央铁门（装饰，墙本身已是实心；用来一眼认出“此路不通”）
    addGatePanel(glm::vec3(0.0f, 1.22f, 16.58f), true);
    addGatePanel(glm::vec3(0.0f, 1.22f, -16.58f), true);
    addGatePanel(glm::vec3(-23.58f, 1.22f, 0.0f), false);
    addGatePanel(glm::vec3(23.58f, 1.22f, 0.0f), false);
}

void CityBlock::addPerimeterWall(const glm::vec3& center, float length, bool alongX, float height) {
    const glm::vec4 conc(0.655f, 0.660f, 0.645f, 1.0f);
    const glm::vec4 concDark(0.520f, 0.525f, 0.510f, 1.0f);
    const glm::vec4 brick(0.455f, 0.345f, 0.300f, 1.0f);
    const glm::vec4 warn(0.830f, 0.440f, 0.130f, 1.0f);
    const glm::vec3 body = alongX ? glm::vec3(length, height, 0.34f) : glm::vec3(0.34f, height, length);
    addBox(center, body, conc, true, 0.14f);
    // 踢脚 / 压顶
    addBox(glm::vec3(center.x, 0.26f, center.z),
           alongX ? glm::vec3(length, 0.52f, 0.44f) : glm::vec3(0.44f, 0.52f, length), concDark, false, 0.12f);
    addBox(glm::vec3(center.x, height + 0.07f, center.z),
           alongX ? glm::vec3(length + 0.16f, 0.14f, 0.46f) : glm::vec3(0.46f, 0.14f, length + 0.16f), concDark,
           false, 0.18f);
    // 顶部连续橙色警示带：远看就是一条“到此为止”的线
    addBox(glm::vec3(center.x, height - 0.26f, center.z),
           alongX ? glm::vec3(length, 0.24f, 0.40f) : glm::vec3(0.40f, 0.24f, length), warn, false, 0.2f, 0.12f);
    // 砖砌墙垛（含两端，间距约 3 m）
    const int piers = std::max(1, static_cast<int>(length / 3.0f + 0.5f));
    for (int i = 0; i <= piers; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(piers);
        const float off = (t - 0.5f) * (length - 0.24f);
        const glm::vec3 p = alongX ? glm::vec3(center.x + off, center.y, center.z)
                                   : glm::vec3(center.x, center.y, center.z + off);
        addBox(p, alongX ? glm::vec3(0.46f, height + 0.22f, 0.52f) : glm::vec3(0.52f, height + 0.22f, 0.46f), brick,
               true, 0.14f);
        addBox(glm::vec3(p.x, height + 0.24f, p.z),
               alongX ? glm::vec3(0.54f, 0.10f, 0.60f) : glm::vec3(0.60f, 0.10f, 0.54f), concDark, false, 0.18f);
    }
    addSolidBox(center, body);
}

void CityBlock::addGatePanel(const glm::vec3& center, bool alongX) {
    const glm::vec4 steel(0.235f, 0.255f, 0.275f, 1.0f);
    const glm::vec4 steelDark(0.165f, 0.180f, 0.195f, 1.0f);
    const glm::vec4 warn(0.870f, 0.480f, 0.135f, 1.0f);
    const glm::vec4 plate(0.930f, 0.925f, 0.890f, 1.0f);
    const float w = 3.60f;
    const float h = 2.36f;
    // 门扇 + 竖肋
    addBox(center, alongX ? glm::vec3(w, h, 0.08f) : glm::vec3(0.08f, h, w), steel, false, 0.30f);
    for (int i = -2; i <= 2; ++i) {
        const float off = static_cast<float>(i) * 0.70f;
        const glm::vec3 p = alongX ? glm::vec3(center.x + off, center.y, center.z)
                                   : glm::vec3(center.x, center.y, center.z + off);
        addBox(p, alongX ? glm::vec3(0.10f, h - 0.14f, 0.12f) : glm::vec3(0.12f, h - 0.14f, 0.10f), steelDark,
               false, 0.30f);
    }
    // 两道橙色横带（昼夜都醒目）
    for (int k = 0; k < 2; ++k) {
        const float y = center.y + (k == 0 ? 0.42f : -0.16f);
        addBox(glm::vec3(center.x, y, center.z),
               alongX ? glm::vec3(w, 0.20f, 0.11f) : glm::vec3(0.11f, 0.20f, w), warn, false, 0.22f, 0.10f);
    }
    // 两侧警示牌
    for (int s = -1; s <= 1; s += 2) {
        const float off = static_cast<float>(s) * 2.55f;
        const glm::vec3 p = alongX ? glm::vec3(center.x + off, center.y + 0.66f, center.z)
                                   : glm::vec3(center.x, center.y + 0.66f, center.z + off);
        addBox(p, alongX ? glm::vec3(0.66f, 0.66f, 0.10f) : glm::vec3(0.10f, 0.66f, 0.66f), warn, false, 0.22f,
               0.12f);
        addBox(alongX ? glm::vec3(p.x, p.y, p.z + 0.045f) : glm::vec3(p.x - 0.045f, p.y, p.z),
               alongX ? glm::vec3(0.44f, 0.44f, 0.04f) : glm::vec3(0.04f, 0.44f, 0.44f), plate, false, 0.20f, 0.18f);
    }
}

// ============================================================================
//  街道家具：路灯 / 红绿灯 / 行道树 / 垃圾箱 / 消防栓 / 邮筒
// ============================================================================
void CityBlock::buildStreetFurniture() {
    // 路灯：沿两条人行道对称布置，灯臂朝向马路
    for (int sx = -1; sx <= 1; sx += 2) {
        const float lx = static_cast<float>(sx) * (kAvenueHalf + kWalkW * 0.5f);
        for (int i = 0; i < 4; ++i) {
            const float z = (i < 2) ? (-14.6f + static_cast<float>(i) * 4.6f)
                                    : (10.0f + static_cast<float>(i - 2) * 4.6f);
            addLamp(glm::vec3(lx, kWalkY, z), glm::vec3(-static_cast<float>(sx), 0.0f, 0.0f));
        }
    }
    for (int sz = -1; sz <= 1; sz += 2) {
        const float lz = static_cast<float>(sz) * (kStreetHalf + kWalkW * 0.5f);
        for (int i = 0; i < 2; ++i) {
            const float x = 12.8f + static_cast<float>(i) * 5.4f;
            addLamp(glm::vec3(x, kWalkY, lz), glm::vec3(0.0f, 0.0f, -static_cast<float>(sz)));
            addLamp(glm::vec3(-x, kWalkY, lz), glm::vec3(0.0f, 0.0f, -static_cast<float>(sz)));
        }
    }
    // 路口四角的红绿灯（横臂伸到马路上方）
    for (int sx = -1; sx <= 1; sx += 2) {
        for (int sz = -1; sz <= 1; sz += 2) {
            addTrafficLight(glm::vec3(static_cast<float>(sx) * (kAvenueHalf + 0.5f), kWalkY,
                                      static_cast<float>(sz) * (kStreetHalf + 0.6f)),
                            sx, sz);
        }
    }
    // 行道树（树池在路边，避开路口）
    const glm::vec2 trees[] = {{-7.4f, -10.6f}, {7.4f, -12.4f}, {-7.4f, 11.2f}, {7.4f, 12.8f},
                               {-15.8f, -6.6f}, {15.8f, -6.6f}, {-15.8f, 6.6f}, {15.8f, 6.6f}};
    for (int i = 0; i < 8; ++i) {
        addTree(glm::vec3(trees[i].x, kWalkY, trees[i].y), i + 151);
    }
    // 垃圾箱 / 消防栓 / 邮筒
    const glm::vec2 bins[] = {{-8.6f, -6.2f}, {8.6f, 6.2f}, {-10.2f, 9.2f}, {10.6f, -9.4f}, {8.4f, 13.6f}};
    for (int i = 0; i < 5; ++i) addBin(glm::vec3(bins[i].x, kWalkY, bins[i].y), i + 163);
    for (int sx = -1; sx <= 1; sx += 2) {
        const glm::vec3 base(static_cast<float>(sx) * 7.35f, kWalkY, static_cast<float>(sx) * 9.9f);
        addCylinder(glm::vec3(base.x, base.y + 0.32f, base.z), 0.30f, 0.64f, glm::vec4(0.760f, 0.230f, 0.180f, 1.0f),
                    true, 0.3f);
        addSphere(glm::vec3(base.x, base.y + 0.70f, base.z), glm::vec3(0.30f, 0.26f, 0.30f),
                  glm::vec4(0.760f, 0.230f, 0.180f, 1.0f), false, 0.3f);
        addSolidBox(glm::vec3(base.x, base.y + 0.35f, base.z), glm::vec3(0.36f, 0.7f, 0.36f));
        // 邮筒
        const glm::vec3 mb(static_cast<float>(-sx) * 7.55f, kWalkY, static_cast<float>(-sx) * 12.6f);
        addBox(glm::vec3(mb.x, mb.y + 0.62f, mb.z), glm::vec3(0.62f, 1.15f, 0.52f),
               glm::vec4(0.230f, 0.330f, 0.480f, 1.0f), true, 0.3f);
        addBox(glm::vec3(mb.x, mb.y + 1.24f, mb.z), glm::vec3(0.66f, 0.10f, 0.56f),
               glm::vec4(0.180f, 0.260f, 0.400f, 1.0f), false, 0.3f);
        addSolidBox(glm::vec3(mb.x, mb.y + 0.62f, mb.z), glm::vec3(0.68f, 1.2f, 0.58f));
    }
    // 公交站牌（简单立杆 + 牌面）
    {
        const glm::vec3 p(7.55f, kWalkY, -15.0f);
        addBeam(glm::vec3(p.x, p.y, p.z), glm::vec3(p.x, p.y + 2.9f, p.z), 0.12f, kMetalDark, false, 0.3f);
        addBox(glm::vec3(p.x, p.y + 2.62f, p.z), glm::vec3(0.10f, 0.86f, 0.66f),
               glm::vec4(0.250f, 0.420f, 0.560f, 1.0f), false, 0.25f, 0.25f);
        addSolidBox(glm::vec3(p.x, p.y + 1.45f, p.z), glm::vec3(0.24f, 2.9f, 0.24f));
    }
}

void CityBlock::addLamp(const glm::vec3& base, const glm::vec3& armDir) {
    addCylinder(glm::vec3(base.x, base.y + 0.16f, base.z), 0.36f, 0.32f, kMetalDark, true, 0.3f);
    addCylinder(glm::vec3(base.x, base.y + 2.42f, base.z), 0.15f, 4.55f, kMetalDark, true, 0.3f);
    // 灯臂朝马路（armDir 指向路面）
    const glm::vec3 arm = glm::normalize(armDir) * 1.45f;
    const float ax = base.x + arm.x;
    const float az = base.z + arm.z;
    addBeam(glm::vec3(base.x, base.y + 4.62f, base.z), glm::vec3(ax, base.y + 4.86f, az), 0.11f, kMetalDark, false,
            0.3f);
    addBox(glm::vec3(ax, base.y + 4.80f, az), glm::vec3(0.78f, 0.16f, 0.34f), kMetalDark, false, 0.3f);
    addBox(glm::vec3(ax, base.y + 4.70f, az), glm::vec3(0.62f, 0.08f, 0.26f),
           glm::vec4(1.0f, 0.90f, 0.66f, 1.0f), false, 0.25f,
           mAtmosphere ? 0.95f : 0.42f);   // V1.10.29：黄昏灯泡更亮
    addGlow(glm::vec3(ax, base.y + 4.62f, az), 1.30f, glm::vec4(1.0f, 0.78f, 0.46f, 1.0f));
    addSolidBox(glm::vec3(base.x, base.y + 2.4f, base.z), glm::vec3(0.34f, 4.8f, 0.34f));
    ++mLampCount;
}

void CityBlock::addTrafficLight(const glm::vec3& base, int dirX, int dirZ) {
    // 立杆 + 横臂（伸向路口中心）+ 三灯信号头
    addCylinder(glm::vec3(base.x, base.y + 2.55f, base.z), 0.22f, 5.10f, kMetalDark, true, 0.3f);
    const float ax = base.x - static_cast<float>(dirX) * 3.30f;
    addBeam(glm::vec3(base.x, base.y + 4.92f, base.z), glm::vec3(ax, base.y + 4.92f, base.z), 0.13f, kMetalDark,
            false, 0.3f);
    addBox(glm::vec3(ax, base.y + 4.55f, base.z), glm::vec3(0.34f, 1.00f, 0.40f), kMetalDark, true, 0.3f);
    const glm::vec4 lights[3] = {{0.90f, 0.22f, 0.18f, 1.0f}, {0.95f, 0.72f, 0.20f, 1.0f}, {0.28f, 0.86f, 0.44f, 1.0f}};
    for (int i = 0; i < 3; ++i) {
        const bool on = (i == 2);
        addBox(glm::vec3(ax, base.y + 4.86f - static_cast<float>(i) * 0.30f, base.z - static_cast<float>(dirZ) * 0.21f),
               glm::vec3(0.20f, 0.20f, 0.06f), lights[i], false, 0.3f, on ? 0.85f : 0.0f);
    }
    addSolidBox(glm::vec3(base.x, base.y + 2.5f, base.z), glm::vec3(0.34f, 5.0f, 0.34f));
}

void CityBlock::addTree(const glm::vec3& base, int seed) {
    // 树池（深色土 + 石缘）
    addBox(glm::vec3(base.x, kWalkY + 0.03f, base.z), glm::vec3(1.25f, 0.06f, 1.25f), kSoil, false, 0.05f);
    for (int s = -1; s <= 1; s += 2) {
        addBox(glm::vec3(base.x + static_cast<float>(s) * 0.66f, kWalkY + 0.06f, base.z),
               glm::vec3(0.10f, 0.12f, 1.36f), kStoneTrim, false, 0.18f);
        addBox(glm::vec3(base.x, kWalkY + 0.06f, base.z + static_cast<float>(s) * 0.66f),
               glm::vec3(1.36f, 0.12f, 0.10f), kStoneTrim, false, 0.18f);
    }
    const float h = 2.15f + 0.45f * hash01(seed, 1, 311);
    addCylinder(glm::vec3(base.x, base.y + h * 0.5f + 0.06f, base.z), 0.26f, h, kTrunk, true, 0.15f);
    // 三团树冠（错开位置，低多边形也能看出体积）
    addSphere(glm::vec3(base.x, base.y + h + 0.55f, base.z),
              glm::vec3(2.05f, 1.55f, 2.05f), glm::mix(kLeaf, kLeafLight, hash01(seed, 2, 313)), true, 0.10f);
    addSphere(glm::vec3(base.x + 0.52f, base.y + h + 0.18f, base.z - 0.34f),
              glm::vec3(1.45f, 1.20f, 1.40f), kLeafDark, true, 0.10f);
    addSphere(glm::vec3(base.x - 0.46f, base.y + h + 0.30f, base.z + 0.40f),
              glm::vec3(1.30f, 1.05f, 1.32f), glm::mix(kLeaf, kLeafDark, 0.4f), true, 0.10f);
    addSolidBox(glm::vec3(base.x, base.y + 0.7f, base.z), glm::vec3(0.42f, 1.4f, 0.42f));
    ++mTreeCount;
}

void CityBlock::addBench(const glm::vec3& base, float yawDeg) {
    const float yaw = glm::radians(yawDeg);
    const float s = std::sin(yaw);
    const float c = std::cos(yaw);
    const glm::vec4 wood(0.420f, 0.300f, 0.190f, 1.0f);
    addBoxYaw(glm::vec3(base.x, base.y + 0.44f, base.z), glm::vec3(1.85f, 0.10f, 0.52f), yawDeg, wood, true, 0.18f);
    addBoxYaw(glm::vec3(base.x - s * 0.24f, base.y + 0.76f, base.z - c * 0.24f), glm::vec3(1.85f, 0.46f, 0.10f),
              yawDeg, wood, true, 0.18f);
    for (int k = -1; k <= 1; k += 2) {
        addBoxYaw(glm::vec3(base.x + static_cast<float>(k) * 0.72f * c, base.y + 0.22f,
                            base.z - static_cast<float>(k) * 0.72f * s),
                  glm::vec3(0.12f, 0.44f, 0.46f), yawDeg, kMetalDark, false, 0.3f);
    }
    // 碰撞按朝向给长宽，斜放时不会出现“看不见的墙”
    const bool alongX = std::abs(c) > 0.5f;
    addSolidBox(glm::vec3(base.x, base.y + 0.4f, base.z),
                alongX ? glm::vec3(1.9f, 0.8f, 0.62f) : glm::vec3(0.62f, 0.8f, 1.9f));
}

void CityBlock::addBin(const glm::vec3& base, int seed) {
    addCylinder(glm::vec3(base.x, base.y + 0.44f, base.z), 0.58f, 0.88f,
                glm::mix(glm::vec4(0.220f, 0.330f, 0.260f, 1.0f), glm::vec4(0.300f, 0.300f, 0.320f, 1.0f),
                         hash01(seed, 1, 317)),
                true, 0.3f);
    addCylinder(glm::vec3(base.x, base.y + 0.92f, base.z), 0.64f, 0.10f, kMetalDark, false, 0.35f);
    addBox(glm::vec3(base.x, base.y + 0.66f, base.z), glm::vec3(0.46f, 0.14f, 0.06f), kMetalDark, false, 0.3f);
    addSolidBox(glm::vec3(base.x, base.y + 0.45f, base.z), glm::vec3(0.62f, 0.9f, 0.62f));
    mBinCount++;
}

// ============================================================================
//  停放车辆
// ============================================================================
void CityBlock::buildCars() {
    // V1.10.13：车辆精简到 3 辆（原 7 辆），只沿大道 / 街道各停一两辆；
    // 车位间距 ≥5.4 m（车身 4.2 m），不再出现前后车重叠；
    // 后巷（x -16.0..-14.2）与巷口一律不放车。
    addCar(glm::vec3(-5.65f, 0.0f, -13.6f), 0.0f, glm::vec4(0.520f, 0.190f, 0.180f, 1.0f));
    addCar(glm::vec3(5.65f, 0.0f, 13.6f), 180.0f, glm::vec4(0.720f, 0.700f, 0.660f, 1.0f));
    addCar(glm::vec3(-18.2f, 0.0f, -4.05f), 90.0f, glm::vec4(0.330f, 0.300f, 0.280f, 1.0f));
}

void CityBlock::addCar(const glm::vec3& base, float yawDeg, const glm::vec4& body) {
    const float yaw = glm::radians(yawDeg);
    const float c = std::cos(yaw);
    const float s = std::sin(yaw);
    auto local = [&](float lx, float lz) {
        return glm::vec3(base.x + lx * c + lz * s, base.y, base.z - lx * s + lz * c);
    };
    const glm::vec4 glass(0.150f, 0.195f, 0.240f, 1.0f);
    const glm::vec4 tire(0.115f, 0.115f, 0.125f, 1.0f);

    // 车身 / 座舱 / 车顶
    const glm::vec3 p0 = local(0.0f, 0.0f);
    addBoxYaw(glm::vec3(p0.x, 0.56f, p0.z), glm::vec3(1.78f, 0.56f, 4.20f), yawDeg, body, true, 0.45f);
    addBoxYaw(glm::vec3(p0.x, 1.00f, p0.z), glm::vec3(1.62f, 0.44f, 2.30f), yawDeg,
              glm::mix(body, glm::vec4(0.10f, 0.12f, 0.14f, 1.0f), 0.25f), true, 0.4f);
    addBoxYaw(glm::vec3(p0.x, 1.24f, p0.z), glm::vec3(1.50f, 0.10f, 1.95f), yawDeg, body, false, 0.4f);
    // 车窗
    addBoxYaw(glm::vec3(p0.x, 1.02f, p0.z), glm::vec3(1.66f, 0.34f, 1.90f), yawDeg, glass, false, 0.75f);
    // 前后灯
    for (int e = -1; e <= 1; e += 2) {
        const glm::vec3 fp = local(0.0f, static_cast<float>(e) * 2.06f);
        addBox(glm::vec3(fp.x, 0.62f, fp.z), glm::vec3(1.46f, 0.16f, 0.10f),
               (e > 0) ? glm::vec4(0.96f, 0.90f, 0.72f, 1.0f) : glm::vec4(0.72f, 0.16f, 0.14f, 1.0f), false, 0.2f,
               (e > 0) ? 0.35f : 0.10f);
        addBox(glm::vec3(fp.x, 0.86f, fp.z), glm::vec3(1.40f, 0.08f, 0.08f), kMetalDark, false, 0.3f);
    }
    // 四个轮子（沿 x 轴的圆柱）
    for (int wx = -1; wx <= 1; wx += 2) {
        for (int wz = -1; wz <= 1; wz += 2) {
            const glm::vec3 wp = local(static_cast<float>(wx) * 0.82f, static_cast<float>(wz) * 1.34f);
            addBeam(glm::vec3(wp.x - 0.10f * c, 0.34f, wp.z + 0.10f * s),
                    glm::vec3(wp.x + 0.10f * c, 0.34f, wp.z - 0.10f * s), 0.66f, tire, false, 0.2f);
        }
    }
    // 碰撞：按车身长宽给一个 AABB（轴对齐近似，转角车用较大一边）
    const bool alongZ = std::abs(std::abs(yawDeg) - 90.0f) > 45.0f;
    addSolidBox(glm::vec3(base.x, 0.8f, base.z),
                alongZ ? glm::vec3(1.85f, 1.6f, 4.25f) : glm::vec3(4.25f, 1.6f, 1.85f));
    // V1.10.13：记录占地矩形，供 --verify 断言「车与车不重叠 / 不进后巷 / 不压出生点」
    const float hx = (alongZ ? 1.85f : 4.25f) * 0.5f;
    const float hz = (alongZ ? 4.25f : 1.85f) * 0.5f;
    mCarRects.push_back(glm::vec4(base.x - hx, base.z - hz, base.x + hx, base.z + hz));
    ++mCarCount;
}

// ============================================================================
//  远景天际线（场地外，纯视觉，不参与碰撞 / 阴影）
// ============================================================================
void CityBlock::buildSkyline() {
    // 远景楼群：只做“街道尽头还有城市”的背景，亮一点 + 自发光模拟空气透视，
    // 并且让开南北大道正对的视野口（否则远处会是一堵黑墙）
    auto block = [&](const glm::vec3& center, const glm::vec3& size, const glm::vec4& color) {
        addBox(center, size, color, false, 0.08f, 0.22f);
        addBox(glm::vec3(center.x, center.y + size.y * 0.5f + 0.2f, center.z),
               glm::vec3(size.x + 0.3f, 0.4f, size.z + 0.3f),
               glm::mix(color, glm::vec4(0.92f, 0.92f, 0.90f, 1.0f), 0.45f), false, 0.08f, 0.20f);
    };
    // 北面 / 南面：楼排让开 |x|<13 的街道口，避免正对镜头形成大片暗面
    for (int i = 0; i < 6; ++i) {
        const float x = -22.0f + static_cast<float>(i) * 8.8f;
        if (std::abs(x) < 13.0f) continue;
        const float h = 10.0f + 9.0f * hash01(i, 1, 331);
        block(glm::vec3(x, h * 0.5f, -21.5f - 2.5f * hash01(i, 3, 337)), glm::vec3(7.6f, h, 8.0f),
              glm::mix(kSkyline, kSkylineWarm, hash01(i, 5, 347)));
        const float h2 = 9.0f + 10.0f * hash01(i, 7, 349);
        block(glm::vec3(x + 2.0f, h2 * 0.5f, 21.8f + 2.2f * hash01(i, 9, 353)), glm::vec3(7.4f, h2, 8.0f),
              glm::mix(kSkylineWarm, kSkyline, hash01(i, 11, 359)));
    }
    // 街道尽头：左右各一段带窗的楼排，正对大道的位置留低矮远景，让大道有纵深感
    auto farBlock = [&](float x, float h, float z, const glm::vec4& color) {
        block(glm::vec3(x, h * 0.5f, z), glm::vec3(11.0f, h, 7.0f), color);
        const float face = (z < 0.0f) ? (z + 3.56f) : (z - 3.56f);   // 朝向场地中心的一面
        // 简单窗格，远处楼群不至于是一块光板
        for (int f = 1; f * 2.6f + 1.6f < h; ++f) {
            for (int k = 0; k < 4; ++k) {
                const float wx = x - 4.2f + static_cast<float>(k) * 2.8f;
                addBox(glm::vec3(wx, static_cast<float>(f) * 2.6f + 1.3f, face), glm::vec3(1.0f, 1.1f, 0.12f),
                       glm::vec4(0.330f, 0.375f, 0.435f, 1.0f), false, 0.55f);
            }
        }
    };
    farBlock(-15.5f, 12.0f, -27.0f, glm::mix(kSkyline, kSkylineWarm, 0.30f));
    farBlock(15.5f, 10.5f, -27.0f, glm::mix(kSkylineWarm, kSkyline, 0.25f));
    farBlock(-16.0f, 11.0f, 27.0f, glm::mix(kSkylineWarm, kSkyline, 0.35f));
    farBlock(16.0f, 9.5f, 27.0f, glm::mix(kSkyline, kSkylineWarm, 0.20f));
    block(glm::vec3(0.0f, 1.9f, -33.5f), glm::vec3(26.0f, 3.8f, 6.0f), glm::mix(kSkyline, kSkylineWarm, 0.5f));
    block(glm::vec3(0.0f, 1.7f, 33.5f), glm::vec3(26.0f, 3.4f, 6.0f), glm::mix(kSkylineWarm, kSkyline, 0.45f));
    // 东西两端：垂直街道方向的楼排（临街面补窗与层线，否则拆楼后从空地看过去是一面平板墙）
    for (int i = 0; i < 4; ++i) {
        const float z = -13.0f + static_cast<float>(i) * 8.6f;
        const float h = 11.0f + 8.0f * hash01(i, 13, 367);
        const float cxL = -28.0f - 2.0f * hash01(i, 15, 373);
        const float cxR = 28.0f + 2.0f * hash01(i, 19, 383);
        block(glm::vec3(cxL, h * 0.5f, z), glm::vec3(8.0f, h, 7.6f),
              glm::mix(kSkyline, kSkylineWarm, hash01(i, 17, 379)));
        block(glm::vec3(cxR, h * 0.5f, z), glm::vec3(8.0f, h, 7.6f),
              glm::mix(kSkylineWarm, kSkyline, hash01(i, 21, 389)));
        for (int side = -1; side <= 1; side += 2) {
            const float cx = (side < 0) ? cxL : cxR;
            const float faceX = cx - static_cast<float>(side) * 4.02f;   // 朝向场地中心的一面
            for (int f = 1; f <= 3; ++f) {
                const float y = 2.9f * static_cast<float>(f) + 0.6f;
                if (y + 0.7f > h) break;
                for (int k = -1; k <= 1; k += 2) {
                    addBox(glm::vec3(faceX, y, z + static_cast<float>(k) * 1.9f), glm::vec3(0.12f, 1.10f, 1.10f),
                           glm::vec4(0.320f, 0.360f, 0.420f, 1.0f), false, 0.55f);
                }
                addBox(glm::vec3(faceX + static_cast<float>(side) * 0.04f, y - 1.35f, z),
                       glm::vec3(0.10f, 0.12f, 6.9f), glm::mix(kSkyline, glm::vec4(0.9f, 0.9f, 0.88f, 1.0f), 0.5f),
                       false, 0.2f);
            }
        }
    }
    // 街道尽头的地面延伸（让远处路口不是断头）
    addBox(glm::vec3(0.0f, 0.02f, -19.0f), glm::vec3(14.0f, 0.05f, 6.0f), kAsphalt, false, 0.08f);
    addBox(glm::vec3(0.0f, 0.02f, 19.0f), glm::vec3(14.0f, 0.05f, 6.0f), kAsphalt, false, 0.08f);
    addBox(glm::vec3(-26.0f, 0.02f, 0.0f), glm::vec3(6.0f, 0.05f, 11.0f), kAsphalt, false, 0.08f);
    addBox(glm::vec3(26.0f, 0.02f, 0.0f), glm::vec3(6.0f, 0.05f, 11.0f), kAsphalt, false, 0.08f);
    (void)kPi;
}

} // namespace kese
