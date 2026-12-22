#include "core/Log.h"

#include <chrono>
#include <ctime>
#include <mutex>

#ifdef _WIN32
#  include <windows.h>
#endif

namespace kese {
namespace {

std::FILE* gFile = nullptr;
std::string gPath;
std::mutex gMutex;

const char* levelTag(int level) {
    switch (level) {
        case 0: return "信息";
        case 1: return "警告";
        default: return "错误";
    }
}

std::FILE* target(int level) { return level >= 1 ? stderr : stdout; }

#ifdef _WIN32
// MessageBoxA 在非中文代码页的系统上会把 UTF-8 中文显示成乱码，这里统一转 UTF-16 用 MessageBoxW
std::wstring utf8ToWide(const char* text) {
    if (!text) return std::wstring();
    const int len = MultiByteToWideChar(CP_UTF8, 0, text, -1, nullptr, 0);
    if (len <= 1) return std::wstring();
    std::wstring out(static_cast<size_t>(len - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text, -1, &out[0], len);
    return out;
}
#endif

void writeLine(int level, const char* fmt, va_list args) {
    char message[4096];
    std::vsnprintf(message, sizeof(message), fmt, args);

    char stamp[32] = {0};
    const auto now = std::chrono::system_clock::now();
    const std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm tmv{};
#ifdef _WIN32
    localtime_s(&tmv, &t);
#else
    localtime_r(&t, &tmv);
#endif
    std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", &tmv);

    std::lock_guard<std::mutex> lock(gMutex);
    std::fprintf(target(level), "[%s] %s\n", levelTag(level), message);
    std::fflush(target(level));
    if (gFile) {
        std::fprintf(gFile, "[%s] [%s] %s\n", stamp, levelTag(level), message);
        std::fflush(gFile);
    }
}

} // namespace

void logInit(const std::string& path) {
    std::lock_guard<std::mutex> lock(gMutex);
    if (gFile) std::fclose(gFile);
    // 追加模式：多次运行（含 --gl-info）不会覆盖上一次黑屏留下的证据
    gFile = std::fopen(path.c_str(), "ab");
    if (!gFile) {
        std::fprintf(stderr, "[警告] 无法创建日志文件：%s（仅输出到控制台）\n", path.c_str());
        std::fflush(stderr);
        gPath.clear();
        return;
    }
    gPath = path;
    // 新文件写 UTF-8 BOM，保证 Windows 记事本/VS Code 直接打开不乱码
    std::fseek(gFile, 0, SEEK_END);
    if (std::ftell(gFile) == 0) {
        const unsigned char bom[3] = {0xEF, 0xBB, 0xBF};
        std::fwrite(bom, 1, 3, gFile);
    }
    char stamp[32] = {0};
    const auto now = std::chrono::system_clock::now();
    const std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm tmv{};
#ifdef _WIN32
    localtime_s(&tmv, &t);
#else
    localtime_r(&t, &tmv);
#endif
    std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", &tmv);
    std::fprintf(gFile, "\n===== kese V0 启动 %s =====\n", stamp);
    std::fflush(gFile);
}

void logShutdown() {
    std::lock_guard<std::mutex> lock(gMutex);
    if (gFile) {
        std::fclose(gFile);
        gFile = nullptr;
    }
}

const std::string& logFilePath() { return gPath; }

void logInfo(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    writeLine(0, fmt, args);
    va_end(args);
}

void logWarn(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    writeLine(1, fmt, args);
    va_end(args);
}

void logError(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    writeLine(2, fmt, args);
    va_end(args);
}

void showFatalDialog(const char* title, const char* message) {
    logError("%s：%s", title, message);
#ifdef _WIN32
    const std::wstring wTitle = utf8ToWide(title);
    const std::wstring wMessage = utf8ToWide(message);
    MessageBoxW(nullptr, wMessage.c_str(), wTitle.c_str(),
                MB_OK | MB_ICONERROR | MB_TOPMOST | MB_SETFOREGROUND);
#else
    std::fprintf(stderr, "\n*** %s ***\n%s\n", title, message);
    std::fflush(stderr);
#endif
}

} // namespace kese
