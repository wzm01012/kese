#include "app/App.h"
#include "core/Log.h"
#include "game/EnemyModel.h"
#include "gfx/ModelLoader.h"
#include "gfx/Texture.h"

#include <glm/gtc/matrix_transform.hpp>

#include <cstdio>
#include <algorithm>
#include <cstring>
#include <vector>
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include "stb_image_write.h"
#include <filesystem>
#include <memory>
#include <string>

namespace kese {

// 固定机位导出：3/5/10 m × flat/toon，再补两张不同描边宽度，全部 1920x1080
bool App::exportCompareSequence(const std::string& outDir, int width, int height) {
    std::filesystem::create_directories(outDir);

    const bool savedToon = mParams.toonShading;
    const float savedWidth = mParams.outlineWidthPx;
    const bool savedCompare = mCompareMode;
    const int savedDistance = mCompareDistance;

    bool ok = true;
    const int distances[3] = {3, 5, 10};

    for (int distance : distances) {
        for (int mode = 0; mode < 2; ++mode) {
            mParams.toonShading = (mode == 1);
            mParams.outlineWidthPx = 1.5f;
            setCompareMode(true, distance);

            SceneView scene;
            mGame->buildScene(scene, false);
            scene.camera = compareCamera(distance);
            mPipeline.render(scene, width, height, mParams);

            char name[512];
            std::snprintf(name, sizeof(name), "%s/compare_%dm_%s.png", outDir.c_str(), distance,
                          mode == 1 ? "toon" : "flat");
            ok = mPipeline.savePng(name) && ok;
        }
    }

    // 描边宽度对照（同一机位 5m，toon）
    const float widths[2] = {0.8f, 3.0f};
    for (float w : widths) {
        mParams.toonShading = true;
        mParams.outlineWidthPx = w;
        setCompareMode(true, 5);

        SceneView scene;
        mGame->buildScene(scene, false);
        scene.camera = compareCamera(5);
        mPipeline.render(scene, width, height, mParams);

        char name[512];
        std::snprintf(name, sizeof(name), "%s/compare_5m_toon_w%.1f.png", outDir.c_str(), w);
        ok = mPipeline.savePng(name) && ok;
    }

    mParams.toonShading = savedToon;
    mParams.outlineWidthPx = savedWidth;
    setCompareMode(savedCompare, savedDistance);

    // —— 回归机位：掠射角（地面 / 天花板）与墙角，检查不得整片黑 ——
    auto makeCam = [](const glm::vec3& pos, const glm::vec3& target) {
        Camera cam;
        cam.position = pos;
        const glm::vec3 dir = glm::normalize(target - pos);
        cam.yawDeg = glm::degrees(std::atan2(dir.x, -dir.z));
        cam.pitchDeg = glm::degrees(std::asin(glm::clamp(dir.y, -1.0f, 1.0f)));
        cam.fovYDeg = 60.0f;
        return cam;
    };
    auto shoot = [&](const Camera& cam, const std::string& file, bool weapon = false) {
        SceneView scene;
        mGame->buildScene(scene, weapon);
        scene.camera = cam;
        mPipeline.render(scene, width, height, mParams);
        ok = mPipeline.savePng(outDir + "/" + file) && ok;
    };

    mParams.toonShading = true;
    mParams.outlineWidthPx = 1.5f;

    // 贴地掠射：相机压到 0.45 m，几乎平视，地面一路延伸到远端墙
    shoot(makeCam(glm::vec3(2.6f, 0.45f, 8.6f), glm::vec3(-1.6f, 1.9f, -9.0f)), "regress_floor_grazing.png");
    // 天花板掠射：从 0.5 m 高度仰视，天花板以大角度掠过
    shoot(makeCam(glm::vec3(2.6f, 0.5f, 6.2f), glm::vec3(-1.2f, 4.2f, -8.0f)), "regress_ceiling_grazing.png");
    // 墙角：站进左后角，同时看到两面墙与地面衔接
    shoot(makeCam(glm::vec3(-12.6f, 1.5f, 7.6f), glm::vec3(-15.0f, 3.4f, -10.0f)), "regress_corner.png");

    // 描边来源调试图：红=平面项、蓝=粗深度项、绿=法线项
    mParams.outlineDebug = 1;
    shoot(compareCamera(5), "regress_outline_debug.png");
    mParams.outlineDebug = 0;

    // 可读性：最大房间尺寸（50x40）下地面/墙/掩体仍须分得清
    const float savedW = mParams.roomWidth;
    const float savedD = mParams.roomDepth;
    mParams.roomWidth = 50.0f;
    mParams.roomDepth = 40.0f;
    rebuildRoomIfNeeded();
    {
        SceneView scene;
        mGame->buildScene(scene, false);
        scene.camera = compareCamera(10);
        mPipeline.render(scene, width, height, mParams);
        ok = mPipeline.savePng(outDir + "/regress_room_large.png") && ok;
    }
    mParams.roomWidth = savedW;
    mParams.roomDepth = savedD;
    rebuildRoomIfNeeded();

    logInfo("对比图导出%s：%s（%dx%d）", ok ? "完成" : "部分失败", outDir.c_str(), width, height);
    return ok;
}

// V1.10.3：新地图跑图截图——俯视看水量与悬崖围合，地面视角看边界，桥机位看跨水木桥
// V1.10.8：改为拍第一关城市街区——俯瞰看路网 / 街区布局，地面看街道实景，转角看店铺立面
bool App::exportMapShots(const std::string& outDir, int width, int height) {
    std::filesystem::create_directories(outDir);

    const int savedLevel = mGame->levelIndex();
    mGame->chooseLevel(0);   // 第一关 · 街区十字路口

    auto makeCam = [](const glm::vec3& pos, const glm::vec3& target, float fovDeg) {
        Camera cam;
        cam.position = pos;
        const glm::vec3 dir = glm::normalize(target - pos);
        cam.yawDeg = glm::degrees(std::atan2(dir.x, -dir.z));
        cam.pitchDeg = glm::degrees(std::asin(glm::clamp(dir.y, -1.0f, 1.0f)));
        cam.fovYDeg = fovDeg;
        return cam;
    };
    auto shoot = [&](const Camera& cam, const std::string& file) {
        // 只画地图本体（不带出生点 / 刷怪点标记，避免截图里把标记误认成水塘）
        SceneView scene;
        scene.camera = cam;
        scene.worldExtent = mRoom.worldExtent();
        scene.lightDir = mRoom.lightDir();
        scene.lightColor = mRoom.lightColor();
        scene.lightIntensity = mRoom.lightIntensity();
        scene.clearColor = mRoom.clearColor();
        mRoom.buildRenderObjects(scene.opaque, scene.transparent, 0.0f, cam.position);
        const glm::vec3 eye = cam.position;
        auto dist2 = [&](const RenderObject& o) {
            const glm::vec3 d = glm::vec3(o.model[3]) - eye;
            return glm::dot(d, d);
        };
        std::sort(scene.transparent.begin(), scene.transparent.end(),
                  [&](const RenderObject& a, const RenderObject& b) { return dist2(a) > dist2(b); });
        mPipeline.render(scene, width, height, mParams);
        return mPipeline.savePng(outDir + "/" + file);
    };

    bool ok = true;
    // 俯瞰 / 布局图：整块街区 + 十字路口 + 四排楼体的相对位置
    ok = shoot(makeCam(glm::vec3(0.5f, 53.0f, 3.0f), glm::vec3(0.0f, 0.0f, -0.5f), 64.0f), "city_top.png") && ok;
    // 街道实景：玩家出生点平视北望，能看到大道、斑马线、路灯与两侧楼体
    ok = shoot(makeCam(glm::vec3(0.0f, 1.62f, 15.2f), glm::vec3(0.4f, 3.4f, -14.0f), 62.0f), "city_ground.png") &&
         ok;
    // 转角机位：站在路口看西北角店铺（招牌 / 雨棚 / 橱窗 / 门洞）与斑马线、路缘
    ok = shoot(makeCam(glm::vec3(-4.4f, 1.66f, 1.8f), glm::vec3(-12.4f, 2.7f, -8.4f), 62.0f), "city_corner.png") && ok;

    // 关卡入口：进关横幅（章名 + 难度）与四关选关面板（第一关带「简单难度」角标）
    // 注意：UI 截图必须按真实 framebuffer 尺寸出图，否则高 DPI 缩放会截到空白区域
    int fbW = 0;
    int fbH = 0;
    glfwGetFramebufferSize(mWindow, &fbW, &fbH);
    const int uiW = (fbW > 0) ? fbW : width;
    const int uiH = (fbH > 0) ? fbH : height;
    mGame->chooseLevel(0);
    ok = captureUiFrame(outDir + "/city_entry.png", uiW, uiH) && ok;
    mGame->beginStartupSelect();
    ok = captureUiFrame(outDir + "/city_select.png", uiW, uiH) && ok;

    // V1.10.11：第十波 BOSS 战——顶部独立血条 + 冲撞前摇（地面危险走廊）
    mGame->closeLevelSelect();
    mGame->chooseLevel(0);
    mGame->debugStartRoom(9);
    mGame->debugForceRoomEnd();
    mGame->debugClearEnemies();
    mGame->debugPlacePlayer(glm::vec3(0.0f, 0.0f, 8.0f), 0.0f);
    mGame->debugSpawnBossAt(glm::vec3(0.0f, 0.0f, -2.0f), true);
    ok = captureUiFrame(outDir + "/city_boss.png", uiW, uiH) && ok;

    mGame->chooseLevel(savedLevel);   // 恢复原关卡，避免影响后续逻辑
    logInfo("地图跑图截图%s：%s（%dx%d）", ok ? "完成" : "部分失败", outDir.c_str(), width, height);
    return ok;
}

// V1.10.12：敌人模型交付截图——六类特写（第一关路口做展示场）+ 四关实景（各主题配色）
bool App::exportEnemyShots(const std::string& outDir, int width, int height) {
    std::filesystem::create_directories(outDir);
    const int savedLevel = mGame->levelIndex();
    bool ok = true;

    auto makeCam = [](const glm::vec3& eye, const glm::vec3& target, float fovDeg) {
        Camera cam;
        cam.position = eye;
        const glm::vec3 dir = glm::normalize(target - eye);
        cam.yawDeg = glm::degrees(std::atan2(dir.x, -dir.z));
        cam.pitchDeg = glm::degrees(std::asin(glm::clamp(dir.y, -1.0f, 1.0f)));
        cam.fovYDeg = fovDeg;
        return cam;
    };
    auto shoot = [&](const Camera& cam, const std::string& file, bool weapon = false) {
        SceneView scene;
        mGame->buildScene(scene, weapon);
        scene.camera = cam;
        mPipeline.render(scene, width, height, mParams);
        return mPipeline.savePng(outDir + "/" + file);
    };

    // ① 六类特写：统一在第一关路口取景（地面平整、背景是街区），机位按体型拉开
    struct CloseupCase {
        EnemyType type;
        float eyeX;
        float eyeY;
        float eyeZ;
        float targetY;
        float fov;
        const char* file;
        const char* label;
    };
    const CloseupCase closeups[] = {
        {EnemyType::Grunt, 1.40f, 1.55f, 2.40f, 0.95f, 45.0f, "enemy_melee_grunt.png",
         "近战 · 突袭体（紫红霓虹裂光街头异变体）"},
        {EnemyType::Shooter, 2.40f, 1.45f, 3.10f, 0.95f, 45.0f, "enemy_ranged_shooter.png",
         "远程 · 狙击体（灰蓝重甲 + 橙色能量枪）"},
        {EnemyType::Bomber, 1.40f, 1.05f, 3.00f, 0.75f, 45.0f, "enemy_bomber.png",
         "自爆体（悬浮紫眼三足机械 + 危险核心）"},
        {EnemyType::Shield, 2.40f, 1.55f, 2.80f, 1.00f, 46.0f, "enemy_shield.png",
         "盾卫（红铜重甲 + 紫色能量镰 + 路障盾）"},
        {EnemyType::Elite, 0.00f, 3.10f, 0.10f, 2.30f, 50.0f, "enemy_elite.png",
         "精英 · 守卫者（Quaternius 巨躯 + 装饰件：肩甲 / 头冠 / 面罩 / 披风 / 巨斧）"},
        {EnemyType::Boss, 10.5f, 9.20f, -5.00f, 4.40f, 50.0f, "enemy_boss.png",
         "首领 · 熔炉之核（巨型石躯）"},
    };
    for (const CloseupCase& c : closeups) {
        mGame->chooseLevel(0);
        mGame->debugEnableRooms(false);
        mGame->debugSetSpawning(false);
        mGame->debugClearEnemies();
        mGame->debugPlacePlayer(glm::vec3(0.0f, 0.0f, 2.0f), 0.0f);
        mGame->debugSpawnEnemyOfType(c.type, glm::vec3(0.0f, 0.0f, 6.0f));
        mGame->debugFinishSpawnAnims();
        const Camera cam =
            makeCam(glm::vec3(c.eyeX, c.eyeY, c.eyeZ), glm::vec3(0.0f, c.targetY, 6.0f), c.fov);
        ok = shoot(cam, c.file) && ok;
        logInfo("[敌人截图] %s → %s", c.label, c.file);
    }

    // 第三关四套庭院小怪特写：沿用第一关机位，只切换到阳光庭院和独立资源槽。
    const CloseupCase courtCloseups[] = {
        {EnemyType::Grunt, 1.40f, 1.55f, 2.40f, 0.95f, 45.0f, "court_grunt.png",
         "第三关近战 · 突袭体（砂岩双角沙兽）"},
        {EnemyType::Shooter, 2.40f, 1.45f, 3.10f, 0.95f, 45.0f, "court_shooter.png",
         "第三关远程 · 狙击体（沙涡魔躯 + 浮空沙弹）"},
        {EnemyType::Bomber, 1.40f, 1.05f, 3.00f, 0.75f, 45.0f, "court_bomber.png",
         "第三关自爆体（圆胖沙兽 + 琥珀裂核）"},
        {EnemyType::Shield, 2.40f, 1.55f, 2.80f, 1.00f, 46.0f, "court_shield.png",
         "第三关盾卫（金紫遮蔽者 + 双浮护球）"},
    };
    for (const CloseupCase& c : courtCloseups) {
        mGame->chooseLevel(2);
        mGame->debugEnableRooms(false);
        mGame->debugSetSpawning(false);
        mGame->debugClearEnemies();
        mGame->debugPlacePlayer(glm::vec3(0.0f, 0.0f, 2.0f), 0.0f);
        mGame->debugSpawnEnemyOfType(c.type, glm::vec3(0.0f, 0.0f, 6.0f));
        mGame->debugFinishSpawnAnims();
        const Camera cam =
            makeCam(glm::vec3(c.eyeX, c.eyeY, c.eyeZ), glm::vec3(0.0f, c.targetY, 6.0f), c.fov);
        ok = shoot(cam, c.file) && ok;
        logInfo("[敌人截图] %s → %s", c.label, c.file);
    }

    // 第四关四套雾沼小怪特写：只切换主题与独立资源槽，原有关卡截图保持原样。
    const CloseupCase marshCloseups[] = {
        {EnemyType::Grunt, 1.40f, 1.55f, 1.90f, 0.95f, 45.0f, "marsh_grunt.png",
         "第四关近战 · 突袭体（多肢苔骨掠行者 + 青孢紫须）"},
        {EnemyType::Shooter, 2.20f, 1.70f, 2.50f, 1.40f, 48.0f, "marsh_shooter.png",
         "第四关远程 · 狙击体（雾沼织魂者 + 浮空毒球）"},
        {EnemyType::Bomber, 1.40f, 1.15f, 2.70f, 0.80f, 45.0f, "marsh_bomber.png",
         "第四关自爆体（酸绿荧光骷髅 + 孢子爆囊）"},
        {EnemyType::Shield, 2.20f, 1.65f, 1.90f, 1.05f, 48.0f, "marsh_shield.png",
         "第四关盾卫（腐沼根碑卫 + 树皮盾）"},
    };
    for (const CloseupCase& c : marshCloseups) {
        mGame->chooseLevel(3);
        mGame->debugEnableRooms(false);
        mGame->debugSetSpawning(false);
        mGame->debugClearEnemies();
        mGame->debugPlacePlayer(glm::vec3(0.0f, 0.0f, 2.0f), 0.0f);
        mGame->debugSpawnEnemyOfType(c.type, glm::vec3(0.0f, 0.0f, 6.0f));
        mGame->debugFinishSpawnAnims();
        const Camera cam =
            makeCam(glm::vec3(c.eyeX, c.eyeY, c.eyeZ), glm::vec3(0.0f, c.targetY, 6.0f), c.fov);
        ok = shoot(cam, c.file) && ok;
        logInfo("[敌人截图] %s → %s", c.label, c.file);
    }

    // ①a V1.10.17：精英装饰件的四关配色对比（同一机位，只换关卡主题）
    for (int li = 0; li < levelDefCount(); ++li) {
        mGame->chooseLevel(li);
        mGame->debugEnableRooms(false);
        mGame->debugSetSpawning(false);
        mGame->debugClearEnemies();
        mGame->debugPlacePlayer(glm::vec3(0.0f, 0.0f, 2.0f), 0.0f);
        mGame->debugSpawnEnemyOfType(EnemyType::Elite, glm::vec3(0.0f, 0.0f, 6.0f));
        mGame->debugFinishSpawnAnims();
        const Camera cam =
            makeCam(glm::vec3(2.20f, 3.20f, 0.30f), glm::vec3(0.0f, 2.30f, 6.00f), 50.0f);
        char name[96];
        std::snprintf(name, sizeof(name), "enemy_elite_level%d.png", li + 1);
        ok = shoot(cam, name) && ok;
        logInfo("[敌人截图] 精英装饰件 · %s配色 → %s",
                enemyThemeName(levelDefs()[static_cast<size_t>(li)].theme), name);
    }
    mGame->chooseLevel(0);

    // ①b 受击闪白下的贴图：贴图应保留（整体提亮），不能糊成纯白块
    mGame->debugClearEnemies();
    mGame->debugSpawnEnemyOfType(EnemyType::Grunt, glm::vec3(0.0f, 0.0f, 6.0f));
    mGame->debugFinishSpawnAnims();
    mGame->debugFlashEnemies(0.6f);
    {
        const Camera cam = makeCam(glm::vec3(1.40f, 1.55f, 2.40f), glm::vec3(0.0f, 0.95f, 6.0f), 45.0f);
        ok = shoot(cam, "enemy_hitflash.png") && ok;
        logInfo("[敌人截图] 受击闪白（贴图保留）→ enemy_hitflash.png");
    }

    // ①c 战斗构图：五种敌人围上来，第一人称视角（含手持武器），能同时看到朝向与体型对比
    mGame->debugClearEnemies();
    mGame->debugPlacePlayer(glm::vec3(0.0f, 0.0f, 10.0f), 0.0f);
    mGame->debugSpawnEnemyOfType(EnemyType::Grunt, glm::vec3(-2.4f, 0.0f, 4.6f));
    mGame->debugSpawnEnemyOfType(EnemyType::Shooter, glm::vec3(3.2f, 0.0f, 2.0f));
    mGame->debugSpawnEnemyOfType(EnemyType::Bomber, glm::vec3(0.7f, 0.0f, 2.6f));
    mGame->debugSpawnEnemyOfType(EnemyType::Shield, glm::vec3(-3.6f, 0.0f, 1.0f));
    mGame->debugSpawnEnemyOfType(EnemyType::Elite, glm::vec3(2.0f, 0.0f, -2.0f));
    mGame->debugFinishSpawnAnims();
    // 出生朝向 = 模型朝 -Z；截图前直接摆正到“正面朝玩家”，不跑逻辑（避免敌人挤到镜头前）
    mGame->debugFaceEnemiesToPlayer();
    {
        const Camera cam = mGame->camera();
        ok = shoot(cam, "enemy_combat.png", true) && ok;
        logInfo("[敌人截图] 战斗构图（五种敌人 + 手持武器）→ enemy_combat.png");
    }

    // ② 四关实景：同一套「近战 + 远程 + 精英」编成，看每关的配色与场景主题
    for (int li = 0; li < levelDefCount(); ++li) {
        mGame->chooseLevel(li);
        mGame->debugEnableRooms(false);
        mGame->debugSetSpawning(false);
        mGame->debugClearEnemies();
        const glm::vec3 spawn = mRoom.playerSpawn();
        mGame->debugPlacePlayer(spawn, 0.0f);
        mGame->debugClearSlots();   // 截图用：关掉自动开火，避免刚刷的敌人被击中闪白
        const glm::vec3 fwd(0.0f, 0.0f, -1.0f);
        const glm::vec3 right(1.0f, 0.0f, 0.0f);
        struct PackEntry {
            EnemyType type;
            glm::vec3 off;
        };
        const PackEntry pack[] = {
            {EnemyType::Grunt, fwd * 4.6f + right * 1.5f},
            {EnemyType::Shooter, fwd * 6.4f + right * -1.9f},
            {EnemyType::Elite, fwd * 8.4f + right * 0.2f},
        };
        for (const PackEntry& p : pack) {
            glm::vec3 pos = spawn + p.off;
            pos.y = 0.0f;
            mRoom.resolveCircle(pos, enemyArchetype(p.type).radius + 0.35f);
            mGame->debugSpawnEnemyOfType(p.type, pos);
        }
        mGame->debugFinishSpawnAnims();
        for (int i = 0; i < 2; ++i) mGame->update(1.0f / 240.0f, GameInput{});

        SceneView scene;
        mGame->buildScene(scene, false);
        mPipeline.render(scene, width, height, mParams);
        const LevelTheme theme = levelDefs()[static_cast<size_t>(li)].theme;
        const char* tag = "city";
        if (theme == LevelTheme::Lab) tag = "lab";
        else if (theme == LevelTheme::Courtyard) tag = "courtyard";
        else if (theme == LevelTheme::Marsh) tag = "marsh";
        char name[96];
        std::snprintf(name, sizeof(name), "enemies_level%d_%s.png", li + 1, tag);
        ok = mPipeline.savePng(outDir + "/" + name) && ok;
        logInfo("[敌人截图] 第 %d 关实景（%s配色）→ %s", li + 1, enemyThemeName(theme), name);
    }

    mGame->chooseLevel(savedLevel);
    logInfo("敌人模型截图%s：%s（%dx%d）", ok ? "完成" : "部分失败", outDir.c_str(), width, height);
    return ok;
}


// V1.10.29：第一关（城市街区）黄昏氛围对比截图
//   固定两处机位（街口全景 / 店面近景），每个机位各拍「关氛围（V1.10.28 白天）」与
//   「开氛围（V1.10.29 黄昏：暖主光 + 薄雾 + 灰尘纸屑 + 路灯招牌光晕）」，便于同机位对比。
bool App::exportAtmosphereShots(const std::string& outDir, int width, int height) {
    std::filesystem::create_directories(outDir);
    const bool savedAtmosphere = mParams.cityAtmosphere;
    bool ok = true;

    auto makeCam = [](const glm::vec3& eye, const glm::vec3& target, float fovDeg) {
        Camera cam;
        cam.position = eye;
        const glm::vec3 dir = glm::normalize(target - eye);
        cam.yawDeg = glm::degrees(std::atan2(dir.x, -dir.z));
        cam.pitchDeg = glm::degrees(std::asin(glm::clamp(dir.y, -1.0f, 1.0f)));
        cam.fovYDeg = fovDeg;
        return cam;
    };
    auto shoot = [&](const Camera& cam, const std::string& file) {
        SceneView scene;
        mGame->buildScene(scene, false);
        scene.camera = cam;
        mPipeline.render(scene, width, height, mParams);
        return mPipeline.savePng(outDir + "/" + file);
    };
    auto setupCity = [&](bool atmosphere) {
        mParams.cityAtmosphere = atmosphere;
        mGame->chooseLevel(0);
        mGame->debugEnableRooms(false);
        mGame->debugSetSpawning(false);
        mGame->debugClearEnemies();
        mGame->debugClearSlots();
        mGame->debugClearPickups();
    };

    // 机位 A：街口全景（南侧路口往北看，能看到路灯 / 招牌 / 远处楼体与薄雾）
    const Camera camA = makeCam(glm::vec3(7.2f, 1.62f, 13.4f), glm::vec3(-2.4f, 1.15f, 1.0f), 62.0f);
    // 机位 B：店面近景（贴近东侧店铺立面，看招牌光晕与橱窗）
    const Camera camB = makeCam(glm::vec3(4.6f, 1.55f, 5.2f), glm::vec3(12.0f, 2.6f, 2.2f), 58.0f);

    setupCity(false);
    ok = shoot(camA, "atmosphere_before_street.png") && ok;
    ok = shoot(camB, "atmosphere_before_shop.png") && ok;

    setupCity(true);
    ok = shoot(camA, "atmosphere_after_street.png") && ok;
    ok = shoot(camB, "atmosphere_after_shop.png") && ok;

    mParams.cityAtmosphere = savedAtmosphere;
    mGame->chooseLevel(0);
    logInfo("黄昏氛围对比截图%s：%s（%dx%d，含 before / after 各 2 张）", ok ? "完成" : "部分失败", outDir.c_str(),
            width, height);
    return ok;
}

// V1.10.35：四关地板同机位截图
//   每关一张「贴地掠射」机位（eye 距地 0.55 m、视线压到 -6°），叠面 / 共面只要存在就会拍成条纹；
//   另给雾沼两张：出生点全景 + 水塘边近景，方便定位是哪几层几何打架。
bool App::exportFloorShots(const std::string& outDir, int width, int height) {
    std::filesystem::create_directories(outDir);
    const int savedLevel = mGame->levelIndex();
    bool ok = true;

    auto makeCam = [](const glm::vec3& eye, const glm::vec3& target, float fovDeg) {
        Camera cam;
        cam.position = eye;
        const glm::vec3 dir = glm::normalize(target - eye);
        cam.yawDeg = glm::degrees(std::atan2(dir.x, -dir.z));
        cam.pitchDeg = glm::degrees(std::asin(glm::clamp(dir.y, -1.0f, 1.0f)));
        cam.fovYDeg = fovDeg;
        return cam;
    };
    auto shoot = [&](const Camera& cam, const std::string& file) {
        SceneView scene;
        mGame->buildScene(scene, false);
        scene.camera = cam;
        mPipeline.render(scene, width, height, mParams);
        return mPipeline.savePng(outDir + "/" + file);
    };
    auto setup = [&](int level) {
        mGame->chooseLevel(level);
        mGame->debugEnableRooms(false);
        mGame->debugSetSpawning(false);
        mGame->debugClearEnemies();
        mGame->debugClearSlots();
        mGame->debugClearPickups();
    };

    // 四关各一张：从出生点朝场地深处，机位压低到 0.55 m、俯角 -6°，掠射看地板
    for (int level = 0; level < 4; ++level) {
        setup(level);
        const glm::vec3 spawn = mGame->debugEyePosition();   // 出生点（x/z，y 由机位自己给）
        const Camera cam = makeCam(glm::vec3(spawn.x, 0.55f, spawn.z),
                                   glm::vec3(spawn.x * 0.3f, 0.02f, spawn.z - 12.0f), 70.0f);
        char name[64];
        std::snprintf(name, sizeof(name), "floor_L%d_graze.png", level + 1);
        ok = shoot(cam, name) && ok;
    }

    // 雾沼：出生点全景 + 水塘边近景（水面 / 泥底 / 草皮三层最容易打架的地方）
    setup(3);
    ok = shoot(makeCam(glm::vec3(0.0f, 1.55f, 15.2f), glm::vec3(0.0f, 0.30f, 4.0f), 66.0f), "floor_marsh_wide.png") && ok;
    ok = shoot(makeCam(glm::vec3(-4.2f, 0.42f, 8.6f), glm::vec3(-9.5f, 0.05f, 1.2f), 62.0f), "floor_marsh_graze.png") && ok;

    mGame->chooseLevel(savedLevel);
    logInfo("四关地板截图%s：%s（%dx%d，L1–L4 掠射 + 雾沼全景 / 近景）", ok ? "完成" : "部分失败",
            outDir.c_str(), width, height);
    return ok;
}

// V1.10.28：尸体箱体同机位截图
//   ① corpse_closeup.png：四类小怪各留一具尸体（不同体型档位）+ 左侧一只活体僵尸做尺寸参照，
//      用来核对「木箱更小更矮、不挡视线」，以及 4 s 内收缩下沉的形态；
//   ② white_object_audit.png：与敌人特写同一机位（eye 1.40/1.55/2.40 → 0/0.95/6），
//      近战僵尸在正中，身后分别站着狙击体（白袍 + 头顶蜡烛）与盾卫（白蛋壳），
//      用来核对截图里那个「白色」物件到底是什么。
bool App::exportCorpseShots(const std::string& outDir, int width, int height) {
    std::filesystem::create_directories(outDir);
    const int savedLevel = mGame->levelIndex();
    bool ok = true;

    auto makeCam = [](const glm::vec3& eye, const glm::vec3& target, float fovDeg) {
        Camera cam;
        cam.position = eye;
        const glm::vec3 dir = glm::normalize(target - eye);
        cam.yawDeg = glm::degrees(std::atan2(dir.x, -dir.z));
        cam.pitchDeg = glm::degrees(std::asin(glm::clamp(dir.y, -1.0f, 1.0f)));
        cam.fovYDeg = fovDeg;
        return cam;
    };
    auto shoot = [&](const Camera& cam, const std::string& file) {
        SceneView scene;
        mGame->buildScene(scene, false);
        scene.camera = cam;
        mPipeline.render(scene, width, height, mParams);
        return mPipeline.savePng(outDir + "/" + file);
    };

    mGame->chooseLevel(0);
    mGame->debugEnableRooms(false);
    mGame->debugSetSpawning(false);
    mGame->debugClearSlots();   // 关掉自动开火，避免新刷的参照怪物被击中闪白
    mGame->debugClearEnemies();

    // ① 四类小怪尸体：先刷一批再全部击杀，尸体留在地上
    struct Entry {
        EnemyType type;
        glm::vec3 pos;
    };
    const Entry entries[] = {
        {EnemyType::Grunt, glm::vec3(-1.8f, 0.0f, 5.0f)},
        {EnemyType::Shooter, glm::vec3(-0.5f, 0.0f, 5.4f)},
        {EnemyType::Bomber, glm::vec3(0.9f, 0.0f, 4.9f)},
        {EnemyType::Shield, glm::vec3(2.3f, 0.0f, 5.3f)},
    };
    for (const Entry& e : entries) mGame->debugSpawnEnemyOfType(e.type, e.pos);
    mGame->debugFinishSpawnAnims();
    mGame->debugKillAll();
    mGame->debugClearPickups();   // 截图用：清掉掉落物，画面里只留尸体
    // 活体参照：最左侧一只近战僵尸，方便比「箱体高度 vs 身高」
    mGame->debugSpawnEnemyOfType(EnemyType::Grunt, glm::vec3(-3.0f, 0.0f, 5.4f));
    mGame->debugFinishSpawnAnims();
    mGame->debugPlacePlayer(glm::vec3(0.2f, 0.0f, 8.2f), 0.0f);
    for (int i = 0; i < 24; ++i) mGame->update(1.0f / 240.0f, GameInput{});
    {
        const Camera cam = makeCam(glm::vec3(0.2f, 1.35f, 8.2f), glm::vec3(0.2f, 0.25f, 5.0f), 60.0f);
        ok = shoot(cam, "corpse_closeup.png") && ok;
        logInfo("[尸体截图] 四类小怪尸体 + 活体参照 → corpse_closeup.png");
    }

    // ② 白色物件核对：与敌人特写同一机位
    mGame->debugClearEnemies();
    mGame->debugPlacePlayer(glm::vec3(0.0f, 0.0f, 2.0f), 0.0f);
    mGame->debugSpawnEnemyOfType(EnemyType::Grunt, glm::vec3(0.0f, 0.0f, 6.0f));
    mGame->debugSpawnEnemyOfType(EnemyType::Shooter, glm::vec3(2.55f, 0.0f, 7.30f));
    mGame->debugSpawnEnemyOfType(EnemyType::Shield, glm::vec3(-2.45f, 0.0f, 7.60f));
    mGame->debugFinishSpawnAnims();
    mGame->debugFaceEnemiesToPlayer();
    {
        const Camera cam = makeCam(glm::vec3(1.40f, 1.55f, 2.40f), glm::vec3(0.0f, 0.95f, 6.0f), 45.0f);
        ok = shoot(cam, "white_object_audit.png") && ok;
        logInfo("[尸体截图] 近战僵尸同机位 + 身后白袍狙击体 / 白蛋壳盾卫 → white_object_audit.png");
    }

    mGame->chooseLevel(savedLevel);
    logInfo("尸体 / 白色物件截图%s：%s（%dx%d）", ok ? "完成" : "部分失败", outDir.c_str(), width, height);
    return ok;
}


// V1.10.22：精英「守卫者」按关卡分模型的交付截图
//   第一/二关（街区 / 实验室）= Mech 机械守卫；第三/四关（庭院 / 雾沼）= Giant 巨人。
//   ① 四关近景：同一机位、同一 4.60 m 身高，只换关卡主题（证明占比一致、主题色区分）；
//   ② 正面构图：正对镜头的全身像（检查「正面在本地 +Z」与转向后的朝向）；
//   ③ 战斗构图：第一人称视角（含 HUD / 手持武器），精英贴身压迫 + 小怪围上来。
bool App::exportEliteShots(const std::string& outDir, int width, int height) {
    std::filesystem::create_directories(outDir);
    const int savedLevel = mGame->levelIndex();
    bool ok = true;

    auto makeCam = [](const glm::vec3& eye, const glm::vec3& target, float fovDeg) {
        Camera cam;
        cam.position = eye;
        const glm::vec3 dir = glm::normalize(target - eye);
        cam.yawDeg = glm::degrees(std::atan2(dir.x, -dir.z));
        cam.pitchDeg = glm::degrees(std::asin(glm::clamp(dir.y, -1.0f, 1.0f)));
        cam.fovYDeg = fovDeg;
        return cam;
    };
    auto shoot = [&](const Camera& cam, const std::string& file, bool weapon = false) {
        SceneView scene;
        mGame->buildScene(scene, weapon);
        scene.camera = cam;
        mPipeline.render(scene, width, height, mParams);
        return mPipeline.savePng(outDir + "/" + file);
    };

    // ① 四关近景：以精英为圆心，机位固定（右前 3/4，能同时看到脸 / 胸口装饰 / 一侧轮廓）
    const char* levelTag[4] = {"l1_city", "l2_lab", "l3_courtyard", "l4_marsh"};
    for (int li = 0; li < levelDefCount() && li < 4; ++li) {
        mGame->chooseLevel(li);
        mGame->debugEnableRooms(false);
        mGame->debugSetSpawning(false);
        mGame->debugClearEnemies();
        mGame->debugPlacePlayer(glm::vec3(0.0f, 0.0f, 2.0f), 0.0f);
        mGame->debugSpawnEnemyOfType(EnemyType::Elite, glm::vec3(0.0f, 0.0f, 6.0f));
        mGame->debugFinishSpawnAnims();
        // V1.10.23：精英换成宝箱怪（3.5 m 宽）/ 巨臂（6.6 m 臂展），机位拉远一档
        const Camera cam = makeCam(glm::vec3(3.40f, 3.50f, -1.60f), glm::vec3(0.0f, 2.30f, 6.0f), 52.0f);
        char name[96];
        std::snprintf(name, sizeof(name), "elite_%s.png", levelTag[li]);
        ok = shoot(cam, name) && ok;
        logInfo("[精英截图] 第 %d 关（%s）→ %s", li + 1,
                enemyThemeName(levelDefs()[static_cast<size_t>(li)].theme), name);
    }

    // ② 正面构图：第三关（巨人）正对镜头，居中全身像
    mGame->chooseLevel(2);
    mGame->debugClearEnemies();
    mGame->debugPlacePlayer(glm::vec3(0.0f, 0.0f, 2.0f), 0.0f);
    mGame->debugSpawnEnemyOfType(EnemyType::Elite, glm::vec3(0.0f, 0.0f, 6.0f));
    mGame->debugFinishSpawnAnims();
    ok = shoot(makeCam(glm::vec3(0.0f, 2.90f, -2.60f), glm::vec3(0.0f, 2.30f, 6.0f), 46.0f),
               "elite_front.png") && ok;

    // ③ 战斗构图：第三关（庭院）巨人贴身压迫 + 小怪围上来，第一人称含 HUD
    mGame->chooseLevel(2);
    mGame->debugEnableRooms(false);
    mGame->debugSetSpawning(false);
    mGame->debugClearEnemies();
    mGame->debugPlacePlayer(glm::vec3(0.0f, 0.0f, 10.0f), 0.0f);
    // 先把进关横幅（3 s）跑完，再摆怪，避免构图被横幅与小怪挤镜
    for (int i = 0; i < 210; ++i) mGame->update(1.0f / 60.0f, GameInput{});
    mGame->debugClearEnemies();
    mGame->debugSpawnEnemyOfType(EnemyType::Elite, glm::vec3(1.40f, 0.0f, 3.20f));
    mGame->debugSpawnEnemyOfType(EnemyType::Grunt, glm::vec3(-3.00f, 0.0f, 5.20f));
    mGame->debugSpawnEnemyOfType(EnemyType::Grunt, glm::vec3(3.40f, 0.0f, 6.40f));
    mGame->debugFinishSpawnAnims();
    mGame->debugFaceEnemiesToPlayer();
    for (int i = 0; i < 6; ++i) mGame->update(1.0f / 60.0f, GameInput{});
    {
        int fbW = 0;
        int fbH = 0;
        glfwGetFramebufferSize(mWindow, &fbW, &fbH);
        const int uiW = (fbW > 0) ? fbW : width;
        const int uiH = (fbH > 0) ? fbH : height;
        ok = captureUiFrame(outDir + "/elite_combat.png", uiW, uiH) && ok;
    }

    mGame->chooseLevel(savedLevel);
    logInfo("精英分模型截图%s：%s（%dx%d）", ok ? "完成" : "部分失败", outDir.c_str(), width, height);
    return ok;
}

// V1.10.23：首领四关换本体（Mech / 雪怪 / 重甲骷髅 / 巨骨战锤）——四关近景 + 正面 + 战斗构图
bool App::exportBossShots(const std::string& outDir, int width, int height) {
    std::filesystem::create_directories(outDir);
    const int savedLevel = mGame->levelIndex();
    bool ok = true;

    auto makeCam = [](const glm::vec3& eye, const glm::vec3& target, float fovDeg) {
        Camera cam;
        cam.position = eye;
        const glm::vec3 dir = glm::normalize(target - eye);
        cam.yawDeg = glm::degrees(std::atan2(dir.x, -dir.z));
        cam.pitchDeg = glm::degrees(std::asin(glm::clamp(dir.y, -1.0f, 1.0f)));
        cam.fovYDeg = fovDeg;
        return cam;
    };
    auto shoot = [&](const Camera& cam, const std::string& file) {
        SceneView scene;
        mGame->buildScene(scene, false);
        scene.camera = cam;
        mPipeline.render(scene, width, height, mParams);
        return mPipeline.savePng(outDir + "/" + file);
    };

    // ① 四关近景：首领 8.64 m，机位比精英再拉远、抬高
    const char* levelTag[4] = {"l1_city", "l2_lab", "l3_courtyard", "l4_marsh"};
    for (int li = 0; li < levelDefCount() && li < 4; ++li) {
        mGame->chooseLevel(li);
        mGame->debugEnableRooms(false);
        mGame->debugSetSpawning(false);
        mGame->debugClearEnemies();
        mGame->debugPlacePlayer(glm::vec3(0.0f, 0.0f, 2.0f), 0.0f);
        mGame->debugSpawnBossAt(glm::vec3(0.0f, 0.0f, 6.0f), false);
        mGame->debugFinishSpawnAnims();
        const Camera cam = makeCam(glm::vec3(9.60f, 7.60f, -6.60f), glm::vec3(0.0f, 4.60f, 6.0f), 52.0f);
        char name[96];
        std::snprintf(name, sizeof(name), "boss_%s.png", levelTag[li]);
        ok = shoot(cam, name) && ok;
        logInfo("[首领截图] 第 %d 关（%s）→ %s", li + 1,
                enemyThemeName(levelDefs()[static_cast<size_t>(li)].theme), name);
    }

    // ② 正面构图：第三关（重甲骷髅）正对镜头
    mGame->chooseLevel(2);
    mGame->debugClearEnemies();
    mGame->debugPlacePlayer(glm::vec3(0.0f, 0.0f, 2.0f), 0.0f);
    mGame->debugSpawnBossAt(glm::vec3(0.0f, 0.0f, 6.0f), false);
    mGame->debugFinishSpawnAnims();
    ok = shoot(makeCam(glm::vec3(0.0f, 5.40f, -8.60f), glm::vec3(0.0f, 4.40f, 6.0f), 46.0f),
               "boss_front.png") && ok;

    // ②b V1.10.36：从玩家出生点视角看四关首领的正面（朝向验收证据）
    //   玩家站在本关出生点朝场地深处看，首领摆在前方 9 m 且「出场即正脸朝玩家」，
    //   机位就是玩家眼睛（眼高 1.62 m），四张图里只要有一张是后脑勺/背甲就说明朝向反了。
    for (int li = 0; li < levelDefCount() && li < 4; ++li) {
        mGame->chooseLevel(li);
        mGame->debugEnableRooms(false);
        mGame->debugSetSpawning(false);
        mGame->debugClearEnemies();
        mGame->debugClearSlots();
        mGame->debugPlacePlayer(glm::vec3(0.0f, 0.0f, 14.0f), 0.0f);
        mGame->debugSpawnBossAt(glm::vec3(0.0f, 0.0f, 5.0f), false);
        mGame->debugFinishSpawnAnims();
        const glm::vec3 eye = mGame->debugEyePosition();
        char name[96];
        std::snprintf(name, sizeof(name), "boss_front_spawn_%s.png", levelTag[li]);
        ok = shoot(makeCam(eye, glm::vec3(0.0f, 4.20f, 5.0f), 62.0f), name) && ok;
        logInfo("[首领正面截图] 第 %d 关 玩家出生点视角 → %s", li + 1, name);
    }

    // ③ 战斗构图：第一关首领 + 小怪，第一人称含 HUD
    mGame->chooseLevel(0);
    mGame->debugEnableRooms(false);
    mGame->debugSetSpawning(false);
    mGame->debugClearEnemies();
    mGame->debugPlacePlayer(glm::vec3(0.0f, 0.0f, 12.0f), 0.0f);
    for (int i = 0; i < 210; ++i) mGame->update(1.0f / 60.0f, GameInput{});
    mGame->debugClearEnemies();
    mGame->debugSpawnBossAt(glm::vec3(0.60f, 0.0f, 2.40f), false);
    mGame->debugSpawnEnemyOfType(EnemyType::Grunt, glm::vec3(-3.40f, 0.0f, 6.20f));
    mGame->debugSpawnEnemyOfType(EnemyType::Grunt, glm::vec3(3.80f, 0.0f, 6.60f));
    mGame->debugFinishSpawnAnims();
    mGame->debugFaceEnemiesToPlayer();
    for (int i = 0; i < 6; ++i) mGame->update(1.0f / 60.0f, GameInput{});
    {
        int fbW = 0;
        int fbH = 0;
        glfwGetFramebufferSize(mWindow, &fbW, &fbH);
        const int uiW = (fbW > 0) ? fbW : width;
        const int uiH = (fbH > 0) ? fbH : height;
        ok = captureUiFrame(outDir + "/boss_combat.png", uiW, uiH) && ok;
    }

    mGame->chooseLevel(savedLevel);
    logInfo("首领分模型截图%s：%s（%dx%d）", ok ? "完成" : "部分失败", outDir.c_str(), width, height);
    return ok;
}

// V1.10.4：弹幕可见性验证——固定机位 + 固定步长推进，同一帧渲染「有弹幕 / 无弹幕」两张图，
// 在每颗弹丸的投影位置做像素差分。这样不依赖人工看截图，能直接定位“逻辑有弹、画面上没有”的问题。
bool App::exportVolleyShots(const std::string& outDir, int width, int height) {
    std::filesystem::create_directories(outDir);

    auto readAll = [&](std::vector<unsigned char>& px) {
        px.assign(static_cast<size_t>(width) * static_cast<size_t>(height) * 4u, 0u);
        // 每次读取时重新取 FBO：首次 render 之前 mFinalFbo 还是 0
        const GLuint readFbo = mPipeline.finalFbo();
        if (readFbo != 0) {
            glBindFramebuffer(GL_READ_FRAMEBUFFER, readFbo);
            glReadBuffer(GL_COLOR_ATTACHMENT0);
        } else {
            glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
            glReadBuffer(GL_BACK);
        }
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    };
    auto luminance = [](const unsigned char* p) {
        return (0.2126f * static_cast<float>(p[0]) + 0.7152f * static_cast<float>(p[1]) +
                0.0722f * static_cast<float>(p[2])) / 255.0f;
    };

    struct VolleyCase {
        EnemyType type;
        float distance;
        int wantBullets;
        int minVisible;   // 环形弹幕有半个环在 Boss 身后，本来就被身体挡住，只要求朝向玩家的一侧可读
        const char* file;
        const char* label;
    };
    const VolleyCase cases[] = {
        {EnemyType::Shooter, 12.0f, 1, 1, "volley_shooter_bolt.png", "黄色狙击体 · 单发（12m）"},
        {EnemyType::Elite, 8.0f, 3, 3, "volley_elite_fan_near.png", "精英扇形 · 近（8m）"},
        {EnemyType::Elite, 20.0f, 3, 3, "volley_elite_fan_far.png", "精英扇形 · 远（20m）"},
        {EnemyType::Boss, 12.0f, 16, 8, "volley_boss_ring.png", "Boss 环形（12m）"},
    };

    const int savedLevel = mGame->levelIndex();
    bool ok = true;
    for (const VolleyCase& c : cases) {
        mGame->chooseLevel(1);   // 实验室场地，远距离机位不会被楼体挡住
        mGame->debugEnableRooms(false);
        mGame->debugSetSpawning(false);
        mGame->debugClearEnemies();
        mGame->debugClearBullets();
        mGame->debugClearSlots();   // V1.10.5：清空武器，避免自动开火把 12m 外的狙击体提前打死
        mGame->debugPlacePlayer(glm::vec3(0.0f, 0.0f, 12.0f), 0.0f);
        mGame->debugSpawnEnemyOfType(c.type, glm::vec3(0.0f, 0.0f, 12.0f - c.distance));
        mGame->debugReadyVolley();

        // 推进到弹丸离开身体、飞到半途（多一些帧，保证扇形/环形都展开）
        // 每帧把玩家摆回固定距离：Boss 会一边蓄力一边逼近，否则环形展开时已经贴脸、半个环在镜头外
        bool chargeShotSaved = false;
        int frames = 0;
        for (; frames < 60 * 8; ++frames) {
            if (!mGame->enemies().empty()) {
                const glm::vec3 base = mGame->enemies().front().pos;
                mGame->debugPlacePlayer(base + glm::vec3(0.0f, 0.0f, c.distance), 0.0f);
            }
            mGame->update(1.0f / 60.0f, GameInput{});
            // V1.10.5：狙击体蓄力到 60% 时留一张预警截图（瞄准线 + 地面警示环），
            // 证明“掉血之前玩家能看见威胁”，而不是只看最终弹丸。
            if (!chargeShotSaved && c.type == EnemyType::Shooter) {
                for (const Enemy& e : mGame->enemies()) {
                    if (e.alive && e.volleyCharge > 0.0f && e.volleyChargeMax > 0.0f &&
                        e.volleyCharge <= e.volleyChargeMax * 0.40f) {
                        SceneView chargeView;
                        mGame->buildScene(chargeView, false);
                        mPipeline.render(chargeView, width, height, mParams);
                        mPipeline.savePng(outDir + "/volley_shooter_charge.png");
                        chargeShotSaved = true;
                        break;
                    }
                }
            }
            if (mGame->debugBulletCount() >= c.wantBullets) {
                for (int k = 0; k < 10; ++k) mGame->update(1.0f / 60.0f, GameInput{});
                break;
            }
        }

        SceneView withBullets;
        mGame->buildScene(withBullets, false);
        const Camera cam = withBullets.camera;
        std::vector<glm::vec3> positions;
        for (const EnemyBullet& b : mGame->enemyBullets()) {
            if (b.alive) positions.push_back(b.pos);
        }
        mPipeline.render(withBullets, width, height, mParams);
        std::vector<unsigned char> pxWith;
        readAll(pxWith);
        mPipeline.savePng(outDir + "/" + c.file);

        // 同一帧、同一机位，但清掉弹幕再渲染一张，用于差分
        mGame->debugClearBullets();
        SceneView without;
        mGame->buildScene(without, false);
        without.camera = cam;
        mPipeline.render(without, width, height, mParams);
        std::vector<unsigned char> pxWithout;
        readAll(pxWithout);

        const glm::mat4 vp = cam.viewProj();
        int onScreen = 0;
        int hidden = 0;
        float minDiff = 1.0f;
        float minPx = 1.0e9f;
        for (const glm::vec3& p : positions) {
            const glm::vec4 clip = vp * glm::vec4(p, 1.0f);
            if (clip.w <= 0.05f) continue;
            const glm::vec3 ndc = glm::vec3(clip) / clip.w;
            if (std::abs(ndc.x) > 0.98f || std::abs(ndc.y) > 0.98f) continue;
            ++onScreen;
            const int cx = static_cast<int>((ndc.x * 0.5f + 0.5f) * static_cast<float>(width));
            const int cy = static_cast<int>((ndc.y * 0.5f + 0.5f) * static_cast<float>(height));
            float best = 0.0f;
            for (int dy = -5; dy <= 5; ++dy) {
                for (int dx = -5; dx <= 5; ++dx) {
                    const int x = std::clamp(cx + dx, 0, width - 1);
                    const int y = std::clamp(cy + dy, 0, height - 1);
                    const size_t idx = (static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)) * 4u;
                    const float d = luminance(&pxWith[idx]) - luminance(&pxWithout[idx]);
                    best = std::max(best, d);
                }
            }
            if (best <= 0.04f) {
                ++hidden;
            } else {
                minDiff = std::min(minDiff, best);   // 只统计可读弹丸，避免被正确遮挡的弹丸拉低读数
            }
            // 投影直径（像素）：判定是否“小到看不见”（光晕直径 = 5 × 半径）
            const float dist = glm::length(p - cam.position);
            const float pixelDiameter =
                0.20f * 5.0f / std::max(dist, 0.1f) * static_cast<float>(height) /
                (2.0f * std::tan(glm::radians(cam.fovYDeg) * 0.5f));
            minPx = std::min(minPx, pixelDiameter);
        }

        // 可见判定：朝向镜头的一侧必须有足够多弹丸可读（onScreen - hidden）
        const int visibleCount = onScreen - hidden;
        const bool visible = visibleCount >= c.minVisible;
        ok = ok && visible;
        logInfo("[弹幕截图] %s：在屏 %d/%zu 发，可读 %d 发（要求 ≥%d），最小亮度差 %.3f，光晕直径 %.1fpx，%s（%s）",
                c.label, onScreen, positions.size(), visibleCount, c.minVisible, static_cast<double>(minDiff),
                static_cast<double>(minPx < 1.0e8f ? minPx : 0.0f), visible ? "可见" : "不可见", c.file);
    }

