#include "app/App.h"
#include "core/Log.h"
#include "verify/Verify.h"

#include <cstdlib>
#include <cstring>
#include <string>

namespace {

void printUsage() {
    std::printf(
        "V0 灰盒 demo（默认无参数直接进 60 秒可玩 demo）\n"
        "  --verify              只跑逻辑层验收自检（不开窗口）\n"
        "  --stability <秒>      自动交战稳定性测试（含内存采样）\n"
        "  --shot <目录>         导出 3/5/10m × flat/toon 的 1080p 固定机位对比图\n"
        "  --shot-res <WxH>      截图分辨率（默认 1920x1080，用于跨分辨率回归）\n"
        "  --width/--height      窗口尺寸（默认 1280x720）\n"
        "  --panel               启动时打开参数面板\n");
}

} // namespace

int main(int argc, char** argv) {
    bool verify = false;
    bool screenshotMode = false;
    bool panelOpen = false;
    bool noShadows = false;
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
        } else if (arg == "--help" || arg == "-h") {
            printUsage();
            return 0;
        }
    }

    if (verify) {
        return kese::runVerify();
    }

    kese::App app;

    if (screenshotMode) {
        if (!app.init(640, 360, "kese v0 capture", true)) return 2;
        if (noShadows) app.params().shadows = false;
        const bool ok = app.exportCompareSequence(shotDir, shotWidth, shotHeight);
        app.shutdown();
        return ok ? 0 : 1;
    }

    const char* title = "V0 灰盒 · 第一人称射击 Roguelite";
    const bool hiddenWindow = stabilitySeconds > 0.0f;   // 稳定性测试开隐藏窗口，渲染路径不变
    if (!app.init(width, height, title, hiddenWindow)) return 2;
    app.setPanelOpen(panelOpen);
    if (noShadows) {
        app.params().shadows = false;
        kese::logInfo("已按命令行关闭阴影（调试）");
    }

    kese::logInfo("V0 灰盒启动完成：30x20m 房间 / 4 把武器（步枪·炮·刀·激光枪）/ 3 个假人 / 60 秒 demo");
    kese::logInfo("当前为软件渲染（Mesa llvmpipe），帧率不代表真机；画面正确性与逻辑可在本环境验收");

    int code = 0;
    if (stabilitySeconds > 0.0f) {
        code = app.runStability(stabilitySeconds);
    } else {
        code = app.runDemo();
    }
    app.shutdown();
    return code;
}
