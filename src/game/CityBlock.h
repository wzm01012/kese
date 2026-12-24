#pragma once
#include <glm/glm.hpp>
#include <vector>
#include "core/Params.h"
#include "game/AlchemyLab.h"   // 复用 Aabb
#include "gfx/Scene.h"

namespace kese {

// 第一关 · 街区十字路口（V1.10.8）
// 参考图：城市街角——纵横两条马路 + 斑马线 / 车道虚线、人行道与路缘、
// 成排的砖楼与临街店铺立面（招牌 / 雨棚 / 橱窗）、路口红绿灯、
// 街灯 / 停放车辆 / 垃圾箱 / 树池 / 街角小广场，以及可走进去的店铺内部。
// 全部程序化低多边形几何 + 材质（不依赖贴图），复用现有 toon / 透明管线。
//
// 与 AlchemyLab / Courtyard / Marsh 同接口：尺寸 / 出生点 / 碰撞盒 / 渲染对象，
// 场地 48×34×11.5 m，4 个出怪点全部落在马路上，玩家出生在南侧马路。
class CityBlock {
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
    glm::vec3 compareSubject() const { return mScaleMat * glm::vec4(glm::vec3(0.0f, 1.1f, 1.2f), 1.0f); }

    // 自检用：静态几何 / 碰撞 / 街区要素规模
    int pieceCount() const { return static_cast<int>(mPieces.size()); }
    int solidCount() const { return static_cast<int>(mSolids.size()); }
    int buildingCount() const { return mBuildingCount; }
    int windowCount() const { return mWindowCount; }
    int enterableCount() const { return mEnterableCount; }
    int crosswalkCount() const { return mCrosswalkCount; }
    int lampCount() const { return mLampCount; }
    // V1.10.29：灯光 / 招牌的光晕（透明球，只做氛围，不进碰撞与阴影）
    int glowCount() const { return static_cast<int>(mGlows.size()); }
    int carCount() const { return mCarCount; }
    // V1.10.13：每辆车的水平占地矩形（x0, z0, x1, z1，未缩放），自检用来断言不重叠 / 不进巷子
    const std::vector<glm::vec4>& carFootprints() const { return mCarRects; }
    int treeCount() const { return mTreeCount; }
    int binCount() const { return mBinCount; }
    // V1.10.9：拆楼后腾出的可走空地（停车场 / 口袋公园 / 广场扩建）数量与面积（㎡，未缩放）
    int openLotCount() const { return mLotCount; }
    float openArea() const { return mOpenArea; }
    // 玩家出生点是否落在马路（可走）上：自检与关卡入口提示共用
    bool playerSpawnOnRoad() const { return true; }

private:
    struct Piece {
        int mesh = 0;   // 0 立方 / 1 圆柱 / 2 球 / 3 圆锥 / 4 环
        glm::mat4 model{1.0f};
        glm::vec4 color{0.5f, 0.5f, 0.5f, 1.0f};
        float specular = 0.2f;
        float emissive = 0.0f;
        bool castShadow = true;
    };
    // 一栋楼：底层店面 + 上部楼体 + 女儿墙 / 水塔 / 防火梯
    struct BuildingSpec {
        float xa = 0.0f;          // 沿街左端
        float xb = 0.0f;          // 沿街右端
        int floors = 4;           // 层数（含底层店面）
        glm::vec4 body{0.55f, 0.33f, 0.28f, 1.0f};
        glm::vec4 awning{0.55f, 0.18f, 0.16f, 1.0f};
        int shop = 0;             // 0 普通店面 / 1 可进入店铺 / 2 纯砖墙（无店面）
        int roof = 0;             // 0 平顶 / 1 水塔 / 2 防火梯 / 3 屋顶加建
        int seed = 0;
    };