    mGame->chooseLevel(savedLevel);
    logInfo("弹幕可见性截图%s：%s（%dx%d）", ok ? "完成" : "未通过", outDir.c_str(), width, height);
    return ok;
}

// V1.10.6：把场景 + ImGui 合成后写成 PNG。
// 顺序：场景渲染进离屏 FBO → present 到默认帧缓冲 → 叠 UI → 读后缓冲。
// 这样截图里才有 HUD / 卡片，和玩家实际看到的一致（窗口必须等于截图分辨率）。
bool App::captureUiFrame(const std::string& path, int width, int height, std::vector<unsigned char>* rgbaOut) {
    SceneView scene;
    mGame->buildScene(scene, true);   // 带手持武器：和玩家实际看到的一致（枪口火光也在这一层）
    mPipeline.render(scene, width, height, mParams);
    mPipeline.present(width, height);

    UiContext ctx;
    ctx.width = width;
    ctx.height = height;
    ctx.fps = 60.0f;
    ctx.frameMs = 16.0f;
    ctx.mouseCaptured = true;
    mUi.beginFrame();
    mUi.drawHud(*mGame, mParams, ctx, true);
    mUi.endFrame();
    mUi.clearOverlayRequests();
    glFinish();
    return readBackAndSave(path, width, height, rgbaOut);
}

