#pragma once
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace kese {

// 日志：同时写控制台与 exe 同目录的 kese_v0.log（Windows 双击运行时通常看不到控制台）
void logInit(const std::string& path);
void logShutdown();
const std::string& logFilePath();

void logInfo(const char* fmt, ...);
void logWarn(const char* fmt, ...);
void logError(const char* fmt, ...);

// 致命错误：写日志 + Windows 弹 MessageBox，避免“黑屏无提示”
void showFatalDialog(const char* title, const char* message);

} // namespace kese
