#pragma once
#include <glm/glm.hpp>
#include <vector>
#include "core/Params.h"
#include "gfx/Scene.h"

namespace kese {

// 轴对齐包围盒（房间碰撞 / 射线 / 出怪点判定共用）
struct Aabb {
    glm::vec3 min{0.0f};
    glm::vec3 max{0.0f};
};

// 药水实验房：以参考图（暗色砖墙、巨型发光药水瓶、铜罐管线、烛台与拱窗）为蓝本的
// 48 × 34 × 11.5 m 卡通大厅（V0.2 版本的地图，V1.5 融合回玩法原型）。
// 静态结构在 build() 里一次性生成；发光药水、气泡、电弧、旋转法阵、烛火、蒸汽、
// 光柱、漂浮粒子在 buildRenderObjects() 里按时间生成，全部走现有 toon/透明管线
// （不新增渲染 pass、不改着色器）。
//
// 所有几何都按「实验室原生尺寸」编写，输出时整体乘一个缩放矩阵，
// 这样房间宽/深/高参数热重载仍然有效，默认参数（48/34/11.5）下缩放为 1。
class AlchemyLab {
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
    // 对照机位主体：房间里的一块「人物尺度」参照点（3/5/10m 三档机位都对着它）
    glm::vec3 compareSubject() const { return mScaleMat * glm::vec4(glm::vec3(0.0f, 1.1f, -3.2f), 1.0f); }

private:
    struct Piece {
        int mesh = 0;   // 0 立方 / 1 圆柱 / 2 球 / 3 圆锥 / 4 环（渲染时才解析成 GL 网格）
        glm::mat4 model{1.0f};
        glm::vec4 color{0.5f, 0.5f, 0.5f, 1.0f};
        float specular = 0.25f;
        float emissive = 0.0f;
        bool castShadow = true;
    };
    struct Vat {
        glm::vec3 center{0.0f};
        float radius = 1.0f;
        glm::vec3 liquid{1.0f, 0.3f, 0.6f};
        glm::vec3 glass{0.7f, 0.6f, 0.9f};
        float phase = 0.0f;
        bool lightning = false;
        bool swirl = false;
    };
    struct Candle {
        glm::vec3 tip{0.0f};
        float scale = 1.0f;
        float phase = 0.0f;
    };
    struct Pool {
        glm::vec3 pos{0.0f};
        float radius = 1.0f;
        glm::vec3 color{1.0f};
        float alpha = 0.1f;
        bool vertical = false;   // true = 贴后墙的竖向光晕，false = 地面光斑
        float phase = 0.0f;
    };
    struct Shaft {
        glm::vec3 bottom{0.0f};
        glm::vec3 apex{0.0f};
        float bottomDiameter = 4.0f;
        glm::vec3 color{1.0f, 0.7f, 0.4f};
        float alpha = 0.035f;
    };
    struct CauldronFx {
        glm::vec3 center{0.0f};
        float radius = 0.85f;
        float surfaceY = 1.4f;
        glm::vec3 color{0.3f, 0.85f, 0.75f};
    };

    // —— 构建辅助 ——
    void addBox(const glm::vec3& center, const glm::vec3& size, const glm::vec4& color,
                bool castShadow = true, float specular = 0.25f, float emissive = 0.0f);
    void addBoxYaw(const glm::vec3& center, const glm::vec3& size, float yawDeg, const glm::vec4& color,
                   bool castShadow = true, float specular = 0.25f, float emissive = 0.0f);
    void addBoxRotZ(const glm::vec3& center, const glm::vec3& size, float rotZDeg, const glm::vec4& color,
                    bool castShadow = true, float specular = 0.25f, float emissive = 0.0f);
    void addCylinder(const glm::vec3& center, float diameter, float height, const glm::vec4& color,
                     bool castShadow = true, float specular = 0.25f, float emissive = 0.0f);
    void addSphere(const glm::vec3& center, const glm::vec3& diameterXYZ, const glm::vec4& color,
                   bool castShadow = true, float specular = 0.3f, float emissive = 0.0f);
    void addDiscZ(const glm::vec3& center, float diameter, float thickness, const glm::vec4& color,
                  bool castShadow = false, float specular = 0.5f, float emissive = 0.0f);
    void addDiscX(const glm::vec3& center, float diameter, float thickness, const glm::vec4& color,
                  bool castShadow = false, float specular = 0.5f, float emissive = 0.0f);
    void addTorus(const glm::vec3& center, float diameter, float flatY, const glm::vec3& rotDeg,
                  const glm::vec4& color, bool castShadow = false, float specular = 0.6f,
                  float emissive = 0.0f);
    void addPipe(const glm::vec3& a, const glm::vec3& b, float diameter, const glm::vec4& color,
                 bool castShadow = false, float specular = 0.65f, float emissive = 0.0f);
    void addPipePath(const std::vector<glm::vec3>& pts, float diameter, const glm::vec4& color,
                     bool castShadow = false, float specular = 0.65f, float emissive = 0.0f);
    void addHose(const std::vector<glm::vec3>& ctrl, float diameter, const glm::vec4& color, float specular);
    void addBottle(const glm::vec3& base, float height, float width, const glm::vec3& glow, float emissive);
    void addRoundFlask(const glm::vec3& base, float radius, const glm::vec3& glow, float emissive);
    void addCandle(const glm::vec3& base, float height, float scale);
    void addCrate(const glm::vec3& center, const glm::vec3& size, float yawDeg);
    void addBarrel(const glm::vec3& base, float diameter, float height);
    void addSolidBox(const glm::vec3& center, const glm::vec3& size);
    void addPool(const glm::vec3& pos, float radius, const glm::vec3& color, float alpha, bool vertical);
    void addVat(const glm::vec3& center, float radius, const glm::vec3& liquid, const glm::vec3& glass,
                bool lightning, bool swirl);

    void buildShell(const GameParams& params);
    void buildWalls();
    void buildSideAlcoves();
    void buildApparatus();
    void buildFurniture();
    void buildCeiling();

    // —— 每帧动态特效 ——
    void emitVats(std::vector<RenderObject>& opaque, std::vector<RenderObject>& transparent, float time,
                  const glm::vec3& cameraPos) const;
    void emitCandles(std::vector<RenderObject>& opaque, std::vector<RenderObject>& transparent, float time) const;
    void emitPools(std::vector<RenderObject>& transparent, float time) const;
    void emitShafts(std::vector<RenderObject>& transparent) const;
    void emitRune(std::vector<RenderObject>& transparent, float time) const;
    void emitParticles(std::vector<RenderObject>& transparent, float time) const;
    void emitCauldrons(std::vector<RenderObject>& opaque, std::vector<RenderObject>& transparent, float time) const;

    std::vector<Piece> mPieces;
    std::vector<Aabb> mSolids;
    std::vector<Vat> mVats;
    std::vector<Candle> mCandles;
    std::vector<Pool> mPools;
    std::vector<Shaft> mShafts;
    std::vector<CauldronFx> mCauldrons;
    std::vector<glm::vec3> mSpawns;
    glm::vec3 mPlayerSpawn{0.0f, 0.0f, 15.2f};

    float mWidth = 48.0f;
    float mDepth = 34.0f;
    float mHeight = 11.5f;
    glm::vec3 mScale{1.0f};      // 输出缩放（房间尺寸参数 / 实验室原生尺寸）
    glm::mat4 mScaleMat{1.0f};
};

} // namespace kese
