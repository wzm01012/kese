#pragma once
#include <memory>
#include <string>
#include <vector>
#include <glm/glm.hpp>
#include "game/Run.h"
#include "gfx/Mesh.h"
#include "gfx/ModelLoader.h"
#include "gfx/Texture.h"

namespace kese {

// 8 把武器的资产映射：模型 / 图标 / 本地偏航（让枪口朝 +Z）/ 手持显示长度 / 平色
struct WeaponAssetDef {
    const char* key;        // 资产名（日志与自检用）
    const char* model;      // assets/weapons/<model>
    const char* icon;       // assets/icons/weapons/<icon>
    float yawDeg;           // 模型本地偏航：CC0 包里枪口朝 -Z，转 180° 后朝 +Z
    float displayLength;    // 第一人称手持时模型长度（米）
    glm::vec3 tint;         // 无贴图时的平色
};

const WeaponAssetDef& weaponAssetDef(int weaponId);
int weaponAssetCount();

// V1.10.13：敌人模型（第三方 CC0 低模，见 docs/ASSETS.md）。索引顺序与 EnemyType 一致。
// V1.10.14 起同时加载贴图：OGA 包是 3–6×1 调色板，V1.10.16 的突袭体是一张全彩图集。
struct EnemyAssetDef {
    const char* key = "";       // 资产名（日志 / 自检）
    const char* model = "";     // assets/enemies/<model>
    const char* palette = "";   // assets/enemies/<palette>（贴图：调色板或全彩图集）
    float height = 1.0f;        // 目标身高（米，Enemy::scale = 1 时）
    float yawDeg = 0.0f;        // 模型本地面朝修正（源模型朝向 +Z / -Z 不一）
};

const EnemyAssetDef& enemyAssetDef(int typeIndex);
int enemyAssetCount();

// V1.10.22：精英「守卫者」按关卡分模型——第一/二关用 Mech（机械守卫），第三/四关用 Giant（巨人）。
// 两者都走同一条 OBJ + 32×32 图集管线，身高档位都是 4.60 m（def.height × 体型 2.0）。
// 资产槽：0–5 = 六类本体，6 = 精英 Mech 变体，7–10 = 四关首领，11–14 = 第一关四类小怪。
int enemyArtIndex(int typeIndex, LevelTheme theme);
const EnemyAssetDef& enemyAssetDefFor(int typeIndex, LevelTheme theme);
int enemyArtCount();

// 资产库：CPU 解析（OBJ / PNG）与 GL 上传分离。
// 自检环境没有 GL 上下文，只调 load()；游戏启动时再调 uploadGpu()。
class AssetLibrary {
public:
    bool load(const std::string& assetRoot);
    void uploadGpu();
    void shutdown();

    bool gpuReady() const { return mGpuReady; }
    const std::string& assetRoot() const { return mRoot; }
    const std::string& lastError() const { return mError; }

    const ModelData* weaponModel(int weaponId) const;
    const Mesh* weaponMesh(int weaponId) const;
    int weaponModelCount() const { return mModelCount; }
    int weaponMeshCount() const;

    // V1.10.13：敌人模型（6 类，第三方 CC0）
    const ModelData* enemyModel(int typeIndex) const;
    const Mesh* enemyMesh(int typeIndex) const;
    const Texture* enemyTexture(int typeIndex) const;
    int enemyModelCount() const { return mEnemyModelCount; }
    int weaponIconCount() const { return mWeaponIconCount; }
    const ImageData* weaponIconImage(int weaponId) const;
    const Texture* weaponIcon(int weaponId) const;

    int itemIconCount() const { return mItemIconCount; }
    const ImageData* itemIconImage(int index) const;
    const Texture* itemIcon(int index) const;

    // V1.10.0：属性 / 身体部位图标（顺序与 StatIcons.h 的 StatIconId 一致）
    int statIconsLoaded() const { return mStatIconCount; }
    const ImageData* statIconImage(int index) const;
    const Texture* statIcon(int index) const;

    // V1.10.39：8 把武器共用的 PBR 图集（albedo/normal/spec/emissive）
    bool weaponAtlasReady() const { return mWeaponAtlasReady; }
    const Texture* weaponAtlasAlbedo() const;
    const Texture* weaponAtlasNormal() const;
    const Texture* weaponAtlasSpec() const;
    const Texture* weaponAtlasEmissive() const;
    const ImageData* weaponAtlasImage(int index) const;   // 0–3，自检读取尺寸/像素用

    int totalTriangles() const;
    int missingCount() const { return mMissing; }

private:
    std::string mRoot;
    std::string mError;
    bool mGpuReady = false;
    bool mLoaded = false;
    int mModelCount = 0;
    int mEnemyModelCount = 0;
    int mWeaponIconCount = 0;
    int mItemIconCount = 0;
    int mStatIconCount = 0;
    int mMissing = 0;

    std::vector<ModelData> mModels;
    std::vector<std::unique_ptr<Mesh>> mMeshes;
    std::vector<ModelData> mEnemyModels;
    std::vector<std::unique_ptr<Mesh>> mEnemyMeshes;
    std::vector<ImageData> mEnemyPalettes;
    std::vector<std::unique_ptr<Texture>> mEnemyTextures;
    std::vector<ImageData> mWeaponIcons;
    std::vector<std::unique_ptr<Texture>> mWeaponTextures;
    std::vector<ImageData> mItemIcons;
    std::vector<std::unique_ptr<Texture>> mItemTextures;
    std::vector<ImageData> mStatIcons;
    std::vector<std::unique_ptr<Texture>> mStatTextures;
    // V1.10.39：武器共享图集（4 张 1024²，索引 0=albedo 1=normal 2=spec 3=emissive）
    bool mWeaponAtlasReady = false;
    std::vector<ImageData> mWeaponAtlasImages;
    std::vector<std::unique_ptr<Texture>> mWeaponAtlasTextures;
};

} // namespace kese
