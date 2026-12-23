#pragma once
#include <glm/glm.hpp>
#include "game/Game.h"
#include "game/Weapon.h"

namespace kese {

// 第一人称手持武器的摆位结果（纯数学，不碰 GL，可在无上下文的自检里断言）
struct ViewmodelPose {
    int weaponId = -1;
    bool useModel = false;      // true = 用加载的 OBJ 模型；false = 回退程序化灰盒
    const char* modelFile = ""; // 资产文件名（日志/自检用）
    float modelYawDeg = 0.0f;   // 模型本地偏航（枪口朝 +Z）
    float displayLength = 0.5f; // 模型显示长度（米）
    glm::vec3 tint{1.0f};
    glm::mat4 transform{1.0f};  // 模型矩阵
    glm::vec3 base{0.0f};       // 机匣位置（世界坐标）
    glm::vec3 muzzle{0.0f};     // 枪口位置（世界坐标）
    glm::vec3 fwd{0.0f, 0.0f, -1.0f};
    glm::vec3 right{1.0f, 0.0f, 0.0f};
    glm::vec3 up{0.0f, 1.0f, 0.0f};
    float raise = 0.0f;         // 切枪抬升 0..1
    float kick = 0.0f;          // 开火后坐 0..1
    float swing = 0.0f;         // 近战挥砍 0..1
    float swingYawDeg = 0.0f;   // 近战刀身当前偏航（+52° → -52°，与 V1.9.0 前灰盒一致）
};

// raise：切枪抬升（0 = 收在屏幕下方，1 = 就位）；hasModel：该武器是否成功加载了模型
ViewmodelPose planViewmodel(const WeaponSlot& slot, const WeaponDef& def, const Camera& camera, float elapsed,
                            float raise, bool hasModel, float modelYawDeg, float displayLength,
                            const glm::vec3& tint, const char* modelFile);

// V1.10.1：悬浮武器摆位参数，全部集中在这里，真机微调只改常量。
namespace showcase {
inline constexpr float kDistance = 1.00f;      // 悬浮环到眼睛的前向距离（米）
inline constexpr float kHalfWidth = 0.84f;     // 屏幕水平半径（米，越大越贴左右边缘）
inline constexpr float kHalfHeight = 0.50f;    // 屏幕垂直半径（米，越大越贴上下边缘）
inline constexpr float kScaleMul = 0.95f;      // 单把尺寸 = 武器 displayLength × 该倍率
inline constexpr float kStartAngleDeg = -45.0f; // 第 0 把从右上开始，顺时针均分；四把落在四个角，中心留空
inline constexpr float kBobAmp = 0.015f;       // 上下漂浮振幅（米）
inline constexpr float kRollDeg = 10.0f;       // 绕自身枪管轴的轻微侧倾（不影响枪口朝向）
} // namespace showcase

// 未使用武器沿屏幕四周环形悬浮（中心留空），枪口统一朝屏幕外。
// 纯数学，可在无 GL 的自检里断言位置 / 朝向 / 枪口 / 数量。
struct ShowcasePose {
    bool visible = false;
    glm::vec3 pos{0.0f};       // 模型中心（世界坐标）
    float angleDeg = 0.0f;     // 屏幕方位角：-90 上、0 右、90 下、180 左
    float scale = 0.7f;
    glm::mat4 transform{1.0f};
    glm::vec3 fwd{0.0f, 0.0f, -1.0f};  // 枪口朝向（世界坐标，指向屏幕外）
    glm::vec3 muzzle{0.0f};            // 世界枪口位置
};

// modelYawDeg：模型本地偏航（和 WeaponAssetDef::yawDeg 一致），用于把枪口修正到 +Z
ShowcasePose planShowcase(int index, int count, const Camera& camera, float elapsed, float displayLength,
                          float modelYawDeg);

} // namespace kese
