#include "core/Audio.h"
#include "core/Log.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <mutex>
#include <vector>

#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"

namespace kese {
namespace {

constexpr int kSampleRate = 48000;
constexpr int kVoices = 24;
constexpr float kPi = 3.14159265358979f;

struct Voice {
    int sample = -1;
    double pos = 0.0;
    float gain = 0.0f;
    float pitch = 1.0f;   // 播放速率：>1 音高上行（武器三阶音效分层）
    bool loop = false;
    bool active = false;
};

void fadeEdges(std::vector<float>& buf) {
    const int n = static_cast<int>(buf.size());
    const int fade = std::min(n / 8, kSampleRate / 200);   // 最多 5ms
    for (int i = 0; i < fade; ++i) {
        const float k = static_cast<float>(i) / static_cast<float>(fade);
        buf[static_cast<size_t>(i)] *= k;
        buf[static_cast<size_t>(n - 1 - i)] *= k;
    }
}

// 噪声撞击 + 低频砰：步枪短促、炮低沉
std::vector<float> makeImpact(float duration, float decay, float thumpHz, float thumpAmt, unsigned seed) {
    const int n = static_cast<int>(duration * kSampleRate);
    std::vector<float> out(static_cast<size_t>(n), 0.0f);
    unsigned s = seed;
    float phase = 0.0f;
    float prev = 0.0f;
    for (int i = 0; i < n; ++i) {
        s = s * 1664525u + 1013904223u;
        const float noise = static_cast<float>((s >> 8) & 0xFFFFu) / 32768.0f - 1.0f;
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float env = std::exp(-decay * t);
        phase += 2.0f * kPi * thumpHz / static_cast<float>(kSampleRate);
        const float thump = std::sin(phase);
        // 一阶差分让噪声偏亮，听起来像枪口爆音而不是白噪声
        const float bright = noise - prev * 0.6f;
        prev = noise;
        out[static_cast<size_t>(i)] = (bright * 0.55f + thump * thumpAmt) * env;
    }
    fadeEdges(out);
    return out;
}

// 刀：噪声 + 快速包络，带一点高频扫过感
std::vector<float> makeSwing() {
    const int n = static_cast<int>(0.20f * kSampleRate);
    std::vector<float> out(static_cast<size_t>(n), 0.0f);
    unsigned s = 0x5EED1234u;
    float prev = 0.0f;
    for (int i = 0; i < n; ++i) {
        s = s * 1664525u + 1013904223u;
        const float noise = static_cast<float>((s >> 8) & 0xFFFFu) / 32768.0f - 1.0f;
        const float t = static_cast<float>(i) / static_cast<float>(n);
        const float env = std::sin(kPi * std::pow(t, 0.65f));
        const float bright = noise - prev * 0.92f;
        prev = noise;
        out[static_cast<size_t>(i)] = bright * env * 0.9f;
    }
    fadeEdges(out);
    return out;
}

// 激光：0.5 s 无缝循环（频率都是 2 Hz 的整数倍），带轻微颤音
std::vector<float> makeLaserLoop() {
    const float duration = 0.5f;
    const int n = static_cast<int>(duration * kSampleRate);
    std::vector<float> out(static_cast<size_t>(n), 0.0f);
    for (int i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float tremolo = 0.82f + 0.18f * std::sin(2.0f * kPi * 6.0f * t);
        const float tone = std::sin(2.0f * kPi * 110.0f * t) * 0.45f +
                           std::sin(2.0f * kPi * 220.0f * t) * 0.28f +
                           std::sin(2.0f * kPi * 330.0f * t) * 0.12f;
        out[static_cast<size_t>(i)] = tone * tremolo;
    }
    return out;
}

// 过热：下行的蜂鸣
std::vector<float> makeOverheat() {
    const int n = static_cast<int>(0.35f * kSampleRate);
    std::vector<float> out(static_cast<size_t>(n), 0.0f);
    float phase = 0.0f;
    for (int i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float u = static_cast<float>(i) / static_cast<float>(n);
        const float freq = 620.0f - 380.0f * u;
        phase += 2.0f * kPi * freq / static_cast<float>(kSampleRate);
        const float square = std::sin(phase) >= 0.0f ? 1.0f : -1.0f;
        out[static_cast<size_t>(i)] = square * 0.18f * (1.0f - u) * std::min(1.0f, t * 200.0f);
    }
    fadeEdges(out);
    return out;
}

// 换枪：两下轻响
std::vector<float> makeClick() {
    const int n = static_cast<int>(0.09f * kSampleRate);
    std::vector<float> out(static_cast<size_t>(n), 0.0f);
    unsigned s = 0xC0FFEEu;
    float phase = 0.0f;
    for (int i = 0; i < n; ++i) {
        s = s * 1664525u + 1013904223u;
        const float noise = static_cast<float>((s >> 8) & 0xFFFFu) / 32768.0f - 1.0f;
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        phase += 2.0f * kPi * 900.0f / static_cast<float>(kSampleRate);
        const float env = std::exp(-55.0f * t);
        out[static_cast<size_t>(i)] = (noise * 0.5f + std::sin(phase) * 0.4f) * env;
    }
    fadeEdges(out);
    return out;
}

// 命中：极短的高频 tick
std::vector<float> makeHitTick() {
    const int n = static_cast<int>(0.045f * kSampleRate);
    std::vector<float> out(static_cast<size_t>(n), 0.0f);
    for (int i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float env = std::exp(-90.0f * t);
        out[static_cast<size_t>(i)] = std::sin(2.0f * kPi * 1450.0f * t) * env * 0.55f;
    }
    fadeEdges(out);
    return out;
}

// 电磁枪：60 Hz 调制的锯齿噪声，像电弧放电
std::vector<float> makeBuzz() {
    const int n = static_cast<int>(0.16f * kSampleRate);
    std::vector<float> out(static_cast<size_t>(n), 0.0f);
    unsigned s = 0x7E51Au;
    float prev = 0.0f;
    for (int i = 0; i < n; ++i) {
        s = s * 1664525u + 1013904223u;
        const float noise = static_cast<float>((s >> 8) & 0xFFFFu) / 32768.0f - 1.0f;
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float mod = std::sin(2.0f * kPi * 60.0f * t) > 0.0f ? 1.0f : 0.25f;
        const float bright = noise - prev * 0.85f;
        prev = noise;
        const float env = std::exp(-16.0f * t) * std::min(1.0f, t * 400.0f);
        out[static_cast<size_t>(i)] = bright * mod * env * 0.7f;
    }
    fadeEdges(out);
    return out;
}

// 升级：上行的三音提示
std::vector<float> makeChime() {
    const int n = static_cast<int>(0.45f * kSampleRate);
    std::vector<float> out(static_cast<size_t>(n), 0.0f);
    const float notes[3] = {523.25f, 659.25f, 880.0f};
    for (int k = 0; k < 3; ++k) {
        const int start = static_cast<int>(static_cast<float>(k) * 0.10f * static_cast<float>(kSampleRate));
        const int len = static_cast<int>(0.30f * static_cast<float>(kSampleRate));
        for (int i = 0; i < len && start + i < n; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
            const float env = std::exp(-9.0f * t) * std::min(1.0f, t * 250.0f);
            out[static_cast<size_t>(start + i)] += std::sin(2.0f * kPi * notes[k] * t) * env * 0.32f;
        }
    }
    fadeEdges(out);
    return out;
}

// 拾取：上行两音（880 → 1320 Hz），短促清脆
std::vector<float> makePickup() {
    const int n = static_cast<int>(0.12f * kSampleRate);
    std::vector<float> out(static_cast<size_t>(n), 0.0f);
    for (int i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float freq = (t < 0.045f) ? 880.0f : 1320.0f;
        const float env = std::exp(-26.0f * t) * std::min(1.0f, t * 900.0f);
        out[static_cast<size_t>(i)] = std::sin(2.0f * kPi * freq * t) * env * 0.30f;
    }
    fadeEdges(out);
    return out;
}

// 增援警报：两声下行方波
std::vector<float> makeAlarm() {
    const int n = static_cast<int>(0.55f * kSampleRate);
    std::vector<float> out(static_cast<size_t>(n), 0.0f);
    float phase = 0.0f;
    for (int i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float u = static_cast<float>(i) / static_cast<float>(n);
        const float freq = (std::fmod(t, 0.27f) < 0.135f) ? 760.0f : 520.0f;
        phase += 2.0f * kPi * freq / static_cast<float>(kSampleRate);
        const float square = std::sin(phase) >= 0.0f ? 1.0f : -1.0f;
        out[static_cast<size_t>(i)] = square * 0.16f * (1.0f - u) * std::min(1.0f, t * 300.0f);
    }
    fadeEdges(out);
    return out;
}

} // namespace

struct AudioSystem::Impl {
    ma_device device{};
    bool ready = false;
    bool muted = false;
    std::array<Voice, kVoices> voices{};
    std::array<std::vector<float>, static_cast<size_t>(Sfx::Count)> samples;
    std::mutex mutex;