// V1.10.40：读后缓冲 → 上下翻转 → 写 PNG（场景截图与菜单截图共用）
bool App::readBackAndSave(const std::string& path, int width, int height, std::vector<unsigned char>* rgbaOut) {
    std::vector<unsigned char> pixels(static_cast<size_t>(width) * static_cast<size_t>(height) * 4u, 0u);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glReadBuffer(GL_BACK);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);

    std::vector<unsigned char> flipped(pixels.size());
    const size_t stride = static_cast<size_t>(width) * 4u;
    for (int y = 0; y < height; ++y) {
        std::memcpy(&flipped[static_cast<size_t>(y) * stride],
                    &pixels[static_cast<size_t>(height - 1 - y) * stride], stride);
    }
    const bool wrote = stbi_write_png(path.c_str(), width, height, 4, flipped.data(), static_cast<int>(stride)) != 0;
    logInfo("截图已保存：%s (%dx%d)%s", path.c_str(), width, height, wrote ? "" : "【写入失败】");
    if (rgbaOut) *rgbaOut = std::move(flipped);
    return wrote;
}

// V1.10.42：四关固定机位真实游戏内截图（关卡选择卡片 / 大预览用）
// 每关：以该关起点开局 → 固定 1/60 步长推进 2.5 秒（同一套逻辑、同一颗种子）→ 同一机位渲染一帧。
bool App::exportLevelShots(const std::string& outDir, int width, int height) {
    int fbW = 0;
    int fbH = 0;
    glfwGetFramebufferSize(mWindow, &fbW, &fbH);
    if (fbW < width || fbH < height) {
        logWarn("关卡截图需要窗口不小于截图分辨率（窗口 %dx%d，要求 %dx%d）", fbW, fbH, width, height);
        return false;
    }
    std::filesystem::create_directories(outDir);
    const UiScreen saved = mScreen;
    mScreen = UiScreen::InGame;

    bool ok = true;
    const int levels = levelDefCount();
    for (int i = 0; i < levels; ++i) {
        mGame->chooseLevel(i);
        mGame->setPaused(false);
        // 缩略图要的是场景本身：清空武器槽，避免自动槽索敌开火打出粒子 / 尸体 / 伤害数字
        mGame->debugClearSlots();
        GameInput idle;   // 空输入：玩家站桩，只有敌人与场景动画在走
        for (int f = 0; f < 150; ++f) mGame->update(1.0f / 60.0f, idle);

        SceneView scene;
        mGame->buildScene(scene, false);   // 不带手持武器：关卡卡要的是场景本身
        mPipeline.render(scene, width, height, mParams);
        mPipeline.present(width, height);
        glFinish();
        char name[64];
        std::snprintf(name, sizeof(name), "/level_%d.png", i + 1);
        ok = readBackAndSave(outDir + name, width, height, nullptr) && ok;
    }
    mGame->chooseLevel(0);
    mScreen = saved;
    logInfo("关卡截图完成：%s（%d 关，%dx%d）", outDir.c_str(), levels, width, height);
    return ok;
}