    // —— 构建辅助 ——
    void addBox(const glm::vec3& center, const glm::vec3& size, const glm::vec4& color, bool castShadow = true,
                float specular = 0.20f, float emissive = 0.0f);
    void addBoxYaw(const glm::vec3& center, const glm::vec3& size, float yawDeg, const glm::vec4& color,
                   bool castShadow = true, float specular = 0.20f, float emissive = 0.0f);
    void addBoxRotX(const glm::vec3& center, const glm::vec3& size, float rotXDeg, const glm::vec4& color,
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
    void addBeam(const glm::vec3& a, const glm::vec3& b, float diameter, const glm::vec4& color,
                 bool castShadow = false, float specular = 0.3f, float emissive = 0.0f);
    void addSolidBox(const glm::vec3& center, const glm::vec3& size);
    void addSolidAabb(const glm::vec3& mn, const glm::vec3& mx);

    // —— 街区构件 ——
    void buildGround();
    void buildRoads();
    void buildSidewalks();
    void buildMarkings();
    void buildBuildingRow(float zFront, float zBack, int dir, const BuildingSpec* specs, int count);
    void addBuilding(const BuildingSpec& spec, float zFront, float zBack, int dir);
    void addShopFront(const BuildingSpec& spec, float zFront, int dir, float height);
    void addUpperFloors(const BuildingSpec& spec, float zFront, int dir, float height);
    void addSideWindows(float xFace, int dirX, float za, float zb, float height, const glm::vec4& body);
    void addRoofDetail(const BuildingSpec& spec, float zFront, float zBack, int dir, float height);
    void buildPlaza();
    // V1.10.9：拆掉部分楼体后腾出的空地（停车场 / 口袋公园 / 广场扩建）
    void buildOpenLots();
    void addBoundaryWall(const glm::vec3& center, const glm::vec3& size);
    void addFenceRun(const glm::vec3& center, float length, bool alongX, float height);
    // V1.10.10：地图外圈实体边界（四个路口尽端的地界墙 + 铁门 + 警示板）
    void buildPerimeter();
    void addPerimeterWall(const glm::vec3& center, float length, bool alongX, float height);
    void addGatePanel(const glm::vec3& center, bool alongX);
    void buildStreetFurniture();
    void buildCars();
    void buildSkyline();

    // 沿人行道的路灯 / 红绿灯 / 垃圾箱 / 消防栓 / 行道树
    void addLamp(const glm::vec3& base, const glm::vec3& armDir);
    void addTrafficLight(const glm::vec3& base, int dirX, int dirZ);
    void addTree(const glm::vec3& base, int seed);
    void addBench(const glm::vec3& base, float yawDeg);
    void addBin(const glm::vec3& base, int seed);
    void addCar(const glm::vec3& base, float yawDeg, const glm::vec4& body);

    // V1.10.29：光晕（灯泡 / 招牌 / 灯箱外的一层柔光）
    struct Glow {
        glm::vec3 pos{0.0f};
        float size = 1.0f;
        glm::vec4 color{1.0f, 0.85f, 0.6f, 1.0f};
    };
    std::vector<Glow> mGlows;
    // V1.10.29：黄昏氛围开关（= GameParams::cityAtmosphere）。关掉时光晕 / 亮灯窗 /
    // 加强的自发光全部不生效，用于「同机位前后对比」截图。
    bool mAtmosphere = true;
    void addGlow(const glm::vec3& pos, float size, const glm::vec4& color);

    std::vector<Piece> mPieces;
    std::vector<Aabb> mSolids;
    std::vector<glm::vec3> mSpawns;
    glm::vec3 mPlayerSpawn{0.0f, 0.0f, 15.2f};

    int mBuildingCount = 0;
    int mWindowCount = 0;
    int mEnterableCount = 0;
    int mCrosswalkCount = 0;
    int mLampCount = 0;
    int mCarCount = 0;
    std::vector<glm::vec4> mCarRects;
    int mTreeCount = 0;
    int mBinCount = 0;
    int mLotCount = 0;      // 腾出来的空地块数
    float mOpenArea = 0.0f; // 这些地块的楼体占地面积合计（㎡）

    float mWidth = 48.0f;
    float mDepth = 34.0f;
    float mHeight = 11.5f;
    glm::vec3 mScale{1.0f};
    glm::mat4 mScaleMat{1.0f};
};

} // namespace kese
