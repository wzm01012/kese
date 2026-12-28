#pragma once
#include <memory>
#include <string>
#include <vector>
#include "core/Audio.h"
#include "core/Input.h"
#include "core/Params.h"
#include "game/Game.h"
#include "game/AssetLibrary.h"
#include "game/StatIcons.h"
#include "game/Room.h"
#include "gfx/GLCommon.h"
#include "gfx/Pipeline.h"
#include "gfx/Texture.h"
#include "ui/Menu.h"
#include "ui/Ui.h"

namespace kese {

class App {
public:
    bool init(int width, int height, const char* title, bool hidden);
    void shutdown();

    int runDemo();
    int runStability(float seconds);

    GameParams& params() { return mParams; }
    Room& room() { return mRoom; }
    Game& game() { return *mGame; }
    Pipeline& pipeline() { return mPipeline; }
    Ui& ui() { return mUi; }
    GLFWwindow* window() { return mWindow; }
    const std::string& assetRoot() const { return mAssetRoot; }
    Input& input() { return mInput; }

    Camera compareCamera(int distanceM) const;
    void setCompareMode(bool on, int distance);
    bool compareMode() const { return mCompareMode; }
    int compareDistance() const { return mCompareDistance; }
    void setPanelOpen(bool open) { mPanelOpen = open; }
    bool panelOpen() const { return mPanelOpen; }

    // --gl-info：只创建上下文、导出显卡信息后退出（资源缺失时也能用）
    void setGlInfoOnly(bool on) { mGlInfoOnly = on; }
    bool glInfoOnly() const { return mGlInfoOnly; }

    void renderFrame(int width, int height);
    bool saveScreenshot(const std::string& path);
    bool exportCompareSequence(const std::string& outDir, int width, int height);
    // V1.10.3：新地图跑图截图（俯视 / 地面 / 木桥三个机位），用于交付验收
    bool exportMapShots(const std::string& outDir, int width, int height);
    // V1.10.4：弹幕可见性验证——固定机位 + 固定步长，同一场景渲染「有弹幕 / 无弹幕」两张图做像素差分
    bool exportVolleyShots(const std::string& outDir, int width, int height);
    // V1.10.6：商店锁定 / 战斗 HUD 交付截图（场景 + ImGui 合成，窗口必须等于截图分辨率）
    bool exportShopShots(const std::string& outDir, int width, int height);
    // V1.10.7：开火瞬间截图（枪口闪光回归验证；窗口必须等于截图分辨率）
    bool exportFireShots(const std::string& outDir, int width, int height);
    // V1.10.39：8 把武器第一人称特写 + 满槽悬浮陈列（验证贴图/摆位/枪口挂点）
    bool exportWeaponShots(const std::string& outDir, int width, int height);
    // V1.10.42：四关固定机位真实游戏内截图（关卡选择卡片 / 大预览用）
    bool exportLevelShots(const std::string& outDir, int width, int height);
    // V1.10.42：同一只怪的动作序列（4 帧，固定机位、固定步长）
    bool exportEnemyAnimShots(const std::string& outDir, int width, int height);
    // V1.10.40：主界面 / 关卡选择 / 图鉴三屏交付截图（含 UI）
    bool exportMenuShots(const std::string& outDir, int width, int height);
    // 毒沼验收：含 UI 的中毒气液视角 + 浅溪安全对照
    bool exportPoisonShots(const std::string& outDir, int width, int height);
    // 六类怪配色死亡粒子 + 四关 Boss 中心出土画面
    bool exportImpactShots(const std::string& outDir, int width, int height);
    // V1.10.12：敌人模型特写（近战 / 远程 / 自爆 / 盾卫 / 精英 / 首领）+ 四关实景
    bool exportEnemyShots(const std::string& outDir, int width, int height);
    // V1.10.22：精英「守卫者」按关卡分模型的交付截图（四关近景 + 正面构图 + 战斗构图）
    bool exportEliteShots(const std::string& outDir, int width, int height);
    // V1.10.23：首领四关换本体的交付截图（四关近景 + 正面 + 战斗）
    bool exportBossShots(const std::string& outDir, int width, int height);
    // V1.10.28：尸体箱体同机位截图（四类小怪尸体 + 一只活体做尺寸参照），
    // 同时导出「近战僵尸同机位 + 身后白色物件」的核对图
    bool exportCorpseShots(const std::string& outDir, int width, int height);
    // V1.10.29：第一关黄昏氛围对比截图（固定两处机位，各拍氛围关 / 开）
    bool exportAtmosphereShots(const std::string& outDir, int width, int height);
    // V1.10.35：四关地板同机位截图（贴地掠射机位，用来查叠面 z-fighting）
    bool exportFloorShots(const std::string& outDir, int width, int height);
    // V1.10.19 预览：把候选目录里每只模型按统一机位 / 身高 4.60 m / 同一光照各渲一张
    //（只做预览，不参与游戏逻辑；候选文件不在 assets/enemies 下，暂未启用）
    bool exportCandidateShots(const std::string& candDir, int width, int height);
    bool dumpDebugTextures(const std::string& outDir);
    void rebuildRoomIfNeeded();