// V1.10.42：同一只怪的动作序列（4 帧，固定机位、固定 1/60 步长）
// 机位受控：清场 → 只在玩家正前方 3.4 m 放一只普通怪 → 站桩不动，让它自己走过来。
// 帧 1/2 = 走路（两次不同相位，看腿部摆动），帧 3 = 起手（前倾），帧 4 = 受击（后仰 + 闪白）。
// 不改变任何玩法逻辑，只是多按几次截图；出图用于交付核对。
bool App::exportEnemyAnimShots(const std::string& outDir, int width, int height) {
    int fbW = 0;
    int fbH = 0;
    glfwGetFramebufferSize(mWindow, &fbW, &fbH);
    if (fbW < width || fbH < height) {
        logWarn("动作序列截图需要窗口不小于截图分辨率（窗口 %dx%d，要求 %dx%d）", fbW, fbH, width, height);
        return false;
    }
    std::filesystem::create_directories(outDir);
    const UiScreen saved = mScreen;
    mScreen = UiScreen::InGame;
    mGame->chooseLevel(0);
    mGame->setPaused(false);

    // 受控舞台：停刷怪、清场，只留一只正前方 3.4 m 的普通怪（朝向玩家）
    // 同时只留手动槽的步枪——自动槽会自动索敌开火，把受拍的那只怪打死
    mGame->debugSetSpawning(false);
    mGame->debugClearEnemies();
    mGame->debugClearSlots();
    mGame->debugEquipWeapon(0, WeaponId::Rifle, 0);
    const glm::vec3 playerPos = mGame->player().pos;
    const glm::vec3 enemyPos = playerPos + glm::vec3(0.0f, 0.0f, -3.4f);
    mGame->debugPlacePlayer(playerPos, 0.0f);
    mGame->debugSpawnEnemyOfType(EnemyType::Grunt, enemyPos);
    mGame->debugFinishSpawnAnims();
    mGame->debugFaceEnemiesToPlayer();

    GameInput idle;   // 玩家站桩，镜头不动
    bool ok = true;

    auto shootFrame = [&](int index) {
        const glm::vec4 ap = mGame->debugEnemyAnim(0);
        const glm::vec3 ep = mGame->debugEnemyPos(0);
        logInfo("[anim] frame %d：敌人存活 %d，敌人 (%.2f, %.2f)，anim(%.2f, %.2f, %.2f, %.0f)", index,
                mGame->debugEnemiesAlive(), ep.x, ep.z, ap.x, ap.y, ap.z, ap.w);
        SceneView scene;
        mGame->buildScene(scene, true);
        mPipeline.render(scene, width, height, mParams);
        mPipeline.present(width, height);
        glFinish();
        char name[64];
        std::snprintf(name, sizeof(name), "/anim_%d.png", index);
        ok = readBackAndSave(outDir + name, width, height, nullptr) && ok;
    };

    // 四帧同机位：每次拍摄前把这只怪放回玩家正前方 3.0 m（玩家 / 镜头完全不动，只有姿势在变）
    auto faceOff = [&](float dist) {
        mGame->debugPlaceEnemy(0, playerPos + glm::vec3(0.0f, 0.0f, -dist));
    };

    // 帧 1 / 帧 2：走路（相隔 26 帧 ≈ 0.43 s，相位差约 π，左右腿正好一前一后）
    for (int f = 0; f < 8; ++f) mGame->update(1.0f / 60.0f, idle);
    faceOff(3.0f);
    shootFrame(1);
    for (int f = 0; f < 26; ++f) mGame->update(1.0f / 60.0f, idle);
    faceOff(3.0f);
    shootFrame(2);

    // 继续让它走近，进入攻击距离后起手：轮询动画参数，等到前倾拉满（y >= 0.99）再拍
    for (int f = 0; f < 240 && mGame->debugEnemyAnim(0).y < 0.99f; ++f) {
        mGame->update(1.0f / 60.0f, idle);
    }
    faceOff(3.0f);
    shootFrame(3);

    // 帧 4：受击（闪白 + 后仰）——只给受击闪白，不改血量 / 不改状态机
    mGame->debugFlashEnemies(0.12f);
    mGame->update(1.0f / 60.0f, idle);
    faceOff(3.0f);
    shootFrame(4);

    mGame->debugSetSpawning(true);
    mGame->chooseLevel(0);
    mScreen = saved;
    logInfo("敌人动作序列截图完成：%s（4 帧，%dx%d）", outDir.c_str(), width, height);
    return ok;
}

