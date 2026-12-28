#include "app/App.h"
#include "core/Log.h"
#include "verify/Verify.h"

#include <cstdlib>
#include <cstring>
#include <string>

namespace {

void printUsage() {
    std::printf(
        "kese V1（默认无参数直接进入正式循环：启动先选关（街区十字路口 / 废弃实验区 / 阳光庭院 / 雾沼湿地），"
        "一关 10 波 / 波次倒计时与掉落，阵亡或通关结束）\n"
        "  --verify              只跑逻辑层验收自检（不开窗口，129 项）\n"
        "  --stability <秒>      自动交战稳定性测试（含内存采样）\n"
        "  --shot <目录>         导出 3/5/10m × flat/toon 的 1080p 固定机位对比图\n"
        "  --shot-map <目录>     导出第一关街区的俯瞰 / 街道实景 / 转角店铺跑图截图\n"
        "  --shot-enemies <目录> 导出六类敌人模型特写 + 四关实景（主题配色）\n"
        "  --shot-elite <目录>   导出精英分模型截图：四关近景 + 正面构图 + 战斗构图\n"
        "  --shot-boss <目录>    导出首领四关换本体截图：四关近景 + 正面构图 + 战斗构图\n"
        "  --shot-corpse <目录>  导出尸体箱体同机位截图 + 「白色物件」核对图\n"
        "  --shot-atmosphere <目录> 导出第一关黄昏氛围同机位对比图（关 / 开各 2 张）\n"
        "  --shot-floor <目录>   导出四关地板掠射机位截图（查叠面 z-fighting）\n"
        "  --shot-candidates <目录> 预览候选模型：每只按统一机位 / 身高 4.60 m 渲一张（只出图，不改资产）\n"
        "  --shot-volley <目录>  导出精英 / Boss 弹幕可见性截图，并做像素差分自检\n"
        "  --shot-shop <目录>    导出商店锁定前 / 后与战斗 HUD 截图（含 UI，窗口=截图分辨率）\n"
        "  --shot-fire <目录>    导出开火瞬间截图并断言准心区无白色方块（含 UI，窗口=截图分辨率）\n"
        "  --shot-weapons <目录> 导出 8 把武器第一人称特写 + 6 槽满配悬浮陈列（含 UI）\n"
        "  --shot-menu <目录>    导出主界面 / 关卡选择 / 图鉴（武器·道具·敌人）三屏截图（含 UI）\n"
        "  --shot-levels <目录>  导出四关固定机位真实游戏内截图（选关卡片用的 level_1..4.png）\n"
        "  --shot-anim <目录>    导出同一只怪的动作序列 4 帧（核对走路/攻击/受击）\n"
        "  --shot-poison <目录> 导出第四关毒沼中毒视角 + 浅溪安全对照（含 UI）\n"
        "  --shot-impact <目录> 导出六类怪死亡粒子 + 四关 Boss 中心出土（含 UI）\n"
        "  --shot-res <WxH>      截图分辨率（默认 1920x1080，用于跨分辨率回归）\n"
        "  --width/--height      窗口尺寸（默认 1280x720）\n"
        "  --panel               启动时打开参数面板\n"
        "  --safe                兼容渲染：跳过 MRT/描边/FXAA/色阶，直接画到窗口（黑屏时用）\n"
        "  --lowfx               画质降级：关软阴影 / bloom / 环境浮尘（软渲染卡顿时用）\n"
        "  --gl-info             只导出显卡/OpenGL 信息到 kese_v0.log 后退出\n");
}

} // namespace

