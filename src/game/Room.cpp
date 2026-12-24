#include "game/Room.h"
#include <algorithm>
#include <cmath>

namespace kese {
namespace {

bool rayAabb(const glm::vec3& ro, const glm::vec3& rd, const glm::vec3& mn, const glm::vec3& mx,
             float& tHit, glm::vec3& normal) {
    float tmin = 0.0f;
    float tmax = 1.0e30f;
    int axis = -1;
    float sign = 0.0f;
    for (int i = 0; i < 3; ++i) {
        if (std::abs(rd[i]) < 1.0e-8f) {
            if (ro[i] < mn[i] || ro[i] > mx[i]) return false;
            continue;
        }
        const float inv = 1.0f / rd[i];
        float t1 = (mn[i] - ro[i]) * inv;
        float t2 = (mx[i] - ro[i]) * inv;
        float s = -1.0f;
        if (t1 > t2) {
            std::swap(t1, t2);
            s = 1.0f;
        }
        if (t1 > tmin) {
            tmin = t1;
            axis = i;
            sign = s;
        }
        tmax = std::min(tmax, t2);
        if (tmin > tmax) return false;
    }
    if (axis < 0) return false;
    tHit = tmin;
    normal = glm::vec3(0.0f);
    normal[axis] = sign;
    return true;
}

// 圆与 AABB 在 XZ 平面上的分离
void pushOutCircle(glm::vec3& p, float radius, const Aabb& box) {
    // 垂直方向不重叠则忽略（地面/天花不会挡住玩家）
    if (p.y >= box.max.y - 0.05f || p.y + 1.8f <= box.min.y) return;

    const float closestX = glm::clamp(p.x, box.min.x, box.max.x);
    const float closestZ = glm::clamp(p.z, box.min.z, box.max.z);
    float dx = p.x - closestX;
    float dz = p.z - closestZ;
    const float distSq = dx * dx + dz * dz;

    if (distSq > radius * radius) return;

    if (distSq > 1.0e-8f) {
        const float dist = std::sqrt(distSq);
        const float push = radius - dist;
        p.x += (dx / dist) * push;
        p.z += (dz / dist) * push;
        return;
    }

    // 圆心已在盒内：沿最小穿透轴推出
    const float toMinX = p.x - box.min.x;
    const float toMaxX = box.max.x - p.x;
    const float toMinZ = p.z - box.min.z;
    const float toMaxZ = box.max.z - p.z;
    const float minPen = std::min(std::min(toMinX, toMaxX), std::min(toMinZ, toMaxZ));
    if (minPen == toMinX) {
        p.x = box.min.x - radius;
    } else if (minPen == toMaxX) {
        p.x = box.max.x + radius;
    } else if (minPen == toMinZ) {
        p.z = box.min.z - radius;
    } else {
        p.z = box.max.z + radius;
    }
}

} // namespace

void Room::rebuild(const GameParams& params) {
    mSolids.clear();
    mPieces.clear();
    mEnemySpawns.clear();
    mLabScene = params.labScene;

    if (mLabScene) {
        if (mTheme == RoomTheme::CityStreet) {
            mCity.build(params);
            mWidth = mCity.width();
            mDepth = mCity.depth();
            mHeight = mCity.height();
            mCity.collectSolids(mSolids);
            mPlayerSpawn = mCity.playerSpawn();
            mEnemySpawns.reserve(static_cast<size_t>(mCity.spawnCount()));
            for (int i = 0; i < mCity.spawnCount(); ++i) mEnemySpawns.push_back(mCity.spawn(i));
            mCompareSubject = mCity.compareSubject();
            if (params.cityAtmosphere) {
                // V1.10.29：黄昏——低角度暖橙主光（太阳贴近街谷尽头）+ 压暗偏暖的天空，
                // 配合薄雾把远处楼体压灰，近处保留暖色高光；环境光由 Game::buildScene 调暗。
                // V1.10.33：太阳方位改成可调参数（GameParams::citySunYawDeg / citySunElevDeg）。
                // 先按方位 / 仰角算出「指向太阳」的单位向量，再取反得到入射光方向。
                // 仰角从 27° 抬到 46°，楼影明显变短，街面与迎光面被直射的比例上升。
                const float sunYaw = glm::radians(params.citySunYawDeg);
                const float sunElev = glm::radians(params.citySunElevDeg);
                const glm::vec3 toSun{std::cos(sunElev) * std::sin(sunYaw), std::sin(sunElev),
                                      std::cos(sunElev) * std::cos(sunYaw)};
                mLightDir = -glm::normalize(toSun);
                mLightColor = glm::vec3(1.0f, 0.75f, 0.52f);
                mLightIntensity = 1.24f;   // V1.10.32：1.25 → 1.50（看清楚路和怪，仍低于白天 1.30 的白感）
                mClearColor = glm::vec3(0.68f, 0.55f, 0.53f);   // 天空亮度 1.80，偏暖不返蓝
            } else {
                // 参考图的氛围光：午后偏西的暖白日光 + 偏蓝的天空（城市街谷）
                mLightDir = glm::normalize(glm::vec3(-0.52f, -0.74f, 0.42f));
                mLightColor = glm::vec3(1.0f, 0.94f, 0.84f);
                mLightIntensity = 1.30f;
                mClearColor = glm::vec3(0.55f, 0.71f, 0.88f);
            }
            return;
        }
        if (mTheme == RoomTheme::MarshWild) {
            mMarsh.build(params);
            mWidth = mMarsh.width();
            mDepth = mMarsh.depth();
            mHeight = mMarsh.height();
            mMarsh.collectSolids(mSolids);
            mPlayerSpawn = mMarsh.playerSpawn();
            mEnemySpawns.reserve(static_cast<size_t>(mMarsh.spawnCount()));
            for (int i = 0; i < mMarsh.spawnCount(); ++i) mEnemySpawns.push_back(mMarsh.spawn(i));
            mCompareSubject = mMarsh.compareSubject();
            // 参考图的氛围光：阴天漫射的冷绿日光 + 灰绿天光（沼泽湿气）
            mLightDir = glm::normalize(glm::vec3(-0.12f, -0.97f, -0.20f));
            mLightColor = glm::vec3(0.86f, 0.94f, 0.82f);
            mLightIntensity = 1.18f;
            mClearColor = glm::vec3(0.40f, 0.46f, 0.42f);
            return;
        }
        if (mTheme == RoomTheme::CourtyardSun) {
            mCourtyard.build(params);
            mWidth = mCourtyard.width();
            mDepth = mCourtyard.depth();
            mHeight = mCourtyard.height();
            mCourtyard.collectSolids(mSolids);
            mPlayerSpawn = mCourtyard.playerSpawn();
            mEnemySpawns.reserve(static_cast<size_t>(mCourtyard.spawnCount()));
            for (int i = 0; i < mCourtyard.spawnCount(); ++i) mEnemySpawns.push_back(mCourtyard.spawn(i));
            mCompareSubject = mCourtyard.compareSubject();
            // 参考图的氛围光：右后上方的暖黄日光 + 偏青的环境暗部（晴天正午）
            mLightDir = glm::normalize(glm::vec3(-0.42f, -0.74f, 0.52f));
            mLightColor = glm::vec3(1.0f, 0.87f, 0.66f);
            mLightIntensity = 1.32f;
            mClearColor = glm::vec3(0.60f, 0.78f, 0.90f);
            return;
        }
        mLab.build(params);
        mWidth = mLab.width();
        mDepth = mLab.depth();
        mHeight = mLab.height();
        mLab.collectSolids(mSolids);
        mPlayerSpawn = mLab.playerSpawn();
        mEnemySpawns.reserve(static_cast<size_t>(mLab.spawnCount()));
        for (int i = 0; i < mLab.spawnCount(); ++i) mEnemySpawns.push_back(mLab.spawn(i));
        mCompareSubject = mLab.compareSubject();
        // 参考图的氛围光：左前上方的暖橙主光 + 紫色冷暗部
        mLightDir = glm::normalize(glm::vec3(0.40f, -0.82f, -0.42f));
        mLightColor = glm::vec3(1.0f, 0.73f, 0.47f);
        mLightIntensity = 1.10f;
        mClearColor = glm::vec3(0.05f, 0.032f, 0.065f);
        return;
    }

    mLightDir = glm::normalize(glm::vec3(-0.45f, -1.0f, -0.35f));
    mLightColor = glm::vec3(1.0f, 0.98f, 0.94f);
    mLightIntensity = 1.15f;
    mClearColor = glm::vec3(0.07f, 0.08f, 0.09f);

    mWidth = glm::clamp(params.roomWidth, 12.0f, 60.0f);
    mDepth = glm::clamp(params.roomDepth, 12.0f, 60.0f);
    mHeight = params.roomHeight;

    const float W = mWidth;
    const float D = mDepth;
    const float H = mHeight;
    const float wallThickness = 0.6f;

    auto addSolid = [&](const glm::vec3& center, const glm::vec3& size) {
        mSolids.push_back({center - size * 0.5f, center + size * 0.5f});
    };
    auto addPiece = [&](const glm::vec3& center, const glm::vec3& size, const glm::vec4& color,
                        float specular = 0.25f, bool castShadow = true) {
        mPieces.push_back({center, size, color, specular, castShadow});
        addSolid(center, size);
    };

    // 地面 / 天花
    addPiece({0.0f, -0.5f, 0.0f}, {W, 1.0f, D}, {0.32f, 0.30f, 0.27f, 1.0f}, 0.15f);
    addPiece({0.0f, H + 0.5f, 0.0f}, {W, 1.0f, D}, glm::vec4(params.ceilingColor, 1.0f), 0.1f, false);

    // 四面墙
    addPiece({0.0f, H * 0.5f, -D * 0.5f - wallThickness * 0.5f}, {W + wallThickness * 2.0f, H, wallThickness},
             {0.46f, 0.48f, 0.52f, 1.0f}, 0.25f, false);
    addPiece({0.0f, H * 0.5f, D * 0.5f + wallThickness * 0.5f}, {W + wallThickness * 2.0f, H, wallThickness},
             {0.42f, 0.44f, 0.48f, 1.0f}, 0.25f, false);
    addPiece({-W * 0.5f - wallThickness * 0.5f, H * 0.5f, 0.0f}, {wallThickness, H, D},
             {0.44f, 0.46f, 0.50f, 1.0f}, 0.25f, false);
    addPiece({W * 0.5f + wallThickness * 0.5f, H * 0.5f, 0.0f}, {wallThickness, H, D},
             {0.44f, 0.46f, 0.50f, 1.0f}, 0.25f, false);

    // 壁柱：制造深度/法线不连续，方便看描边
    const float pillarX = W * 0.5f - 0.02f;   // 吃进墙里，避免共面 z-fighting
    addPiece({-pillarX, H * 0.5f, -D * 0.22f}, {0.55f, H, 1.0f}, {0.40f, 0.42f, 0.46f, 1.0f});
    addPiece({pillarX, H * 0.5f, D * 0.22f}, {0.55f, H, 1.0f}, {0.40f, 0.42f, 0.46f, 1.0f});

    // 3 个掩体
    // 1) 横置矮墙
    addPiece({-W * 0.17f, 0.55f, 0.0f}, {W * 0.22f, 1.1f, 1.0f}, {0.50f, 0.57f, 0.36f, 1.0f}, 0.35f);
    // 2) 纵置矮墙
    addPiece({W * 0.21f, 0.55f, -D * 0.06f}, {1.0f, 1.1f, D * 0.30f}, {0.46f, 0.53f, 0.34f, 1.0f}, 0.35f);
    // 3) 高柱
    addPiece({W * 0.03f, 1.6f, -D * 0.29f}, {2.2f, 3.2f, 2.2f}, {0.68f, 0.55f, 0.36f, 1.0f}, 0.45f);

    // 薄几何回归道具：薄墙（5cm 厚）+ 细立柱（7cm 见方），用于 10m 处描边不丢边检查
    addPiece({-4.0f, 0.9f, -4.2f}, {2.2f, 1.8f, 0.05f}, {0.42f, 0.50f, 0.40f, 1.0f}, 0.3f);
    addPiece({-2.6f, 1.3f, -5.4f}, {0.07f, 2.6f, 0.07f}, {0.46f, 0.48f, 0.42f, 1.0f}, 0.3f);

    // 地面网格线（仅供空间感知，很薄；贴地掠射时两条描边合并属正常视觉，判据按 max(4·W_eff, 2·(W_eff+FXAA)) 容错）
    const glm::vec4 gridColor{0.26f, 0.25f, 0.235f, 1.0f};
    for (float x = -std::floor(W * 0.5f / 5.0f) * 5.0f; x <= W * 0.5f; x += 5.0f) {
        if (std::abs(x) < 0.1f) continue;
        mPieces.push_back({{x, 0.011f, 0.0f}, {0.05f, 0.022f, D}, gridColor, 0.05f});
    }
    for (float z = -std::floor(D * 0.5f / 5.0f) * 5.0f; z <= D * 0.5f; z += 5.0f) {
        if (std::abs(z) < 0.1f) continue;
        mPieces.push_back({{0.0f, 0.011f, z}, {W, 0.022f, 0.05f}, gridColor, 0.05f});
    }

    // 出生点 / 出怪点（灰盒：2 个；实验室：4 个）
    mPlayerSpawn = glm::vec3(0.0f, 0.0f, D * 0.5f - 3.0f);
    mEnemySpawns = {
        glm::vec3(-W * 0.5f + 2.6f, 0.0f, -D * 0.5f + 2.6f),
        glm::vec3(W * 0.5f - 2.6f, 0.0f, -D * 0.5f + 2.6f),
    };
    mCompareSubject = glm::vec3(0.0f, 1.1f, -D * 0.12f);
}

int Room::cityGlowCount() const {
    if (!mLabScene || mTheme != RoomTheme::CityStreet) return 0;
    return mCity.glowCount();
}

glm::vec3 Room::enemySpawn(int index) const {
    if (mEnemySpawns.empty()) return glm::vec3(0.0f);
    const int n = static_cast<int>(mEnemySpawns.size());
    return mEnemySpawns[static_cast<size_t>(((index % n) + n) % n)];
}

void Room::buildRenderObjects(std::vector<RenderObject>& opaque, std::vector<RenderObject>& transparent, float time,
                              const glm::vec3& cameraPos) const {
    if (mLabScene) {
        if (mTheme == RoomTheme::CityStreet) {
            mCity.buildRenderObjects(opaque, transparent, time, cameraPos);
        } else if (mTheme == RoomTheme::MarshWild) {
            mMarsh.buildRenderObjects(opaque, transparent, time, cameraPos);
        } else if (mTheme == RoomTheme::CourtyardSun) {
            mCourtyard.buildRenderObjects(opaque, transparent, time, cameraPos);
        } else {
            mLab.buildRenderObjects(opaque, transparent, time, cameraPos);
        }
        return;
    }
    opaque.reserve(opaque.size() + mPieces.size());
    for (const RoomPiece& piece : mPieces) {
        glm::mat4 model(1.0f);
        model = glm::translate(model, piece.center);
        model = glm::scale(model, piece.size);
        RenderObject obj;
        obj.mesh = &prims::cube();
        obj.model = model;
        obj.color = piece.color;
        obj.specular = piece.specular;
        obj.castShadow = piece.castShadow;
        opaque.push_back(obj);
    }
}

bool Room::raycast(const glm::vec3& origin, const glm::vec3& dir, float maxT,
                   float& tHit, glm::vec3& normal) const {
    bool found = false;
    float best = maxT;
    glm::vec3 bestNormal(0.0f);
    for (const Aabb& box : mSolids) {
        float t = 0.0f;
        glm::vec3 n(0.0f);
        if (!rayAabb(origin, dir, box.min, box.max, t, n)) continue;
        if (t < best) {
            best = t;
            bestNormal = n;
            found = true;
        }
    }
    if (found) {
        tHit = best;
        normal = bestNormal;
    }
    return found;
}

bool Room::lineOfSight(const glm::vec3& a, const glm::vec3& b) const {
    const glm::vec3 delta = b - a;
    const float dist = glm::length(delta);
    if (dist < 1.0e-4f) return true;
    float t = 0.0f;
    glm::vec3 n(0.0f);
    if (!raycast(a, delta / dist, dist, t, n)) return true;
    return t >= dist - 0.05f;
}

void Room::resolveCircle(glm::vec3& position, float radius) const {
    // V1.10.26：多迭代 3 轮——墙角 / 车与楼之间这类「凹角」里，单轮推出可能把圆顶进相邻盒体，
    // 下一轮才被推回来，表现为贴墙时原地抖动或卡死。多轮收敛后每帧都能稳定脱离。
    for (int pass = 0; pass < 3; ++pass) {
        bool moved = false;
        for (const Aabb& box : mSolids) {
            const glm::vec3 before = position;
            pushOutCircle(position, radius, box);
            const glm::vec3 d = position - before;
            if (d.x * d.x + d.z * d.z > 1.0e-10f) moved = true;
        }
        if (!moved) break;
    }
    // 边界兜底：保证不会掉出房间
    const float halfW = mWidth * 0.5f - radius;
    const float halfD = mDepth * 0.5f - radius;
    position.x = glm::clamp(position.x, -halfW, halfW);
    position.z = glm::clamp(position.z, -halfD, halfD);
}

} // namespace kese
