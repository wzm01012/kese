#pragma once

namespace kese {

// 程序化音效（无 wav 资产）：初始化时合成几段单声道 PCM，运行时用多声部混音播放。
// 没有可用音频设备时 init() 返回 false，整个音频层静音，游戏逻辑不受影响。
enum class Sfx {
    Rifle,
    Cannon,
    Knife,
    Laser,      // 循环声部，由 setLaser 开关
    Hit,
    Overheat,
    Switch,
    Shotgun,    // 霰弹枪
    Tesla,      // 电磁枪
    Drone,      // 无人机
    LevelUp,    // 升级
    Alarm,      // 增援警报
    Pickup,     // 拾取经验/货币
    Count
};

class AudioSystem {
public:
    AudioSystem();
    ~AudioSystem();

    bool init();
    void shutdown();

    void play(Sfx id, float gain = 1.0f, float pitch = 1.0f);
    void setLaser(bool on);
    void setMuted(bool muted);
    bool muted() const;
    bool ready() const;

private:
    struct Impl;
    Impl* mImpl = nullptr;
};

} // namespace kese
