#pragma once
#include <glm/glm.hpp>
#include <vector>
#include "core/Params.h"
#include "game/AlchemyLab.h"   // 复用 Aabb
#include "gfx/Scene.h"

namespace kese {

// 第三关 · 雾沼湿地（V1.10.3）
// 参考图：方形沼泽场地——草地 / 泥地为主体，只保留少量水塘、溪流和跨水木桥；
// 边界不再是石墙，改成天然悬崖 / 岩壁围合（带碰撞，玩家走不出去）。
// 保留草丛 / 芦苇、石块、倒木 / 木板桥、绿褐沼泽色调。
//
// 与 AlchemyLab / Courtyard 同接口：尺寸 / 出生点 / 碰撞盒 / 渲染对象，
// 全部程序化几何 + 材质，不依赖贴图，复用现有 toon/透明管线（不新增 pass、不改着色器）。
class Marsh {
public:
    void build(const GameParams& params);
    void collectSolids(std::vector<Aabb>& out) const;
    void buildRenderObjects(std::vector<RenderObject>& opaque, std::vector<RenderObject>& transparent,
                            float time, const glm::vec3& cameraPos) const;

    float width() const { return mWidth * mScale.x; }
    float depth() const { return mDepth * mScale.z; }
    float height() const { return mHeight * mScale.y; }
    float worldExtent() const { return 37.0f * glm::max(mScale.x, mScale.z); }
    glm::vec3 playerSpawn() const { return mScaleMat * glm::vec4(mPlayerSpawn, 1.0f); }
    int spawnCount() const { return static_cast<int>(mSpawns.size()); }
    glm::vec3 spawn(int index) const;
    glm::vec3 compareSubject() const { return mScaleMat * glm::vec4(glm::vec3(0.0f, 1.1f, -3.2f), 1.0f); }

    // 自检用：静态几何 / 水量 / 桥 / 悬崖规模
    int pieceCount() const { return static_cast<int>(mPieces.size()); }
    int solidCount() const { return static_cast<int>(mSolids.size()); }
    int waterCount() const { return static_cast<int>(mWaters.size()); }
    int toxicWaterCount() const;
    bool isToxic(const glm::vec3& worldPos) const;
    int rippleCount() const { return static_cast<int>(mRipples.size()); }
    int reedCount() const { return mReedCount; }
    int bridgeCount() const { return mBridgeCount; }
    int cliffCount() const { return mCliffCount; }
    // V1.10.35：贴地叠面自检——统计「顶面间距 < gap 且 XZ 投影重叠」的地面贴片对数（应为 0）
    int coplanarFloorPairs(float gap) const;
    // V1.10.35：地面贴片里最低的底面 y（应 > 草地基底顶面 0.060，说明没有沉进基底）
    float floorDecalMinBottom() const;
    // V1.10.35：地面贴片层数 / 贴片总数（分层抬升后用于自检与截图核对）
    int floorDecalCount() const;
    // V1.10.35：地面贴片最高的顶面 y（避免逐层抬升失控堆成台阶）
    float floorDecalMaxTop() const;
    float groundPlateTop() const { return mGroundPlateTop; }

private:
    struct Piece {
        int mesh = 0;   // 0 立方 / 1 圆柱 / 2 球 / 3 圆锥 / 4 环
        glm::mat4 model{1.0f};
        glm::vec4 color{0.5f, 0.5f, 0.5f, 1.0f};
        float specular = 0.2f;
        float emissive = 0.0f;
        bool castShadow = true;
    };
    struct Water {
        glm::vec3 pos{0.0f};
        float radiusX = 1.0f;
        float radiusZ = 1.0f;
        float phase = 0.0f;
        bool toxic = false;
    };
    struct Ripple {
        glm::vec3 pos{0.0f};
        float radiusX = 1.0f;
        float radiusZ = 1.0f;
        float phase = 0.0f;
        float speed = 0.5f;
    };

    // —— 构建辅助 ——
    void addBox(const glm::vec3& center, const glm::vec3& size, const glm::vec4& color, bool castShadow = true,
                float specular = 0.20f, float emissive = 0.0f);
    void addBoxYaw(const glm::vec3& center, const glm::vec3& size, float yawDeg, const glm::vec4& color,
                   bool castShadow = true, float specular = 0.20f, float emissive = 0.0f);
    void addBoxRotZ(const glm::vec3& center, const glm::vec3& size, float rotZDeg, const glm::vec4& color,
                    bool castShadow = true, float specular = 0.20f, float emissive = 0.0f);
    void addCylinder(const glm::vec3& center, float diameter, float height, const glm::vec4& color,
                     bool castShadow = true, float specular = 0.2f, float emissive = 0.0f);
    void addDiscXZ(const glm::vec3& center, float sizeX, float sizeZ, float thickness, const glm::vec4& color,
                   bool castShadow = false, float specular = 0.2f, float emissive = 0.0f);
    void addSphere(const glm::vec3& center, const glm::vec3& diameterXYZ, const glm::vec4& color,
                   bool castShadow = true, float specular = 0.25f, float emissive = 0.0f);
    void addCone(const glm::vec3& center, float diameter, float height, const glm::vec4& color,
                 bool castShadow = false, float specular = 0.2f, float emissive = 0.0f);
    void addTorus(const glm::vec3& center, float diameter, float flatY, const glm::vec3& rotDeg,
                  const glm::vec4& color, bool castShadow = false, float specular = 0.4f, float emissive = 0.0f);
    void addBeam(const glm::vec3& a, const glm::vec3& b, float diameter, const glm::vec4& color,
                 bool castShadow = false, float specular = 0.3f, float emissive = 0.0f);
    void addSolidBox(const glm::vec3& center, const glm::vec3& size);
    void addWater(const glm::vec3& center, float radiusX, float radiusZ, float depth, bool toxic = false);
    void addReedClump(const glm::vec3& base, int blades, int seed);
    void addBoulder(const glm::vec3& base, float size, int seed, bool solid);

    void buildFloor();
    // V1.10.35：贴地薄片高度归一化（消除互相叠压贴片的共面 → 修地板穿模闪烁）
    void normalizeGroundPlates(float step);
    float mGroundPlateTop = 0.0f;   // 归一化后最高的贴片顶面（自检用）
    void buildCliffs();
    void buildWater();
    void buildBridge();
    void buildProps();
    void buildReeds();

    // —— 每帧动态特效 ——
    void emitRipples(std::vector<RenderObject>& transparent, float time) const;
    void emitSpores(std::vector<RenderObject>& transparent, float time) const;
    void emitToxicBubbles(std::vector<RenderObject>& transparent, float time) const;

    std::vector<Piece> mPieces;
    std::vector<Aabb> mSolids;
    std::vector<Water> mWaters;
    std::vector<Ripple> mRipples;
    std::vector<glm::vec3> mSpawns;
    glm::vec3 mPlayerSpawn{0.0f, 0.0f, 15.2f};

    int mReedCount = 0;
    int mBridgeCount = 0;
    int mCliffCount = 0;

    float mWidth = 48.0f;
    float mDepth = 34.0f;
    float mHeight = 11.5f;
    glm::vec3 mScale{1.0f};
    glm::mat4 mScaleMat{1.0f};
};

} // namespace kese
