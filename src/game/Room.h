#pragma once
#include <glm/glm.hpp>
#include <vector>
#include "core/Params.h"
#include "gfx/Scene.h"

namespace kese {

struct Aabb {
    glm::vec3 min{0.0f};
    glm::vec3 max{0.0f};
};

struct RoomPiece {
    glm::vec3 center{0.0f};
    glm::vec3 size{1.0f};
    glm::vec4 color{0.5f, 0.5f, 0.5f, 1.0f};
    float specular = 0.25f;
    bool castShadow = true;
};

// 灰盒房间：30x20 m 盒状墙体 + 3 个掩体 + 1 出生点 + 2 出怪点
class Room {
public:
    void rebuild(const GameParams& params);

    const std::vector<Aabb>& solids() const { return mSolids; }
    const std::vector<RoomPiece>& pieces() const { return mPieces; }

    void buildRenderObjects(std::vector<RenderObject>& out) const;

    // 射线：命中房间内所有实体（墙/地/顶/掩体），返回最近距离与法线
    bool raycast(const glm::vec3& origin, const glm::vec3& dir, float maxT,
                 float& tHit, glm::vec3& normal) const;
    bool lineOfSight(const glm::vec3& a, const glm::vec3& b) const;

    // 圆（半径 r）与所有阻挡体在 XZ 平面做推出，并夹在房间边界内
    void resolveCircle(glm::vec3& position, float radius) const;

    glm::vec3 playerSpawn() const { return mPlayerSpawn; }
    glm::vec3 enemySpawn(int index) const {
        return mEnemySpawns[static_cast<size_t>(index % 2)];
    }
    glm::vec3 center() const { return glm::vec3(0.0f, 0.0f, 0.0f); }
    glm::vec3 compareSubject() const { return mCompareSubject; }

    float width() const { return mWidth; }
    float depth() const { return mDepth; }
    float height() const { return mHeight; }
    float worldExtent() const { return glm::max(mWidth, mDepth) * 0.75f + 4.0f; }

private:
    std::vector<Aabb> mSolids;
    std::vector<RoomPiece> mPieces;
    glm::vec3 mPlayerSpawn{0.0f, 0.0f, 7.0f};
    glm::vec3 mEnemySpawns[2];
    glm::vec3 mCompareSubject{0.0f, 1.0f, -2.0f};
    float mWidth = 30.0f;
    float mDepth = 20.0f;
    float mHeight = 5.0f;
};

} // namespace kese