// V1.10.40：主菜单类整屏截图（没有 3D 场景：清屏后只画 ImGui）
bool App::captureMenuFrame(const std::string& path, int width, int height) {
    glViewport(0, 0, width, height);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glClearColor(0.039f, 0.035f, 0.047f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    UiContext ctx;
    ctx.width = width;
    ctx.height = height;
    ctx.fps = 60.0f;
    ctx.frameMs = 16.0f;
    mUi.beginFrame();
    mMenu.draw(ctx, mParams);   // 截图模式只取画面，不处理返回的 quit / startLevel
    mUi.endFrame();
    glFinish();
    return readBackAndSave(path, width, height, nullptr);
}

// V1.10.40：三屏交付截图——主界面 / 关卡选择 / 图鉴（武器·道具·敌人三个分类）
bool App::exportMenuShots(const std::string& outDir, int width, int height) {
    std::filesystem::create_directories(outDir);
    int fbW = 0;
    int fbH = 0;
    glfwGetFramebufferSize(mWindow, &fbW, &fbH);
    if (fbW < width || fbH < height) {
        logWarn("菜单截图需要窗口不小于截图分辨率（窗口 %dx%d，要求 %dx%d），请用 --width/--height 指定", fbW, fbH,
                width, height);
        return false;
    }

    const UiScreen saved = mScreen;
    bool ok = true;

    mScreen = UiScreen::MainMenu;
    mMenu.reset();
    mMenu.setScreen(UiScreen::MainMenu);
    mMenu.skipIntro();
    ok = captureMenuFrame(outDir + "/menu_main.png", width, height) && ok;

    mMenu.setScreen(UiScreen::LevelSelect);
    mMenu.skipIntro();
    mMenu.setLevelSelected(2);   // 第三关（阳光庭院）：难度与配色都和第一关不同，便于核对选中态
    ok = captureMenuFrame(outDir + "/menu_level_select.png", width, height) && ok;

    mMenu.setScreen(UiScreen::Codex);
    mMenu.skipIntro();
    mMenu.setCodexTab(0);
    mMenu.setCodexSelected(0);
    ok = captureMenuFrame(outDir + "/menu_codex_weapons.png", width, height) && ok;
    mMenu.setCodexTab(1);
    mMenu.setCodexSelected(0);
    ok = captureMenuFrame(outDir + "/menu_codex_items.png", width, height) && ok;
    mMenu.setCodexTab(2);
    mMenu.setCodexSelected(5);
    ok = captureMenuFrame(outDir + "/menu_codex_enemies.png", width, height) && ok;

    mScreen = saved;
    mMenu.reset();
    logInfo("菜单截图完成：%s（主界面 / 选关 / 图鉴 3 分类，%dx%d）", outDir.c_str(), width, height);
    return ok;
}

// V1.10.6：交付截图——商店锁定前后 + 战斗 HUD。
bool App::exportShopShots(const std::string& outDir, int width, int height) {
    std::filesystem::create_directories(outDir);
    int fbW = 0;
    int fbH = 0;
    glfwGetFramebufferSize(mWindow, &fbW, &fbH);
    if (fbW < width || fbH < height) {
        logWarn("商店截图需要窗口不小于截图分辨率（窗口 %dx%d，要求 %dx%d），请用 --width/--height 指定", fbW, fbH,
                width, height);
        return false;
    }

    auto shoot = [&](const std::string& file, bool drawBattleHud) {
        (void)drawBattleHud;   // 商店页也要战斗 HUD 全开，统一走 captureUiFrame
        return captureUiFrame(outDir + "/" + file, width, height);
    };

    const int savedLevel = mGame->levelIndex();
    mGame->chooseLevel(1);   // 第二关（炼金实验室）：暗背景更适合看卡片与 HUD
    mGame->debugEnableRooms(false);
    mGame->debugSetSpawning(false);
    mGame->debugClearEnemies();
    mGame->debugClearBullets();

    // 攒一点货币，保证 4 张卡都能看清价格（买不起的卡会显示红价，正好做对照）
    mGame->debugAddCurrency(96);
    mGame->debugOpenShop();

    // 抽到「至少一把武器 + 至少一件道具」的货架，方便同时展示两类卡的锁
    for (int tries = 0; tries < 60; ++tries) {
        bool hasWeapon = false;
        bool hasItem = false;
        for (int i = 0; i < 4; ++i) {
            const ShopItem& it = mGame->shopItems()[i];
            if (it.kind == ShopItemKind::Weapon && !it.sold) hasWeapon = true;
            if (it.kind == ShopItemKind::Item && !it.sold) hasItem = true;
        }
        if (hasWeapon && hasItem) break;
        mGame->debugOpenShop();
    }

    bool ok = true;
    // 1) 锁定前：4 张卡都是「未锁」灰底开锁图标
    ok = shoot("shop_lock_before.png", true) && ok;

    // 2) 锁住一把武器 + 一件道具（跨回合保留）
    int lockedWeapon = -1;
    int lockedItem = -1;
    for (int i = 0; i < 4; ++i) {
        const ShopItem& it = mGame->shopItems()[i];
        if (it.sold) continue;
        if (it.kind == ShopItemKind::Weapon && lockedWeapon < 0) lockedWeapon = i;
        else if (it.kind == ShopItemKind::Item && lockedItem < 0) lockedItem = i;
    }
    if (lockedWeapon >= 0) mGame->toggleShopLock(lockedWeapon);
    if (lockedItem >= 0) mGame->toggleShopLock(lockedItem);
    ok = shoot("shop_lock_after.png", true) && ok;
    logInfo("[商店锁定截图] 锁定武器格 #%d / 道具格 #%d，货架已锁 %d 件", lockedWeapon + 1, lockedItem + 1,
            mGame->shopLockedCount());

    // 3) 战斗 HUD：货币 + 本波剩余时间（关店开下一波，倒计时走动几帧）
    mGame->continueAfterShop();
    mGame->debugSetSpawning(false);
    mGame->debugClearEnemies();
    for (int i = 0; i < 90; ++i) mGame->update(1.0f / 60.0f, GameInput{});
    ok = shoot("hud_currency_timer.png", true) && ok;

    mGame->chooseLevel(savedLevel);
    logInfo("商店 / HUD 截图%s：%s（%dx%d）", ok ? "完成" : "部分失败", outDir.c_str(), width, height);
    return ok;
}

// V1.10.7：开火瞬间截图——验证枪口闪光（用户反馈「每次发射出现一个白色方块」）。
// 固定机位、固定步长：先空转稳定画面，再按住开火，取枪口火光最强的一帧；
// 顺带对步枪 / 霰弹枪 / 轻机枪各截一张，并对准心区做「近白像素」像素断言。
bool App::exportPoisonShots(const std::string& outDir, int width, int height) {
    std::filesystem::create_directories(outDir);
    constexpr float dt = 1.0f / 60.0f;
    GameInput idle;

    mGame->chooseLevel(3);
    mGame->debugEnableRooms(false);
    mGame->debugSetSpawning(false);
    mGame->debugClearEnemies();
    mGame->debugClearSlots();
    mGame->debugPlacePlayer(glm::vec3(-12.2f, 0.0f, 2.4f), 0.0f);
    for (int i = 0; i < 61; ++i) mGame->update(dt, idle);
    const bool poisonActive = mGame->player().poisonRemaining > 9.7f;
    logInfo("[毒沼截图] 中毒状态=%s，剩余 %.2fs，生命 %.1f/%.1f", poisonActive ? "已触发" : "未触发",
            mGame->player().poisonRemaining, mGame->player().hp, mGame->player().maxHp);
    bool ok = captureUiFrame(outDir + "/poison_active.png", width, height);

    mGame->chooseLevel(3);
    mGame->debugSetSpawning(false);
    mGame->debugClearEnemies();
    mGame->debugPlacePlayer(glm::vec3(-3.6f, 0.0f, 0.0f), 0.0f);
    for (int i = 0; i < 120; ++i) mGame->update(dt, idle);
    const bool streamSafe = mGame->player().poisonRemaining <= 0.0f;
    ok = captureUiFrame(outDir + "/marsh_stream_safe.png", width, height) && ok;
    logInfo("[毒沼截图] 浅溪安全=%s", streamSafe ? "是" : "否");
    return ok && poisonActive && streamSafe;
}

bool App::exportImpactShots(const std::string& outDir, int width, int height) {
    std::filesystem::create_directories(outDir);
    constexpr float dt = 1.0f / 60.0f;
    GameInput idle;
    bool ok = true;
    const EnemyType types[] = {EnemyType::Grunt, EnemyType::Shooter, EnemyType::Bomber,
                               EnemyType::Shield, EnemyType::Elite, EnemyType::Boss};
    const char* names[] = {"grunt", "shooter", "bomber", "shield", "elite", "boss"};
    for (int i = 0; i < 6; ++i) {
        mGame->chooseLevel(0);
        mGame->debugEnableRooms(false);
        mGame->debugSetSpawning(false);
        mGame->debugClearEnemies();
        mGame->debugClearSlots();
        mGame->debugPlacePlayer(glm::vec3(0.0f, 0.0f, 12.0f), 0.0f);
        if (types[i] == EnemyType::Boss) {
            mGame->debugSpawnBossAt(glm::vec3(0.0f, 0.0f, 2.0f), false);
        } else {
            mGame->debugSpawnEnemyOfType(types[i], glm::vec3(0.0f, 0.0f, 5.0f));
        }
        mGame->debugKillAll();
        const bool hasFx = !mGame->burstParticles().empty() && !mGame->burstRings().empty();
        for (int frame = 0; frame < 8; ++frame) mGame->update(dt, idle);
        const bool saved = captureUiFrame(outDir + "/death_" + names[i] + ".png", width, height);
        ok = saved && hasFx && ok;
    }

    for (int level = 0; level < 4; ++level) {
        mGame->chooseLevel(level);
        mGame->debugEnableRooms(true);
        mGame->debugSetSpawning(false);
        mGame->debugClearSlots();
        mGame->debugStartRoom(mGame->roomTotal() - 1);
        for (int frame = 0; frame < 120; ++frame) mGame->update(dt, idle);
        bool midOk = false;
        for (const Enemy& e : mGame->enemies()) {
            if (!e.alive || e.type != EnemyType::Boss) continue;
            midOk = glm::length(glm::vec2(e.pos.x, e.pos.z)) < 0.001f && e.spawnRise > 1.7f &&
                    e.spawnRise < 2.3f && enemySpawnYOffset(e) < -0.1f;
        }
        const bool saved = captureUiFrame(outDir + "/emerge_level_" + std::to_string(level + 1) + ".png", width, height);
        ok = saved && midOk && ok;
    }
    logInfo("[强化截图] 六类死亡粒子 + 四关 Boss 出土：%s", ok ? "通过" : "失败");
    return ok;
}

bool App::exportFireShots(const std::string& outDir, int width, int height) {
    std::filesystem::create_directories(outDir);
    int fbW = 0;
    int fbH = 0;
    glfwGetFramebufferSize(mWindow, &fbW, &fbH);
    if (fbW < width || fbH < height) {
        logWarn("开火截图需要窗口不小于截图分辨率（窗口 %dx%d，要求 %dx%d），请用 --shot-res 指定", fbW, fbH, width,
                height);
        return false;
    }

    const int savedLevel = mGame->levelIndex();
    mGame->chooseLevel(1);   // 实验室（暗背景）拍开火瞬间
    mGame->debugEnableRooms(false);
    mGame->debugSetSpawning(false);
    mGame->debugClearEnemies();
    mGame->debugClearBullets();
    mGame->debugPlacePlayer(glm::vec3(0.0f, 0.0f, 2.0f), 0.0f);

    // 准心区（中心 18% 见方）近白像素统计：V1.10.7 之前那块贴在相机前的白方块能占满 99% 以上
    auto nearWhiteRatio = [&](const std::vector<unsigned char>& px) {
        int nearWhite = 0;
        int sampled = 0;
        if (px.empty()) return 1.0f;
        const int cx = width / 2;
        const int cy = height / 2;
        const int half = std::max(8, static_cast<int>(static_cast<float>(height) * 0.09f));
        for (int y = std::max(0, cy - half); y < std::min(height, cy + half); ++y) {
            for (int x = std::max(0, cx - half); x < std::min(width, cx + half); ++x) {
                const size_t i = (static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)) * 4u;
                const int r = px[i + 0];
                const int g = px[i + 1];
                const int b = px[i + 2];
                const int mx = std::max(r, std::max(g, b));
                const int mn = std::min(r, std::min(g, b));
                const float luma = (0.299f * static_cast<float>(r) + 0.587f * static_cast<float>(g) +
                                    0.114f * static_cast<float>(b)) / 255.0f;
                if (luma > 0.82f && (mx - mn) <= 26) ++nearWhite;
                ++sampled;
            }
        }
        return sampled > 0 ? static_cast<float>(nearWhite) / static_cast<float>(sampled) : 1.0f;
    };

    struct Case {
        WeaponId id;
        const char* file;
        const char* name;
    };
    const Case cases[3] = {{WeaponId::Rifle, "fire_flash_rifle.png", "步枪"},
                           {WeaponId::Shotgun, "fire_flash_shotgun.png", "霰弹枪"},
                           {WeaponId::Grenade, "fire_flash_grenade.png", "榴弹枪"}};

    bool ok = true;
    float worstRatio = 0.0f;
    for (int c = 0; c < 3; ++c) {
        mGame->debugClearSlots();
        mGame->debugEquipWeapon(0, cases[c].id, 0);
        mGame->debugSwitchWeapon(0);
        for (int i = 0; i < 30; ++i) mGame->update(1.0f / 60.0f, GameInput{});   // 等相机 / 后坐力归位

        if (c == 0) ok = captureUiFrame(outDir + "/fire_idle.png", width, height) && ok;   // 对照：未开火

        GameInput fire;
        fire.fire = true;
        mGame->update(1.0f / 60.0f, fire);

        // 场景图断言（顺便保证没有「贴脸透明件」这类白方块）：
        // 1) 透明队列里不能有离眼睛 < 0.45m 的物件（旧版白方块在 0.30m）；
        // 2) 手持队列里要有暖色 + 低自发光的枪口火光，且没有会被压成纯白的高自发光暖色块。
        {
            SceneView probe;
            mGame->buildScene(probe, true);
            const glm::vec3 eye = mGame->debugEyePosition();
            float minDist = 1.0e9f;
            int tooClose = 0;
            for (const RenderObject& o : probe.transparent) {
                const float d = glm::length(glm::vec3(o.model[3]) - eye);
                minDist = std::min(minDist, d);
                if (d < 0.45f) ++tooClose;
            }
            int glow = 0;
            int whiteHot = 0;
            for (const RenderObject& o : probe.viewmodel) {
                const bool warm = o.color.r >= 0.9f && o.color.g <= 0.92f && o.color.b <= 0.62f;
                if (!warm) continue;
                if (o.emissive <= 0.75f) ++glow;
                else ++whiteHot;
            }
            const bool graphOk = tooClose == 0 && glow >= 1 && whiteHot == 0;
            logInfo("[开火截图] %s 场景图：贴脸透明件 %d 个（最近 %.2fm），枪口火光 %d 件，高自发光暖色块 %d 件 → %s",
                    cases[c].name, tooClose, static_cast<double>(minDist), glow, whiteHot,
                    graphOk ? "正常" : "异常");
            if (!graphOk) ok = false;
        }

        std::vector<unsigned char> px;
        ok = captureUiFrame(outDir + "/" + cases[c].file, width, height, &px) && ok;

        // 步枪再补一张连发中段（按住 30 帧），确认连发时也不会每帧糊一块
        if (c == 0) {
            for (int i = 0; i < 30; ++i) mGame->update(1.0f / 60.0f, fire);
            ok = captureUiFrame(outDir + "/fire_autoburst_rifle.png", width, height) && ok;
        }

        const float ratio = nearWhiteRatio(px);
        worstRatio = std::max(worstRatio, ratio);
        const bool pass = ratio <= 0.02f;
        logInfo("[开火截图] %s 准心区近白像素 %.2f%%（阈值 ≤2%%）→ %s", cases[c].name,
                static_cast<double>(ratio * 100.0f), pass ? "无白方块" : "仍有白方块");
        if (!pass) ok = false;
    }

    mGame->chooseLevel(savedLevel);
    logInfo("开火瞬间截图%s：%s（%dx%d，准心区近白像素最大 %.2f%%）", ok ? "完成" : "部分失败", outDir.c_str(), width,
            height, static_cast<double>(worstRatio * 100.0f));
    return ok;
}

