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
};

// raise：切枪抬升（0 = 收在屏幕下方，1 = 就位）；hasModel：该武器是否成功加载了模型
ViewmodelPose planViewmodel(const WeaponSlot& slot, const WeaponDef& def, const Camera& camera, float elapsed,
                            float raise, bool hasModel, float modelYawDeg, float displayLength,
                            const glm::vec3& tint, const char* modelFile);

// V1.10.0：未使用武器在屏幕前方成弧线悬浮展示（参考图：多把武器绕视野弧排开）。
// 纯数学，可在无 GL 的自检里断言位置/朝向/数量。
struct ShowcasePose {
    bool visible = false;
    glm::vec3 pos{0.0f};
    float angleDeg = 0.0f;   // 相对视线中心的水平角（负 = 左）
    float scale = 0.7f;
    glm::mat4 transform{1.0f};
};

ShowcasePose planShowcase(int index, int count, const Camera& camera, float elapsed, float displayLength);

} // namespace kese