int main(int argc, char** argv) {
    bool verify = false;
    bool screenshotMode = false;
    bool mapShotMode = false;
    bool volleyShotMode = false;
    bool shopShotMode = false;
    bool fireShotMode = false;
    bool weaponShotMode = false;
    bool menuShotMode = false;   // V1.10.40：主界面 / 选关 / 图鉴三屏截图
    bool levelShotMode = false;  // V1.10.42：四关固定机位截图
    bool animShotMode = false;   // V1.10.42：敌人动作序列截图
    bool poisonShotMode = false;
    bool impactShotMode = false;
    bool enemyShotMode = false;
    bool candShotMode = false;   // V1.10.19 预览：候选模型对比图（不改游戏内守卫）
    bool eliteShotMode = false;  // V1.10.22：精英分模型（Mech / Giant）交付截图
    bool bossShotMode = false;   // V1.10.23：首领四关换本体的交付截图
    bool corpseShotMode = false; // V1.10.28：尸体箱体 + 白色物件核对截图
    bool atmosphereShotMode = false; // V1.10.29：第一关黄昏氛围对比截图
    bool floorShotMode = false;      // V1.10.35：四关地板掠射截图
    bool panelOpen = false;
    bool noShadows = false;
    bool safeRender = false;
    bool lowFx = false;   // V1.10.39：关闭软阴影 / bloom / 环境浮尘，回到 V1.10.38 观感（软渲染卡顿时用）
    bool glInfo = false;
    std::string shotDir = "screenshots";
    float stabilitySeconds = 0.0f;
    int width = 1280;
    int height = 720;
    int shotWidth = 1920;
    int shotHeight = 1080;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--verify") {
            verify = true;
        } else if (arg == "--shot" && i + 1 < argc) {
            screenshotMode = true;
            shotDir = argv[++i];
        } else if (arg == "--shot-map" && i + 1 < argc) {
            mapShotMode = true;
            shotDir = argv[++i];
        } else if (arg == "--shot-volley" && i + 1 < argc) {
            volleyShotMode = true;
            shotDir = argv[++i];
        } else if (arg == "--shot-shop" && i + 1 < argc) {
            shopShotMode = true;
            shotDir = argv[++i];
        } else if (arg == "--shot-fire" && i + 1 < argc) {
            fireShotMode = true;
            shotDir = argv[++i];
        } else if (arg == "--shot-weapons" && i + 1 < argc) {
            weaponShotMode = true;
            shotDir = argv[++i];
        } else if (arg == "--shot-menu" && i + 1 < argc) {
            menuShotMode = true;
            shotDir = argv[++i];
        } else if (arg == "--shot-levels" && i + 1 < argc) {
            levelShotMode = true;
            shotDir = argv[++i];
        } else if (arg == "--shot-anim" && i + 1 < argc) {
            animShotMode = true;
            shotDir = argv[++i];
        } else if (arg == "--shot-poison" && i + 1 < argc) {
            poisonShotMode = true;
            shotDir = argv[++i];
        } else if (arg == "--shot-impact" && i + 1 < argc) {
            impactShotMode = true;
            shotDir = argv[++i];
        } else if (arg == "--shot-enemies" && i + 1 < argc) {
            enemyShotMode = true;
            shotDir = argv[++i];
        } else if (arg == "--shot-candidates" && i + 1 < argc) {
            candShotMode = true;
            shotDir = argv[++i];
        } else if (arg == "--shot-elite" && i + 1 < argc) {
            eliteShotMode = true;
            shotDir = argv[++i];
        } else if (arg == "--shot-boss" && i + 1 < argc) {
            bossShotMode = true;
            shotDir = argv[++i];
        } else if (arg == "--shot-corpse" && i + 1 < argc) {
            corpseShotMode = true;
            shotDir = argv[++i];
        } else if (arg == "--shot-atmosphere" && i + 1 < argc) {
            atmosphereShotMode = true;
            shotDir = argv[++i];
        } else if (arg == "--shot-floor" && i + 1 < argc) {
            floorShotMode = true;
            shotDir = argv[++i];
        } else if (arg == "--shot-res" && i + 1 < argc) {
            const char* spec = argv[++i];
            int w = 0;
            int h = 0;
            if (std::sscanf(spec, "%dx%d", &w, &h) == 2 && w > 0 && h > 0) {
                shotWidth = w;
                shotHeight = h;
            } else {
                std::printf("--shot-res 需要 WxH，例如 2560x1440\n");
                return 2;
            }
        } else if (arg == "--stability" && i + 1 < argc) {
            stabilitySeconds = static_cast<float>(std::atof(argv[++i]));
        } else if (arg == "--width" && i + 1 < argc) {
            width = std::atoi(argv[++i]);
        } else if (arg == "--height" && i + 1 < argc) {
            height = std::atoi(argv[++i]);
        } else if (arg == "--panel") {
            panelOpen = true;
        } else if (arg == "--no-shadows") {
            noShadows = true;
        } else if (arg == "--safe") {
            safeRender = true;
        } else if (arg == "--lowfx") {
            lowFx = true;
        } else if (arg == "--gl-info") {
            glInfo = true;
        } else if (arg == "--help" || arg == "-h") {
            printUsage();
            return 0;
        }
    }

    if (verify) {
        return kese::runVerify();
    }

    kese::App app;
    app.params().safeRender = safeRender;
    if (lowFx) {
        app.params().softShadows = false;
        app.params().bloom = false;
        app.params().ambientFx = false;
        app.params().enemyAnim = false;   // V1.10.42：低画质下敌人回静态模型
    }
    app.setGlInfoOnly(glInfo);

    if (screenshotMode || mapShotMode || volleyShotMode || shopShotMode || fireShotMode || weaponShotMode || poisonShotMode || impactShotMode || enemyShotMode ||
        candShotMode || eliteShotMode || bossShotMode || corpseShotMode || atmosphereShotMode || floorShotMode || menuShotMode || levelShotMode || animShotMode) {
        // 商店 / 开火 / 街区跑图 / 精英交付截图要把 UI 合成进图，窗口必须等于截图分辨率
        const bool needsWindowMatch =
            shopShotMode || fireShotMode || weaponShotMode || poisonShotMode || impactShotMode || mapShotMode || eliteShotMode || bossShotMode || corpseShotMode ||
            atmosphereShotMode || floorShotMode || menuShotMode || levelShotMode || animShotMode;
        const int capW = needsWindowMatch ? shotWidth : 640;
        const int capH = needsWindowMatch ? shotHeight : 360;
        if (!app.init(capW, capH, "kese v0 capture", true)) return 2;
        if (app.glInfoOnly()) {
            app.shutdown();
            return 0;
        }
        if (noShadows) app.params().shadows = false;
        if (lowFx) kese::logInfo("画质降级（--lowfx）：软阴影 / bloom / 环境浮尘已关闭");
        bool ok = true;
        if (shopShotMode) {
            ok = app.exportShopShots(shotDir, shotWidth, shotHeight);
        } else if (menuShotMode) {
            ok = app.exportMenuShots(shotDir, shotWidth, shotHeight);
        } else if (levelShotMode) {
            ok = app.exportLevelShots(shotDir, shotWidth, shotHeight);
        } else if (animShotMode) {
            ok = app.exportEnemyAnimShots(shotDir, shotWidth, shotHeight);
        } else if (fireShotMode) {
            ok = app.exportFireShots(shotDir, shotWidth, shotHeight);
        } else if (weaponShotMode) {
            ok = app.exportWeaponShots(shotDir, shotWidth, shotHeight);
        } else if (poisonShotMode) {
            ok = app.exportPoisonShots(shotDir, shotWidth, shotHeight);
        } else if (impactShotMode) {
            ok = app.exportImpactShots(shotDir, shotWidth, shotHeight);
        } else if (volleyShotMode) {
            ok = app.exportVolleyShots(shotDir, shotWidth, shotHeight);
        } else if (mapShotMode) {
            ok = app.exportMapShots(shotDir, shotWidth, shotHeight);
        } else if (candShotMode) {
            ok = app.exportCandidateShots(shotDir, shotWidth, shotHeight);
        } else if (eliteShotMode) {
            ok = app.exportEliteShots(shotDir, shotWidth, shotHeight);
        } else if (bossShotMode) {
            ok = app.exportBossShots(shotDir, shotWidth, shotHeight);
        } else if (corpseShotMode) {
            ok = app.exportCorpseShots(shotDir, shotWidth, shotHeight);
        } else if (atmosphereShotMode) {
            ok = app.exportAtmosphereShots(shotDir, shotWidth, shotHeight);
        } else if (floorShotMode) {
            ok = app.exportFloorShots(shotDir, shotWidth, shotHeight);
        } else if (enemyShotMode) {
            ok = app.exportEnemyShots(shotDir, shotWidth, shotHeight);
        } else {
            ok = app.exportCompareSequence(shotDir, shotWidth, shotHeight);
        }
        app.shutdown();
        return ok ? 0 : 1;
    }

    const char* title = "kese · 枪火回廊 Gunfire Corridor · 第一人称射击 Roguelite";   // V1.10.42 游戏名
    const bool hiddenWindow = stabilitySeconds > 0.0f;   // 稳定性测试开隐藏窗口，渲染路径不变
    if (!app.init(width, height, title, hiddenWindow)) return 2;
    if (app.glInfoOnly()) {
        app.shutdown();
        return 0;
    }
    app.setPanelOpen(panelOpen);
    if (noShadows) {
        app.params().shadows = false;
        kese::logInfo("已按命令行关闭阴影（调试）");
    }
    if (safeRender) kese::logInfo("兼容渲染（--safe）已启用：跳过 MRT/描边/FXAA/色阶");
    if (lowFx) kese::logInfo("画质降级（--lowfx）：软阴影 / bloom / 环境浮尘已关闭（回到 V1.10.38 观感）");

    kese::logInfo("V1.10.22 循环启动完成：精英·守卫者按关卡分模型——第一/二关 Quaternius Mech（机械守卫，CC0，4,008 三角 / 32×32 图集）、第三/四关 Quaternius Giant（巨人，CC0，3,812 三角 / 32×32 图集），两只同走 OBJ + 图集管线、同 4.60 m 档位，本体只混 12% 关卡强调色、主题色由 8 件小装饰承担；命中胶囊按各自包围盒重算，碰撞半径仍 0.84 m（1.80 m 后巷可过）；首领 8.64 m 未动");

    int code = 0;
    if (stabilitySeconds > 0.0f) {
        code = app.runStability(stabilitySeconds);
    } else {
        code = app.runDemo();
    }
    app.shutdown();
    return code;
}
