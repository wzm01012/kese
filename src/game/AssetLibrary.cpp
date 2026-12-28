#include "game/AssetLibrary.h"

#include "core/Log.h"
#include "game/Run.h"
#include "game/StatIcons.h"
#include "game/Weapon.h"

#include <algorithm>
#include <string>

namespace kese {
namespace {

// V1.10.39：8 把武器全部换成仓库自制的高模 + PBR 贴图（CC0 / 公共领域）。
// 造型由 tools/gen_weapon_models.py 程序化生成（每把 840–2016 三角形，合计 11946 面），
// 贴图是 tools/gen_weapon_textures.py 生成的 1024² 共享图集（albedo/normal/spec/emissive）。
// 只换资产：握持 / 悬浮摆位、枪口挂点、弹道与命中逻辑一行未改——枪口仍朝本地 -Z（yawDeg = 180），
// 无人机沿用 yaw 0、镜头朝 +Z。平色 tint 改为白色：贴图已承载颜色，乘法不再是“调色”。
const WeaponAssetDef kWeaponAssets[kWeaponCount] = {
    // id, 模型, 图标, 本地偏航, 手持长度, 平色（贴图路径下作为乘法基色，保持白色）
    {"rifle", "rifle_hd.obj", "rifle.png", 180.0f, 0.58f, {1.0f, 1.0f, 1.0f}},
    {"pistol", "pistol_hd.obj", "pistol.png", 180.0f, 0.30f, {1.0f, 1.0f, 1.0f}},
    {"shotgun", "shotgun_hd.obj", "shotgun.png", 180.0f, 0.56f, {1.0f, 1.0f, 1.0f}},
    {"laser", "laser_hd.obj", "laser.png", 180.0f, 0.70f, {1.0f, 1.0f, 1.0f}},
    {"blade", "blade_hd.obj", "blade.png", 180.0f, 0.34f, {1.0f, 1.0f, 1.0f}},
    {"tesla", "tesla_hd.obj", "tesla.png", 180.0f, 0.54f, {1.0f, 1.0f, 1.0f}},
    {"grenade", "grenade_hd.obj", "grenade.png", 180.0f, 0.52f, {1.0f, 1.0f, 1.0f}},
    {"drone", "drone_hd.obj", "drone.png", 0.0f, 0.40f, {1.0f, 1.0f, 1.0f}},
};

bool inWeaponRange(int weaponId) { return weaponId >= 0 && weaponId < kWeaponCount; }

// V1.10.13：敌人模型（第三方 CC0，来源与许可见 docs/ASSETS.md）
// 选取原则：按定位挑剪影——近战壮硕、远程长袍瘦高、自爆圆胖、盾卫带圆盾、
// 精英宽肩、首领最巨型；四关只换配色，模型本身共用。
// V1.10.16：突袭体换成网上下载、自带贴图的 Quaternius 僵尸（CC0，GLB 由 tools/import_glb.py 转 OBJ），
// 贴图是全彩图集（512×512），其余五类仍是 OGA 包的 3–6×1 调色板贴图。
// V1.10.19：精英「守卫者」换成同系列的 Quaternius 巨人（Poly Pizza，CC0，原生 32×32 图集，GLB 由 tools/import_glb.py 转 OBJ）。
// V1.10.22：精英按关卡分模型——第一/二关 Mech、第三/四关 Giant（V1.10.23 起被下面这套替换）。
// V1.10.23：按玩家从第二轮候选对比表的选定——第一/二关 Mimic 宝箱怪（1024² 图集），
// 第三/四关 Big arm 巨臂（CC-BY 3.0，512² 图集，署名见 assets/enemies/elite_LICENSE.txt 与游戏内致谢）。
// 两只都归一化身高 1.0，档位 2.30 × 体型 2.0 = 4.60 m，走完全相同的导入与缩放路径。
const EnemyAssetDef kEnemyAssets[6] = {
    {"grunt", "grunt.obj", "grunt_texture.png", 2.05f, 180.0f},     // 突袭体（近战，大头僵尸）
    {"shooter", "shooter.obj", "shooter_palette.png", 2.80f, 180.0f}, // 狙击体（远程）
    {"bomber", "bomber.obj", "bomber_palette.png", 1.65f, 180.0f},   // 自爆体
    {"shield", "shield.obj", "shield_palette.png", 2.03f, 180.0f},   // 盾卫
    {"elite", "elite.obj", "elite_texture.png", 2.30f, 180.0f},     // 守卫者（精英，第三/四关 = Quaternius Big arm）
    {"boss", "boss.obj", "boss_palette.png", 2.16f, 180.0f},       // 熔炉之核（首领）
};

// 精英的第二套本体：第一/二关的 Mimic 宝箱怪（V1.10.23 替换掉 V1.10.22 的 Mech）。
// 身高档位与巨臂一致（2.30 × 2.0 = 4.60 m），保证两套精英体量接近，只有剪影不同。
// 原 Mech 的 OBJ / 图集继续保留，供第一关首领（boss_mech）复用，不重复入库。
const EnemyAssetDef kEliteMechAsset = {"elite_mimic", "elite_mimic.obj", "elite_mimic_texture.png", 2.30f, 180.0f};

// V1.10.23：首领「熔炉之核」也按关卡分本体（玩家指定）。四只都归一化到身高 1.0，
// 档位 2.16 × 体型 4.0 = 8.64 m（与原首领一致），只有剪影不同，避免第四关明显更大。
// 第一关的机械守卫与精英共用同一份 OBJ / 图集（不重复入库），只是档位不同。
// 第四关的巨骨战锤是唯一一张 1024² 全彩图集。V1.10.36：原来按「本地正面 -Z」给了 yawDeg = 0，
// 结果它出场/行动时背对玩家（玩家报障）；实测四只的本地正面都是 +Z，统一 180° 后四关首领朝向一致。
const EnemyAssetDef kBossAssets[4] = {
    {"boss_mech", "elite_mech.obj", "elite_mech_texture.png", 2.16f, 180.0f},        // 第一关：机械守卫
    {"boss_yeti", "boss_yeti.obj", "boss_yeti_texture.png", 2.16f, 180.0f},          // 第二关：雪怪
    {"boss_skeleton", "boss_skeleton.obj", "boss_skeleton_texture.png", 2.16f, 180.0f}, // 第三关：重甲骷髅
    {"boss_axe", "boss_axe.obj", "boss_axe_texture.png", 2.16f, 180.0f},             // 第四关：巨骨战锤（V1.10.36 修正朝向）
};

// 第一关四类小怪独立外观：按玩家四张参考图制作的原创程序化低模，其他三关继续用原资产。
// 保持原类型身高档位和本地正面 +Z → yaw 180°，命中胶囊 / 朝向 / 死亡特效均沿用现有逻辑。
const EnemyAssetDef kCityEnemyAssets[4] = {
    {"city_grunt", "city_grunt.obj", "city_grunt_palette.png", 2.05f, 180.0f},
    {"city_shooter", "city_shooter.obj", "city_shooter_palette.png", 2.80f, 180.0f},
    {"city_bomber", "city_bomber.obj", "city_bomber_palette.png", 1.65f, 180.0f},
    {"city_shield", "city_shield.obj", "city_shield_palette.png", 2.03f, 180.0f},
};

// 第三关四类小怪独立外观：砂岩双角沙兽 / 沙涡魔躯 / 琥珀自爆沙兽 / 金紫遮蔽者。
// 仅替换 Courtyard 的普通怪模型；原身高、朝向、命中胶囊、AI 与其他关卡资产保持不变。
const EnemyAssetDef kCourtyardEnemyAssets[4] = {
    {"court_grunt", "court_grunt.obj", "court_grunt_palette.png", 2.05f, 180.0f},
    {"court_shooter", "court_shooter.obj", "court_shooter_palette.png", 2.80f, 180.0f},
    {"court_bomber", "court_bomber.obj", "court_bomber_palette.png", 1.65f, 180.0f},
    {"court_shield", "court_shield.obj", "court_shield_palette.png", 2.03f, 180.0f},
};

// 第四关四类小怪独立外观：苔骨掠行者 / 雾沼织魂者 / 荧光自爆骷髅 / 腐沼根碑卫。
// 仅替换 Marsh 的普通怪模型；精英、Boss、AI、碰撞和其余关卡均沿用原配置。
const EnemyAssetDef kMarshEnemyAssets[4] = {
    {"marsh_grunt", "marsh_grunt.obj", "marsh_grunt_palette.png", 2.05f, 180.0f},
    {"marsh_shooter", "marsh_shooter.obj", "marsh_shooter_palette.png", 2.80f, 180.0f},
    {"marsh_bomber", "marsh_bomber.obj", "marsh_bomber_palette.png", 1.65f, 180.0f},
    {"marsh_shield", "marsh_shield.obj", "marsh_shield_palette.png", 2.03f, 180.0f},
};

bool inEnemyRange(int typeIndex) { return typeIndex >= 0 && typeIndex < 6; }

// 资产槽 0–22：0–5 六类本体，6 精英 Mech 变体，7–10 首领四关变体，
// 11–14 第一关小怪变体，15–18 第三关小怪变体，19–22 第四关小怪变体
bool inEnemyArtRange(int index) { return index >= 0 && index < 23; }

bool mechTheme(LevelTheme theme) { return theme == LevelTheme::City || theme == LevelTheme::Lab; }

int bossThemeSlot(LevelTheme theme) {
    switch (theme) {
        case LevelTheme::City:      return 0;
        case LevelTheme::Lab:       return 1;
        case LevelTheme::Courtyard: return 2;
        case LevelTheme::Marsh:     return 3;
        default: break;
    }
    return 0;
}

} // namespace

const EnemyAssetDef& enemyAssetDef(int typeIndex) {
    if (!inEnemyRange(typeIndex)) return kEnemyAssets[0];
    return kEnemyAssets[typeIndex];
}

int enemyAssetCount() { return 6; }

int enemyArtCount() { return 23; }

int enemyArtIndex(int typeIndex, LevelTheme theme) {
    if (!inEnemyRange(typeIndex)) return 0;
    if (theme == LevelTheme::City && typeIndex <= static_cast<int>(EnemyType::Shield)) return 11 + typeIndex;
    if (theme == LevelTheme::Courtyard && typeIndex <= static_cast<int>(EnemyType::Shield)) return 15 + typeIndex;
    if (theme == LevelTheme::Marsh && typeIndex <= static_cast<int>(EnemyType::Shield)) return 19 + typeIndex;
    if (typeIndex == static_cast<int>(EnemyType::Elite) && mechTheme(theme)) return 6;
    if (typeIndex == static_cast<int>(EnemyType::Boss)) return 7 + bossThemeSlot(theme);
    return typeIndex;
}

const EnemyAssetDef& enemyAssetDefFor(int typeIndex, LevelTheme theme) {
    const int art = enemyArtIndex(typeIndex, theme);
    if (art >= 19) return kMarshEnemyAssets[art - 19];
    if (art >= 15) return kCourtyardEnemyAssets[art - 15];
    if (art >= 11) return kCityEnemyAssets[art - 11];
    if (art == 6) return kEliteMechAsset;
    if (art >= 7) return kBossAssets[art - 7];
    return enemyAssetDef(art);
}

const WeaponAssetDef& weaponAssetDef(int weaponId) {
    if (!inWeaponRange(weaponId)) return kWeaponAssets[0];
    return kWeaponAssets[weaponId];
}

int weaponAssetCount() { return kWeaponCount; }

bool AssetLibrary::load(const std::string& assetRoot) {
    mRoot = assetRoot;
    mError.clear();
    mMissing = 0;
    mModelCount = 0;
    mWeaponIconCount = 0;
    mItemIconCount = 0;
    mStatIconCount = 0;
    mLoaded = false;
    mGpuReady = false;
    mModels.assign(kWeaponCount, ModelData{});
    mWeaponIcons.assign(kWeaponCount, ImageData{});
    mModels.clear();
    mModels.resize(kWeaponCount);
    mEnemyModels.assign(23, ModelData{});
    mEnemyPalettes.assign(23, ImageData{});
    mEnemyModelCount = 0;

    // —— 8 把武器模型 ——
    for (int i = 0; i < kWeaponCount; ++i) {
        const WeaponAssetDef& def = weaponAssetDef(i);
        const std::string path = assetRoot + "/assets/weapons/" + def.model;
        std::string err;
        ModelData model;
        if (!loadObjModel(path, model, &err)) {
            ++mMissing;
            logWarn("武器模型缺失：%s（%s），该武器回退到程序化模型", def.model, err.c_str());
            continue;
        }
        normalizeModel(model);
        model.name = def.model;
        mModels[static_cast<size_t>(i)] = std::move(model);
        ++mModelCount;
    }

    // —— 6 类敌人模型（V1.10.13，第三方 CC0；V1.10.14 起连贴图一起加载）——
    // V1.10.22：第 7 槽是精英的第二套本体（第一/二关 Mech），与六类走同一条加载路径
    // V1.10.23：7–10 槽是首领四关变体；11–14 槽是第一关四类小怪独立外观
    // 15–18 槽是第三关四类小怪独立外观；19–22 槽是第四关四类小怪独立外观。
    for (int i = 0; i < enemyArtCount(); ++i) {
        const EnemyAssetDef& art = (i < 6) ? enemyAssetDef(i)
                                   : (i == 6) ? kEliteMechAsset
                                   : (i < 11) ? kBossAssets[i - 7]
                                   : (i < 15) ? kCityEnemyAssets[i - 11]
                                   : (i < 19) ? kCourtyardEnemyAssets[i - 15]
                                              : kMarshEnemyAssets[i - 19];
        const std::string path = assetRoot + "/assets/enemies/" + art.model;
        std::string err;
        ModelData model;
        if (!loadObjModel(path, model, &err)) {
            ++mMissing;
            logWarn("敌人模型缺失：%s（%s），该类型回退到引擎内拼装模型", art.model, err.c_str());
            continue;
        }
        // 不做 normalizeModel：敌人按「身高」缩放，保留缩放前的包围盒比例
        model.name = art.model;
        mEnemyModels[static_cast<size_t>(i)] = std::move(model);
        ++mEnemyModelCount;

        // V1.10.14：敌人贴图（OGA 包是 3–6×1 调色板，突袭体是 512×512 全彩图集）
        std::string perr;
        ImageData pal;
        if (loadImageFile(assetRoot + "/assets/enemies/" + art.palette, pal, &perr)) {
            mEnemyPalettes[static_cast<size_t>(i)] = std::move(pal);
        } else {
            ++mMissing;
            logWarn("敌人贴图缺失：%s（%s），该类型继续用平色", art.palette, perr.c_str());
        }
    }

    // —— 8 个武器图标 ——
    for (int i = 0; i < kWeaponCount; ++i) {
        const WeaponAssetDef& def = weaponAssetDef(i);
        const std::string path = assetRoot + "/assets/icons/weapons/" + def.icon;
        std::string err;
        ImageData img;
        if (!loadImageFile(path, img, &err)) {
            ++mMissing;
            logWarn("武器图标缺失：%s（%s）", def.icon, err.c_str());
            continue;
        }
        mWeaponIcons[static_cast<size_t>(i)] = std::move(img);
        ++mWeaponIconCount;
    }

    // —— 道具图标（顺序与 passiveItems() 一致）——
    const auto& items = passiveItems();
    // —— V1.10.39：8 把武器共享的 PBR 图集（albedo / normal / spec / emissive）——
    mWeaponAtlasImages.assign(4, ImageData{});
    {
        static const char* kAtlas[4] = {"weapons_atlas_albedo.png", "weapons_atlas_normal.png",
                                        "weapons_atlas_spec.png", "weapons_atlas_emissive.png"};
        int loadedAtlas = 0;
        for (int i = 0; i < 4; ++i) {
            std::string err;
            ImageData img;
            if (loadImageFile(assetRoot + "/assets/weapons/" + kAtlas[i], img, &err)) {
                mWeaponAtlasImages[static_cast<size_t>(i)] = std::move(img);
                ++loadedAtlas;
            } else {
                ++mMissing;
                logWarn("武器图集缺失：%s（%s）", kAtlas[i], err.c_str());
            }
        }
        mWeaponAtlasReady = loadedAtlas == 4;
        if (mWeaponAtlasReady) {
            logInfo("武器图集：4/4 张 %dx%d（albedo/normal/spec/emissive）",
                    mWeaponAtlasImages[0].width, mWeaponAtlasImages[0].height);
        }
    }

    mItemIcons.assign(items.size(), ImageData{});
    for (size_t i = 0; i < items.size(); ++i) {
        const std::string path = assetRoot + "/assets/icons/items/" + items[i].id + ".png";
        std::string err;
        ImageData img;
        if (!loadImageFile(path, img, &err)) {
            ++mMissing;
            continue;
        }
        mItemIcons[i] = std::move(img);
        ++mItemIconCount;
    }

    // —— V1.10.0：属性 / 身体部位图标（升级卡与属性面板共用）——
    mStatIcons.assign(static_cast<size_t>(kese::statIconCount()), ImageData{});
    for (int i = 0; i < kese::statIconCount(); ++i) {
        const std::string path =
            assetRoot + "/assets/icons/stats/" + statIconDef(static_cast<StatIconId>(i)).key + ".png";
        std::string err;
        ImageData img;
        if (!loadImageFile(path, img, &err)) {
            ++mMissing;
            logWarn("属性图标缺失：%s（%s）", statIconDef(static_cast<StatIconId>(i)).key, err.c_str());
            continue;
        }
        mStatIcons[static_cast<size_t>(i)] = std::move(img);
        ++mStatIconCount;
    }

    mLoaded = true;
    logInfo("资产库：模型 %d/%d，武器图标 %d/%d，道具图标 %zu/%zu，属性图标 %d/%d（缺失 %d）", mModelCount,
            kWeaponCount, mWeaponIconCount, kWeaponCount, static_cast<size_t>(mItemIconCount), items.size(),
            mStatIconCount, kese::statIconCount(), mMissing);
    if (mMissing > 0) {
        logWarn("资产缺失 %d 项：缺失模型/图标的武器会回退（模型回退程序化几何，图标回退文字标记）",
                mMissing);
    }
    return mModelCount > 0 || mWeaponIconCount > 0 || mItemIconCount > 0;
}

void AssetLibrary::uploadGpu() {
    if (!mLoaded) return;
    mMeshes.clear();
    mMeshes.resize(kWeaponCount);
    mWeaponTextures.clear();
    mWeaponTextures.resize(kWeaponCount);
    for (int i = 0; i < kWeaponCount; ++i) {
        ModelData& model = mModels[static_cast<size_t>(i)];
        if (!model.valid()) continue;
        auto mesh = std::make_unique<Mesh>();
        std::vector<Vertex> vertices;
        vertices.reserve(model.meshes[0].vertices.size());
        for (const ModelVertex& mv : model.meshes[0].vertices) {
            Vertex v;
            v.pos = mv.pos;
            v.normal = mv.normal;
            v.uv = mv.uv;
            vertices.push_back(v);
        }
        mesh->upload(vertices, model.meshes[0].indices);
        if (mesh->valid()) {
            mMeshes[static_cast<size_t>(i)] = std::move(mesh);
        }
    }

    for (int i = 0; i < kWeaponCount; ++i) {
        const ImageData& img = mWeaponIcons[static_cast<size_t>(i)];
        if (!img.valid()) continue;
        auto tex = std::make_unique<Texture>();
        if (tex->createFromImage(img)) mWeaponTextures[static_cast<size_t>(i)] = std::move(tex);
    }

    // V1.10.13：敌人模型上传（与武器同一条 OBJ → Mesh 路径，只取第一个子网格）
    mEnemyMeshes.clear();
    mEnemyMeshes.resize(static_cast<size_t>(enemyArtCount()));
    for (int i = 0; i < enemyArtCount(); ++i) {
        ModelData& model = mEnemyModels[static_cast<size_t>(i)];
        if (!model.valid()) continue;
        auto mesh = std::make_unique<Mesh>();
        std::vector<Vertex> vertices;
        vertices.reserve(model.meshes[0].vertices.size());
        for (const ModelVertex& mv : model.meshes[0].vertices) {
            Vertex v;
            v.pos = mv.pos;
            v.normal = mv.normal;
            v.uv = mv.uv;
            vertices.push_back(v);
        }
        mesh->upload(vertices, model.meshes[0].indices);
        if (mesh->valid()) mEnemyMeshes[static_cast<size_t>(i)] = std::move(mesh);
    }

    // V1.10.14：敌人贴图上传。调色板（≤64 px）必须最近邻，否则相邻色块会糊；
    // V1.10.16 的 512×512 全彩图集用线性过滤，近景才看得清脸部细节。
    mEnemyTextures.clear();
    mEnemyTextures.resize(static_cast<size_t>(enemyArtCount()));
    for (int i = 0; i < enemyArtCount(); ++i) {
        const ImageData& pal = mEnemyPalettes[static_cast<size_t>(i)];
        if (!pal.valid()) continue;
        const bool nearest = std::max(pal.width, pal.height) <= 64;
        auto tex = std::make_unique<Texture>();
        if (tex->createFromImage(pal, nearest)) mEnemyTextures[static_cast<size_t>(i)] = std::move(tex);
    }

    // V1.10.39：武器图集上传（1024²，带 mipmap；缩小采样不闪）
    mWeaponAtlasTextures.clear();
    mWeaponAtlasTextures.resize(4);
    for (int i = 0; i < 4; ++i) {
        const ImageData& img = mWeaponAtlasImages[static_cast<size_t>(i)];
        if (!img.valid()) continue;
        auto tex = std::make_unique<Texture>();
        if (tex->createFromImage(img, false, true)) mWeaponAtlasTextures[static_cast<size_t>(i)] = std::move(tex);
    }

    mItemTextures.clear();
    mItemTextures.resize(mItemIcons.size());
    for (size_t i = 0; i < mItemIcons.size(); ++i) {
        if (!mItemIcons[i].valid()) continue;
        auto tex = std::make_unique<Texture>();
        if (tex->createFromImage(mItemIcons[i])) mItemTextures[i] = std::move(tex);
    }

    mStatTextures.clear();
    mStatTextures.resize(mStatIcons.size());
    for (size_t i = 0; i < mStatIcons.size(); ++i) {
        if (!mStatIcons[i].valid()) continue;
        auto tex = std::make_unique<Texture>();
        if (tex->createFromImage(mStatIcons[i])) mStatTextures[i] = std::move(tex);
    }

    // 图集 CPU 副本上传后即可释放（运行时只需要 GL 贴图；--verify 走 load() 不经过这里）
    mWeaponAtlasImages.clear();
    mWeaponAtlasImages.shrink_to_fit();
    mGpuReady = true;
    logInfo("资产库：GPU 上传完成（模型 %d，敌人模型 %d，敌人贴图 %d，武器图标 %d，道具图标 %d，属性图标 %d）", weaponMeshCount(),
            mEnemyModelCount, static_cast<int>(mEnemyTextures.size()), static_cast<int>(mWeaponTextures.size()), static_cast<int>(mItemTextures.size()),
            static_cast<int>(mStatTextures.size()));
}

void AssetLibrary::shutdown() {
    for (auto& mesh : mMeshes) {
        if (mesh) mesh->destroy();
    }
    mMeshes.clear();
    for (auto& mesh : mEnemyMeshes) {
        if (mesh) mesh->destroy();
    }
    mEnemyMeshes.clear();
    for (auto& tex : mWeaponTextures) {
        if (tex) tex->destroy();
    }
    mWeaponTextures.clear();
    for (auto& tex : mItemTextures) {
        if (tex) tex->destroy();
    }
    mItemTextures.clear();
    for (auto& tex : mStatTextures) {
        if (tex) tex->destroy();
    }
    mStatTextures.clear();
    for (auto& tex : mEnemyTextures) {
        if (tex) tex->destroy();
    }
    mEnemyTextures.clear();
    for (auto& tex : mWeaponAtlasTextures) {
        if (tex) tex->destroy();
    }
    mWeaponAtlasTextures.clear();
    mWeaponAtlasReady = false;
    mGpuReady = false;
}

const ModelData* AssetLibrary::weaponModel(int weaponId) const {
    if (!inWeaponRange(weaponId)) return nullptr;
    const ModelData& m = mModels[static_cast<size_t>(weaponId)];
    return m.valid() ? &m : nullptr;
}

const Mesh* AssetLibrary::weaponMesh(int weaponId) const {
    if (!inWeaponRange(weaponId)) return nullptr;
    if (!mGpuReady || mMeshes.empty()) return nullptr;
    const auto& mesh = mMeshes[static_cast<size_t>(weaponId)];
    return (mesh && mesh->valid()) ? mesh.get() : nullptr;
}

const ModelData* AssetLibrary::enemyModel(int typeIndex) const {
    if (!inEnemyArtRange(typeIndex)) return nullptr;
    const ModelData& m = mEnemyModels[static_cast<size_t>(typeIndex)];
    return m.valid() ? &m : nullptr;
}

const Mesh* AssetLibrary::enemyMesh(int typeIndex) const {
    if (!inEnemyArtRange(typeIndex)) return nullptr;
    if (!mGpuReady || mEnemyMeshes.empty()) return nullptr;
    const auto& mesh = mEnemyMeshes[static_cast<size_t>(typeIndex)];
    return (mesh && mesh->valid()) ? mesh.get() : nullptr;
}

const Texture* AssetLibrary::enemyTexture(int typeIndex) const {
    if (!inEnemyArtRange(typeIndex)) return nullptr;
    if (!mGpuReady || mEnemyTextures.empty()) return nullptr;
    const auto& tex = mEnemyTextures[static_cast<size_t>(typeIndex)];
    return (tex && tex->valid()) ? tex.get() : nullptr;
}

int AssetLibrary::weaponMeshCount() const {
    int n = 0;
    for (const auto& mesh : mMeshes) {
        if (mesh && mesh->valid()) ++n;
    }
    return n;
}

const ImageData* AssetLibrary::weaponIconImage(int weaponId) const {
    if (!inWeaponRange(weaponId)) return nullptr;
    const ImageData& img = mWeaponIcons[static_cast<size_t>(weaponId)];
    return img.valid() ? &img : nullptr;
}

const Texture* AssetLibrary::weaponIcon(int weaponId) const {
    if (!inWeaponRange(weaponId)) return nullptr;
    if (!mGpuReady || mWeaponTextures.empty()) return nullptr;
    const auto& tex = mWeaponTextures[static_cast<size_t>(weaponId)];
    return (tex && tex->valid()) ? tex.get() : nullptr;
}

const ImageData* AssetLibrary::itemIconImage(int index) const {
    if (index < 0 || index >= static_cast<int>(mItemIcons.size())) return nullptr;
    const ImageData& img = mItemIcons[static_cast<size_t>(index)];
    return img.valid() ? &img : nullptr;
}

const Texture* AssetLibrary::itemIcon(int index) const {
    if (index < 0 || index >= static_cast<int>(mItemTextures.size())) return nullptr;
    if (!mGpuReady) return nullptr;
    const auto& tex = mItemTextures[static_cast<size_t>(index)];
    return (tex && tex->valid()) ? tex.get() : nullptr;
}

const ImageData* AssetLibrary::statIconImage(int index) const {
    if (index < 0 || index >= static_cast<int>(mStatIcons.size())) return nullptr;
    const ImageData& img = mStatIcons[static_cast<size_t>(index)];
    return img.valid() ? &img : nullptr;
}

const Texture* AssetLibrary::statIcon(int index) const {
    if (index < 0 || index >= static_cast<int>(mStatTextures.size())) return nullptr;
    if (!mGpuReady) return nullptr;
    const auto& tex = mStatTextures[static_cast<size_t>(index)];
    return (tex && tex->valid()) ? tex.get() : nullptr;
}

const ImageData* AssetLibrary::weaponAtlasImage(int index) const {
    if (index < 0 || index >= static_cast<int>(mWeaponAtlasImages.size())) return nullptr;
    const ImageData& img = mWeaponAtlasImages[static_cast<size_t>(index)];
    return img.valid() ? &img : nullptr;
}

const Texture* AssetLibrary::weaponAtlasAlbedo() const {
    return mWeaponAtlasReady && mWeaponAtlasTextures.size() == 4 ? mWeaponAtlasTextures[0].get() : nullptr;
}

const Texture* AssetLibrary::weaponAtlasNormal() const {
    return mWeaponAtlasReady && mWeaponAtlasTextures.size() == 4 ? mWeaponAtlasTextures[1].get() : nullptr;
}

const Texture* AssetLibrary::weaponAtlasSpec() const {
    return mWeaponAtlasReady && mWeaponAtlasTextures.size() == 4 ? mWeaponAtlasTextures[2].get() : nullptr;
}

const Texture* AssetLibrary::weaponAtlasEmissive() const {
    return mWeaponAtlasReady && mWeaponAtlasTextures.size() == 4 ? mWeaponAtlasTextures[3].get() : nullptr;
}

int AssetLibrary::totalTriangles() const {
    int n = 0;
    for (const ModelData& m : mModels) n += m.triangleCount;
    for (const ModelData& m : mEnemyModels) n += m.triangleCount;
    return n;
}

} // namespace kese