// V1.10.39：逐把武器的第一人称特写 + 6 槽满配悬浮陈列。
// 目的：肉眼核对 8 把武器（含无人机）的贴图、握持摆位与枪口朝向，全部用既有摆位逻辑，不做任何特判。
bool App::exportWeaponShots(const std::string& outDir, int width, int height) {
    std::filesystem::create_directories(outDir);
    int fbW = 0;
    int fbH = 0;
    glfwGetFramebufferSize(mWindow, &fbW, &fbH);
    if (fbW < width || fbH < height) {
        logWarn("武器截图需要窗口不小于截图分辨率（窗口 %dx%d，要求 %dx%d）", fbW, fbH, width, height);
        return false;
    }

    const int savedLevel = mGame->levelIndex();
    mGame->chooseLevel(1);
    mGame->debugEnableRooms(false);
    mGame->debugSetSpawning(false);
    mGame->debugClearEnemies();
    mGame->debugClearBullets();
    mGame->debugPlacePlayer(glm::vec3(0.0f, 0.0f, 2.0f), 0.0f);

    const WeaponId order[kWeaponCount] = {WeaponId::Rifle,  WeaponId::Pistol, WeaponId::Shotgun, WeaponId::Laser,
                                           WeaponId::Blade,  WeaponId::Tesla,  WeaponId::Grenade, WeaponId::Drone};
    bool ok = true;
    for (int i = 0; i < kWeaponCount; ++i) {
        mGame->debugClearSlots();
        mGame->debugEquipWeapon(0, order[i], 0);
        mGame->debugSwitchWeapon(0);
        for (int f = 0; f < 24; ++f) mGame->update(1.0f / 60.0f, GameInput{});   // 待机摆动归位
        const std::string file = std::string("weapon_") + weaponAssetDef(static_cast<int>(order[i])).key + ".png";
        ok = captureUiFrame(outDir + "/" + file, width, height) && ok;
    }

    // 满槽陈列：6 个槽位全部装满，选中步枪，其余 5 把悬浮在屏幕四周
    mGame->debugClearSlots();
    for (int i = 0; i < kMaxSlots && i < kWeaponCount; ++i) mGame->debugEquipWeapon(i, order[i], i % 3);
    mGame->debugSwitchWeapon(0);
    for (int f = 0; f < 30; ++f) mGame->update(1.0f / 60.0f, GameInput{});
    ok = captureUiFrame(outDir + "/weapons_showcase.png", width, height) && ok;

    mGame->chooseLevel(savedLevel);
    logInfo("武器特写截图完成：%s（8 把 + 满槽陈列，%dx%d）", outDir.c_str(), width, height);
    return ok;
}

} // namespace kese

