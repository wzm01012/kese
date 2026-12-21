#pragma once
#include <cstdarg>
#include <cstdio>
#include <cstdlib>

namespace kese {

inline void logInfo(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    std::fputs("[信息] ", stdout);
    std::vfprintf(stdout, fmt, args);
    std::fputc('\n', stdout);
    std::fflush(stdout);
    va_end(args);
}

inline void logWarn(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    std::fputs("[警告] ", stderr);
    std::vfprintf(stderr, fmt, args);
    std::fputc('\n', stderr);
    std::fflush(stderr);
    va_end(args);
}

inline void logError(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    std::fputs("[错误] ", stderr);
    std::vfprintf(stderr, fmt, args);
    std::fputc('\n', stderr);
    std::fflush(stderr);
    va_end(args);
}

} // namespace kese