    static void dataCallback(ma_device* device, void* output, const void* input, ma_uint32 frameCount) {
        (void)input;
        auto* impl = static_cast<Impl*>(device->pUserData);
        if (!impl) {
            std::memset(output, 0, sizeof(float) * frameCount);
            return;
        }
        impl->mix(static_cast<float*>(output), frameCount);
    }

    void mix(float* out, unsigned int frames) {
        std::memset(out, 0, sizeof(float) * frames);
        std::lock_guard<std::mutex> lock(mutex);
        for (Voice& v : voices) {
            if (!v.active || v.sample < 0) continue;
            const std::vector<float>& buf = samples[static_cast<size_t>(v.sample)];
            const int n = static_cast<int>(buf.size());
            if (n < 2) {
                v.active = false;
                continue;
            }
            for (unsigned int i = 0; i < frames; ++i) {
                if (!v.active) break;
                const int idx = static_cast<int>(v.pos);
                const float frac = static_cast<float>(v.pos - idx);
                const float a = buf[static_cast<size_t>(idx)];
                const float b = buf[static_cast<size_t>(idx + 1 < n ? idx + 1 : idx)];
                out[i] += (a + (b - a) * frac) * v.gain;
                v.pos += static_cast<double>(v.pitch);
                if (v.pos >= static_cast<double>(n - 1)) {
                    if (v.loop) {
                        v.pos = 0.0;
                    } else {
                        v.active = false;
                    }
                }
            }
        }
        for (unsigned int i = 0; i < frames; ++i) {
            out[i] = std::clamp(out[i], -1.0f, 1.0f);
        }
    }
};

AudioSystem::AudioSystem() = default;

AudioSystem::~AudioSystem() {
    shutdown();
}

bool AudioSystem::init() {
    if (mImpl) return mImpl->ready;

    auto* impl = new Impl();
    mImpl = impl;

    impl->samples[static_cast<size_t>(Sfx::Rifle)] = makeImpact(0.10f, 48.0f, 130.0f, 0.55f, 0x1234u);
    impl->samples[static_cast<size_t>(Sfx::Cannon)] = makeImpact(0.45f, 8.5f, 52.0f, 0.95f, 0x9876u);
    impl->samples[static_cast<size_t>(Sfx::Knife)] = makeSwing();
    impl->samples[static_cast<size_t>(Sfx::Laser)] = makeLaserLoop();
    impl->samples[static_cast<size_t>(Sfx::Hit)] = makeHitTick();
    impl->samples[static_cast<size_t>(Sfx::Overheat)] = makeOverheat();
    impl->samples[static_cast<size_t>(Sfx::Switch)] = makeClick();
    impl->samples[static_cast<size_t>(Sfx::Shotgun)] = makeImpact(0.22f, 20.0f, 95.0f, 0.80f, 0x2468u);
    impl->samples[static_cast<size_t>(Sfx::Tesla)] = makeBuzz();
    impl->samples[static_cast<size_t>(Sfx::Drone)] = makeImpact(0.07f, 88.0f, 420.0f, 0.30f, 0x1357u);
    impl->samples[static_cast<size_t>(Sfx::LevelUp)] = makeChime();
    impl->samples[static_cast<size_t>(Sfx::Alarm)] = makeAlarm();
    impl->samples[static_cast<size_t>(Sfx::Pickup)] = makePickup();

    ma_device_config config = ma_device_config_init(ma_device_type_playback);
    config.playback.format = ma_format_f32;
    config.playback.channels = 1;
    config.sampleRate = kSampleRate;
    config.dataCallback = Impl::dataCallback;
    config.pUserData = impl;

    if (ma_device_init(nullptr, &config, &impl->device) != MA_SUCCESS) {
        logWarn("音频设备不可用，本次运行静音（武器手感仍由射速/后坐力/FX 体现）");
        impl->ready = false;
        return false;
    }
    if (ma_device_start(&impl->device) != MA_SUCCESS) {
        logWarn("音频设备启动失败，本次运行静音");
        ma_device_uninit(&impl->device);
        impl->ready = false;
        return false;
    }
    impl->ready = true;
    logInfo("音频就绪：%d Hz 单声道程序化音效（8 把武器 + 命中/过热/升级/警报）", kSampleRate);
    return true;
}

void AudioSystem::shutdown() {
    if (!mImpl) return;
    if (mImpl->ready) {
        ma_device_uninit(&mImpl->device);
        mImpl->ready = false;
    }
    delete mImpl;
    mImpl = nullptr;
}

void AudioSystem::play(Sfx id, float gain, float pitch) {
    if (!mImpl || !mImpl->ready || mImpl->muted) return;
    const int si = static_cast<int>(id);
    if (si < 0 || si >= static_cast<int>(Sfx::Count)) return;
    if (mImpl->samples[static_cast<size_t>(si)].empty()) return;

    std::lock_guard<std::mutex> lock(mImpl->mutex);
    for (Voice& v : mImpl->voices) {
        if (!v.active && !v.loop) {
            v = Voice{};
            v.sample = si;
            v.gain = gain;
            v.pitch = std::clamp(pitch, 0.5f, 2.0f);
            v.active = true;
            return;
        }
    }
    // 声部满了：抢占一个非循环声部，保证近战/射击反馈不丢
    for (Voice& v : mImpl->voices) {
        if (!v.loop) {
            v = Voice{};
            v.sample = si;
            v.gain = gain;
            v.pitch = std::clamp(pitch, 0.5f, 2.0f);
            v.active = true;
            return;
        }
    }
}

void AudioSystem::setLaser(bool on) {
    if (!mImpl || !mImpl->ready) return;
    if (mImpl->muted) on = false;
    std::lock_guard<std::mutex> lock(mImpl->mutex);
    Voice& v = mImpl->voices[0];   // 0 号声部固定给激光循环
    v.loop = true;
    if (on) {
        if (!v.active) {
            v.active = true;
            v.sample = static_cast<int>(Sfx::Laser);
            v.pos = 0.0;
            v.gain = 0.22f;
        }
    } else {
        v.active = false;
        v.gain = 0.0f;
    }
}

void AudioSystem::setMuted(bool muted) {
    if (!mImpl) return;
    mImpl->muted = muted;
    if (muted) setLaser(false);
}

bool AudioSystem::muted() const { return mImpl ? mImpl->muted : true; }

bool AudioSystem::ready() const { return mImpl ? mImpl->ready : false; }

} // namespace kese