// —— 临时调试：把 MRT 的颜色/法线/线性深度导出为 PNG，便于定位描边问题 ——
namespace kese {
bool App::dumpDebugTextures(const std::string& outDir) {
    std::filesystem::create_directories(outDir);
    const RenderTargets& rt = mPipeline.targets();
    const int w = rt.width();
    const int h = rt.height();
    if (w <= 0) return false;

    auto save = [&](GLuint tex, const char* name, int channels, float scale, float bias) {
        std::vector<float> data(static_cast<size_t>(w) * h * 4u, 0.0f);
        glBindTexture(GL_TEXTURE_2D, tex);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_FLOAT, data.data());
        std::vector<unsigned char> out(static_cast<size_t>(w) * h * 3u);
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const size_t src = (static_cast<size_t>(y) * w + x) * 4u;
                const size_t dst = (static_cast<size_t>(h - 1 - y) * w + x) * 3u;
                for (int c = 0; c < 3; ++c) {
                    float v = data[src + c] * scale + bias;
                    if (channels == 1) v = data[src] * scale;
                    out[dst + c] = static_cast<unsigned char>(std::clamp(v, 0.0f, 1.0f) * 255.0f);
                }
            }
        }
        stbi_write_png((outDir + "/" + name).c_str(), w, h, 3, out.data(), w * 3);
    };

    save(rt.colorTex, "dbg_color.png", 4, 1.0f, 0.0f);
    save(rt.normalTex, "dbg_normal.png", 4, 0.5f, 0.5f);
    save(rt.depthTex, "dbg_depth.png", 1, 1.0f / 25.0f, 0.0f);
    save(rt.outlineTex, "dbg_outline.png", 4, 1.0f, 0.0f);
    return true;
}