    int framebufferWidth() const;
    int framebufferHeight() const;

private:
    void updateFps(float dt);
    void handleGlobalKeys(const Input& input);
    // V1.10.6：把场景 + ImGui（HUD / 面板）合成后写成 PNG（截图模式共用）；
    // rgbaOut 非空时顺带返回 RGBA 像素（y 轴翻转后的最终图，便于做像素断言）
    bool captureUiFrame(const std::string& path, int width, int height, std::vector<unsigned char>* rgbaOut = nullptr);
    // V1.10.40：主菜单类整屏（无 3D 场景）的截图：清屏 → 画菜单 → 读回
    bool captureMenuFrame(const std::string& path, int width, int height);
    bool readBackAndSave(const std::string& path, int width, int height, std::vector<unsigned char>* rgbaOut);
    // V1.10.40：回主界面（暂停菜单 / 阵亡面板 / 截图流程共用）
    void gotoMainMenu();
    // V1.4.3：启动预热（字体图集/驱动管线变体/渲染目标创建）与卡顿日志
    void warmup();
    void logHitchIfNeeded(double totalMs, double cpuMs, const UiContext& ctx);

    GLFWwindow* mWindow = nullptr;
    int mWidth = 1280;
    int mHeight = 720;
    std::string mAssetRoot;

    GameParams mParams;
    Room mRoom;
    std::unique_ptr<Game> mGame;
    AssetLibrary mAssets;   // V1.9.0：武器/道具模型与图标
    Pipeline mPipeline;
    Ui mUi;
    Menu mMenu;              // V1.10.40：主界面 / 选关 / 图鉴
    Texture mLevelShots[4];  // V1.10.42：四关真实截图（选关卡片 / 大预览）
    UiScreen mScreen = UiScreen::MainMenu;
    Input mInput;
    AudioSystem mAudio;

    bool mCompareMode = false;
    int mCompareDistance = 5;
    bool mPanelOpen = false;
    bool mUiModePrev = false;   // 上一帧是否有 UI 占用鼠标（用于关闭后自动重新锁定指针）
    bool mQuitRequested = false;
    bool mUiReady = false;
    bool mGlInfoOnly = false;

    float mRoomWidthCached = 0.0f;
    float mRoomDepthCached = 0.0f;
    float mRoomHeightCached = 0.0f;
    bool mLabSceneCached = true;
    glm::vec3 mCeilingCached{-1.0f};

    float mFps = 0.0f;
    float mFrameMs = 0.0f;
    float mFpsAccum = 0.0f;
    int mFpsFrames = 0;
    double mLastTime = 0.0;
    // V1.4.3：hitch 统计（预热帧不计）
    int mFrameNo = 0;
    int mHitchLogs = 0;
    double mWorstFrameMs = 0.0;
    double mWorstCpuMs = 0.0;
};

} // namespace kese
