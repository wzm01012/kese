#pragma once
#include <glm/glm.hpp>
#include <vector>
#include "core/Params.h"
#include "game/AlchemyLab.h"
#include "game/CityBlock.h"
#include "game/Courtyard.h"
#include "game/Marsh.h"
#include "gfx/Scene.h"

namespace kese {

struct RoomPiece {
    glm::vec3 center{0.0f};
    glm::vec3 size{1.0f};
    glm::vec4 color{0.5f, 0.5f, 0.5f, 1.0f};
    float specular = 0.25f;
    bool castShadow = true;
};

// 关卡场景主题（V1.8.1 / V1.10.3 / V1.10.8）：暗色炼金实验室 / 阳光庭院 / 雾沼湿地 / 城市街区
enum class RoomTheme { LabDark = 0, CourtyardSun, MarshWild, CityStreet };

// 关卡场景：默认 = V0.2 的炼金实验室（48×34×11.5 m，含 4 个出怪点），
// V1.8.1 起第二关切到同尺寸的阳光庭院（同一套碰撞 / 出生点布局）；
// 关掉 labScene 则回退到 30×20 m 参数化灰盒房间（调试/参数热重载用）。
class Room {
public:
    void rebuild(const GameParams& params);

    bool labScene() const { return mLabScene; }
    void setTheme(RoomTheme theme) { mTheme = theme; }
    RoomTheme theme() const { return mTheme; }
    // 自检用：当前是否是阳光庭院（第二关）
    bool courtyardScene() const { return mLabScene && mTheme == RoomTheme::CourtyardSun; }
    const Courtyard& courtyard() const { return mCourtyard; }
    // 自检用：当前是否是雾沼湿地（第四关）
    bool marshScene() const { return mLabScene && mTheme == RoomTheme::MarshWild; }
    const Marsh& marsh() const { return mMarsh; }
    // 自检用：当前是否是城市街区（第一关）
    bool cityScene() const { return mLabScene && mTheme == RoomTheme::CityStreet; }
    const CityBlock& city() const { return mCity; }

    const std::vector<Aabb>& solids() const { return mSolids; }
    const std::vector<RoomPiece>& pieces() const { return mPieces; }

    // 不透明结构 + 透明氛围（药水玻璃/光斑/光柱/法阵/烛火），透明物体未排序
    void buildRenderObjects(std::vector<RenderObject>& opaque, std::vector<RenderObject>& transparent, float time,
                            const glm::vec3& cameraPos) const;

    // 射线：命中房间内所有实体（墙/地/顶/掩体），返回最近距离与法线
    bool raycast(const glm::vec3& origin, const glm::vec3& dir, float maxT, float& tHit, glm::vec3& normal) const;
    bool lineOfSight(const glm::vec3& a, const glm::vec3& b) const;

    // 圆（半径 r）与所有阻挡体在 XZ 平面做推出，并夹在房间边界内
    void resolveCircle(glm::vec3& position, float radius) const;

    glm::vec3 playerSpawn() const { return mPlayerSpawn; }
    int enemySpawnCount() const { return static_cast<int>(mEnemySpawns.size()); }
    glm::vec3 enemySpawn(int index) const;
    glm::vec3 center() const { return glm::vec3(0.0f, 0.0f, 0.0f); }
    glm::vec3 compareSubject() const { return mCompareSubject; }

    float width() const { return mWidth; }
    float depth() const { return mDepth; }
    float height() const { return mHeight; }
    float worldExtent() const { return glm::max(mWidth, mDepth) * 0.75f + 4.0f; }

    // —— 场景光照（实验室是暖橙主光 + 暗紫环境）——
    glm::vec3 lightDir() const { return mLightDir; }
    glm::vec3 lightColor() const { return mLightColor; }
    float lightIntensity() const { return mLightIntensity; }
    glm::vec3 clearColor() const { return mClearColor; }
    // V1.10.29：第一关灯光 / 招牌光晕数量（自检用）
    int cityGlowCount() const;

private:
    std::vector<Aabb> mSolids;
    std::vector<RoomPiece> mPieces;
    AlchemyLab mLab;
    Courtyard mCourtyard;
    Marsh mMarsh;
    CityBlock mCity;
    RoomTheme mTheme = RoomTheme::LabDark;
    bool mLabScene = true;
    glm::vec3 mPlayerSpawn{0.0f, 0.0f, 7.0f};
    std::vector<glm::vec3> mEnemySpawns;
    glm::vec3 mCompareSubject{0.0f, 1.0f, -2.0f};
    float mWidth = 48.0f;
    float mDepth = 34.0f;
    float mHeight = 11.5f;
    glm::vec3 mLightDir{-0.45f, -1.0f, -0.35f};
    glm::vec3 mLightColor{1.0f, 0.98f, 0.94f};
    float mLightIntensity = 1.15f;
    glm::vec3 mClearColor{0.07f, 0.08f, 0.09f};
};

} // namespace kese