// V1.10.19 预览：候选模型对比图（只出图，不改任何游戏资产 / 判定）
// 目录约定：<candDir>/<名字>/model.obj + model_texture.png；输出 <candDir>/shots/<名字>.png
// 每只都按「身高 4.60 m、脚底接地、水平居中、正面朝镜头」摆到同一个位置，
// 机位 / 光照 / 背景全部沿用第一关街区的现有场景，保证可比。
bool App::exportCandidateShots(const std::string& candDir, int width, int height) {
    std::filesystem::create_directories(candDir + "/shots");
    mGame->chooseLevel(0);
    mGame->debugEnableRooms(false);
    mGame->debugSetSpawning(false);
    mGame->debugClearEnemies();
    mGame->debugPlacePlayer(glm::vec3(0.0f, 0.0f, 2.0f), 0.0f);

    Camera cam;
    // 统一机位：比游戏内精英特写再退 2.8 m，装下 4.6 m 身高 + 前后 2 m 的纵深（透视近大远小）
    cam.position = glm::vec3(0.0f, 3.20f, -2.70f);
    const glm::vec3 aim = glm::vec3(0.0f, 2.30f, 6.0f);
    const glm::vec3 dir = glm::normalize(aim - cam.position);
    cam.yawDeg = glm::degrees(std::atan2(dir.x, -dir.z));
    cam.pitchDeg = glm::degrees(std::asin(glm::clamp(dir.y, -1.0f, 1.0f)));
    cam.fovYDeg = 50.0f;

    std::vector<std::string> names;
    for (const auto& e : std::filesystem::directory_iterator(candDir)) {
        if (e.is_directory() && std::filesystem::exists(e.path() / "model.obj")) {
            names.push_back(e.path().filename().string());
        }
    }
    std::sort(names.begin(), names.end());
    if (names.empty()) {
        logError("[候选预览] %s 下没有 <名字>/model.obj", candDir.c_str());
        return false;
    }

    bool ok = true;
    for (const std::string& name : names) {
        const std::string base = candDir + "/" + name;
        ModelData model;
        std::string err;
        if (!loadObjModel(base + "/model.obj", model, &err)) {
            logWarn("[候选预览] %s 载入失败：%s", name.c_str(), err.c_str());
            ok = false;
            continue;
        }
        std::vector<std::unique_ptr<Mesh>> meshes;
        for (const ModelMeshData& mm : model.meshes) {
            std::vector<Vertex> verts;
            verts.reserve(mm.vertices.size());
            for (const ModelVertex& mv : mm.vertices) verts.push_back({mv.pos, mv.normal, mv.uv});
            auto mesh = std::make_unique<Mesh>();
            mesh->upload(verts, mm.indices);
            meshes.push_back(std::move(mesh));
        }
        std::unique_ptr<Texture> tex;
        ImageData img;
        if (loadImageFile(base + "/model_texture.png", img)) {
            tex = std::make_unique<Texture>();
            // 与资产库一致：≤64 px 的调色板用最近邻，大图用线性
            const bool nearest = std::max(img.width, img.height) <= 64;
            if (!tex->createFromImage(img, nearest)) tex.reset();
        }

        // 统一到身高 4.60 m、脚底 y=0、水平居中，再转 180° 让本地 +Z 正面对镜头
        const glm::vec3 mn = model.boundsMin;
        const glm::vec3 mx = model.boundsMax;
        const float h = std::max(mx.y - mn.y, 1.0e-4f);
        const float s = 4.60f / h;
        glm::mat4 xf = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, 6.0f));
        xf = glm::rotate(xf, glm::radians(180.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        xf = glm::translate(xf, glm::vec3(-(mn.x + mx.x) * 0.5f, -mn.y, -(mn.z + mx.z) * 0.5f));
        xf = glm::scale(xf, glm::vec3(s));

        SceneView scene;
        mGame->buildScene(scene, false);
        scene.camera = cam;
        for (const auto& mesh : meshes) {
            if (!mesh->valid()) continue;
            RenderObject o;
            o.mesh = mesh.get();
            o.albedo = tex ? tex.get() : nullptr;
            o.model = xf;
            o.color = glm::vec4(1.0f);
            scene.opaque.push_back(o);
        }
        mPipeline.render(scene, width, height, mParams);
        const std::string out = candDir + "/shots/" + name + ".png";
        ok = mPipeline.savePng(out) && ok;
        logInfo("[候选预览] %s（%d 三角，包围盒 x[%.2f,%.2f] y[%.2f,%.2f] z[%.2f,%.2f]，缩放 %.3f）→ %s",
                name.c_str(), model.triangleCount, mn.x, mx.x, mn.y, mx.y, mn.z, mx.z, s, out.c_str());
    }
    return ok;
}
} // namespace kese
