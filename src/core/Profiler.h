#pragma once
#include <chrono>
#include <cstring>

namespace kese {

// V1.4.3：轻量帧内分阶段计时（固定槽位、无堆分配），只服务于 hitch（>100ms 帧）定位。
// 用法：每帧 frameProfiler().beginFrame()，关键阶段用 ScopedStage 包住，
// 帧末 endFrame() 拿总耗时；超过阈值时把各阶段耗时打进日志。
struct FrameStageSample {
    const char* name = nullptr;
    double ms = 0.0;
    int calls = 0;
};

class FrameProfiler {
public:
    static constexpr int kMaxStages = 20;
    using Clock = std::chrono::steady_clock;

    void beginFrame() {
        mCount = 0;
        mTotalMs = 0.0;
        mFrameStart = Clock::now();
    }

    double endFrame() {
        mTotalMs = elapsedMs(mFrameStart);
        return mTotalMs;
    }

    void add(const char* name, double ms) {
        if (!name) return;
        for (int i = 0; i < mCount; ++i) {
            if (std::strcmp(mStages[i].name, name) == 0) {
                mStages[i].ms += ms;
                ++mStages[i].calls;
                return;
            }
        }
        if (mCount < kMaxStages) {
            mStages[mCount].name = name;
            mStages[mCount].ms = ms;
            mStages[mCount].calls = 1;
            ++mCount;
        }
    }

    int count() const { return mCount; }
    const FrameStageSample& at(int i) const { return mStages[i]; }
    double totalMs() const { return mTotalMs; }
    const FrameStageSample* find(const char* name) const {
        for (int i = 0; i < mCount; ++i) {
            if (std::strcmp(mStages[i].name, name) == 0) return &mStages[i];
        }
        return nullptr;
    }
    double stageMs(const char* name) const {
        const FrameStageSample* s = find(name);
        return s ? s->ms : 0.0;
    }

    void reset() {
        mCount = 0;
        mTotalMs = 0.0;
    }

    static double elapsedMs(Clock::time_point start) {
        return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    }

private:
    FrameStageSample mStages[kMaxStages];
    int mCount = 0;
    double mTotalMs = 0.0;
    Clock::time_point mFrameStart = Clock::now();
};

inline FrameProfiler& frameProfiler() {
    static FrameProfiler profiler;
    return profiler;
}

// RAII：作用域结束把耗时累加进同名阶段（同名多段自动合并，calls 记次数）
class ScopedStage {
public:
    explicit ScopedStage(const char* name) : mName(name), mStart(FrameProfiler::Clock::now()) {}
    ~ScopedStage() {
        if (mName) frameProfiler().add(mName, FrameProfiler::elapsedMs(mStart));
    }
    ScopedStage(const ScopedStage&) = delete;
    ScopedStage& operator=(const ScopedStage&) = delete;

private:
    const char* mName = nullptr;
    FrameProfiler::Clock::time_point mStart;
};

} // namespace kese
