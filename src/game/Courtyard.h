#pragma once
#include <glm/glm.hpp>
#include <vector>
#include "core/Params.h"
#include "game/AlchemyLab.h"   // 复用 Aabb
#include "gfx/Scene.h"

namespace kese {

// 第二关 · 阳光庭院（V1.8.1 重做）
// 参考图：暖阳照进的石砌庭院废墟——鹅卵石地面、石墙与石柱、爬满藤蔓苔藓、
// 石柱挂红色旗帜、木桶木箱木门、墙上火把、通向高处的台阶与拱门。
//
// 与 AlchemyLab 的关系：同一套「静态 Piece + 动态特效」管线，同样的对外接口
// （尺寸 / 出生点 / 碰撞盒 / 渲染对象），Room 按关卡主题二选一。
// 全部为程序化几何 + 自发光材质，不依赖贴图 / HDRI（原因见 docs/验收报告.md 素材清单）。
class Courtyard {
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

    // 自检用：静态几何 / 特效规模（画面复杂度下限）
    int pieceCount() const { return static_cast<int>(mPieces.size()); }
    int solidCount() const { return static_cast<int>(mSolids.size()); }
    int torchCount() const { return static_cast<int>(mTorches.size()); }
    int shaftCount() const { return static_cast<int>(mShafts.size()); }
    int poolCount() const { return static_cast<int>(mPools.size()); }

private:
    struct Piece {
        int mesh = 0;   // 0 立方 / 1 圆柱 / 2 球 / 3 圆锥 / 4 环
        glm::mat4 model{1.0f};
        glm::vec4 color{0.5f, 0.5f, 0.5f, 1.0f};
        float specular = 0.2f;
        float emissive = 0.0f;
        bool castShadow = true;
    };
    struct Torch {
        glm::vec3 base{0.0f};      // 火把杯口位置
        glm::vec3 dir{0.0f, 1.0f, 0.0f};
        float phase = 0.0f;
    };
    struct Shaft {
        glm::vec3 apex{0.0f};      // 光束窄端（高处）
        glm::vec3 base{0.0f};      // 光束宽端（地面）
        float diameter = 4.0f;
        glm::vec3 color{1.0f, 0.90f, 0.68f};
        float alpha = 0.05f;
    };
    struct Patch {
        glm::vec3 pos{0.0f};
        float radius = 1.0f;
        glm::vec3 color{1.0f, 0.86f, 0.55f};
        float alpha = 0.10f;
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
    void addSphere(const glm::vec3& center, const glm::vec3& diameterXYZ, const glm::vec4& color,
                   bool castShadow = true, float specular = 0.25f, float emissive = 0.0f);
    void addCone(const glm::vec3& center, float diameter, float height, const glm::vec4& color,
                 bool castShadow = false, float specular = 0.2f, float emissive = 0.0f);
    void addTorus(const glm::vec3& center, float diameter, float flatY, const glm::vec3& rotDeg,
                  const glm::vec4& color, bool castShadow = false, float specular = 0.4f, float emissive = 0.0f);
    void addBeam(const glm::vec3& a, const glm::vec3& b, float diameter, const glm::vec4& color,
                 bool castShadow = false, float specular = 0.3f, float emissive = 0.0f);
    void addSolidBox(const glm::vec3& center, const glm::vec3& size);

    void buildFloor();
    void buildWalls();
    void buildColumns();
    void buildGateway();
    void buildDoor();
    void buildProps();
    void buildVines();
    void buildTorches();

    // —— 每帧动态特效 ——
    void emitTorches(std::vector<RenderObject>& transparent, float time) const;
    void emitShafts(std::vector<RenderObject>& transparent) const;
    void emitSunPools(std::vector<RenderObject>& transparent, float time) const;
    void emitDust(std::vector<RenderObject>& transparent, float time) const;

    std::vector<Piece> mPieces;
    std::vector<Aabb> mSolids;
    std::vector<Torch> mTorches;
    std::vector<Shaft> mShafts;
    std::vector<Patch> mPools;
    std::vector<glm::vec3> mSpawns;
    glm::vec3 mPlayerSpawn{0.0f, 0.0f, 15.2f};

    float mWidth = 48.0f;
    float mDepth = 34.0f;
    float mHeight = 11.5f;
    glm::vec3 mScale{1.0f};
    glm::mat4 mScaleMat{1.0f};
};

} // namespace kese
