#include "game/Viewmodel.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

namespace kese {
ViewmodelPose planViewmodel(const WeaponSlot& slot, const WeaponDef& def, const Camera& camera, float elapsed,
                            float raise, bool hasModel, float modelYawDeg, float displayLength,
                            const glm::vec3& tint, const char* modelFile) {
    ViewmodelPose pose;
    pose.weaponId = slot.weaponId;
    pose.useModel = hasModel && slot.occupied();
    pose.modelFile = modelFile ? modelFile : "";
    pose.modelYawDeg = modelYawDeg;
    pose.displayLength = displayLength;
    pose.tint = tint;
    pose.raise = glm::clamp(raise, 0.0f, 1.0f);

    // 后坐 / 挥砍强度来自槽位计时器：开火瞬间 1，随计时器回落
    const bool melee = def.kind == WeaponKind::Melee;
    pose.kick = slot.muzzleTimer > 0.0f ? 1.0f : 0.0f;
    pose.swing = melee ? glm::clamp(slot.swingTimer / 0.22f, 0.0f, 1.0f) : 0.0f;

    const glm::vec3 fwd = camera.forward();
    const glm::vec3 right = camera.right();
    const glm::vec3 up = camera.up();
    pose.fwd = fwd;
    pose.right = right;
    pose.up = up;

    // 待机摆动：缓慢上下呼吸 + 极小横向漂移（Minecraft 式手持的“活着”感）
    const float idleX = std::sin(elapsed * 1.6f) * 0.006f;
    const float idleY = std::sin(elapsed * 2.7f) * 0.005f;
    const float idleRollDeg = std::sin(elapsed * 1.1f) * 1.1f;

    glm::vec3 base;
    if (melee) {
        // V1.10.2：逐字对齐 V1.9.0 换模型前的程序化灰盒轨迹（手的位置 / 幅度 / 回位都别改）：
        // 手 = 前 0.45m、右 0.18→0.06m、下 0.19+0.10×raise；挥砍偏航 +52° → -52° 线性回位。
        const float sweep = 1.0f - pose.swing;
        base = camera.position + fwd * 0.45f + right * (0.18f - 0.12f * sweep) -
               up * (0.19f + 0.10f * pose.raise);
        pose.swingYawDeg = 52.0f - 104.0f * sweep;
    } else {
        base = camera.position + fwd * (0.58f - 0.030f * pose.kick) +
               right * (0.175f + idleX) - up * (0.155f + 0.13f * pose.raise - idleY);
    }
    pose.base = base;

    // 局部基：模型 +X→右、+Y→上、+Z→前
    glm::mat4 basis(1.0f);
    basis[0] = glm::vec4(right, 0.0f);
    basis[1] = glm::vec4(up, 0.0f);
    basis[2] = glm::vec4(fwd, 0.0f);

    const float len = melee ? 0.50f : glm::max(displayLength, 0.05f);   // 近战沿用旧灰盒 0.50m 刀长
    if (melee) pose.displayLength = len;
    // 模型归一化后长度 = 1、轴心在中心：稍微前推，让枪托留在手边、枪口朝前
    const glm::vec3 center = base + fwd * (melee ? 0.0f : 0.10f * len) + up * (melee ? 0.0f : 0.004f * pose.kick);

    glm::mat4 m = glm::translate(glm::mat4(1.0f), center);
    m = m * basis;
    if (melee) {
        // 以手为支点挥砍：先转刀身，再沿刀身方向推出 0.56×len（旧灰盒：刀心离手 0.28 / 刀长 0.50），
        // 这样刀刃扫过的弧线和“回位”节奏与旧灰盒完全一致。
        m = glm::rotate(m, glm::radians(pose.swingYawDeg), glm::vec3(0.0f, 1.0f, 0.0f));
        // 振动刀模型的长轴是本地 +Y（不是枪械的 +Z）：先绕 X 转 90° 把刀刃摆到挥砍平面，
        // 否则绕 Y 挥砍只是原地自转，看起来“僵硬”。
        m = glm::rotate(m, glm::radians(90.0f), glm::vec3(1.0f, 0.0f, 0.0f));
        m = glm::translate(m, glm::vec3(0.0f, 0.56f * len, 0.0f));   // 沿模型原长轴推出去
    } else {
        m = glm::rotate(m, glm::radians(modelYawDeg + idleRollDeg), glm::vec3(0.0f, 1.0f, 0.0f));
        m = glm::rotate(m, glm::radians(-2.5f + 3.0f * pose.kick), glm::vec3(1.0f, 0.0f, 0.0f));
        m = glm::rotate(m, glm::radians(-6.0f), glm::vec3(0.0f, 0.0f, 1.0f));   // 轻微内倾，像真的握在手里
    }
    m = glm::scale(m, glm::vec3(len));
    pose.transform = m;

    // 枪口：CC0 包里枪口朝模型 -Z（握把在 +Z），按偏航把“枪口局部轴”换算后再乘旋转/缩放
    if (melee) {
        // 近战没有枪口：取刀身前方的挥砍起点（挥砍特效/命中火花从这里出）
        pose.muzzle = base + fwd * 0.18f + up * 0.02f;
    } else {
        const float muzzleSign = std::cos(glm::radians(modelYawDeg)) < 0.0f ? -1.0f : 1.0f;
        const glm::vec3 localMuzzle(0.0f, 0.0f, 0.5f * muzzleSign);
        glm::mat4 rotOnly = m;
        rotOnly[3] = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
        pose.muzzle = center + glm::vec3(rotOnly * glm::vec4(localMuzzle, 1.0f));
    }

    return pose;
}

ShowcasePose planShowcase(int index, int count, const Camera& camera, float elapsed, float displayLength,
                          float modelYawDeg) {
    ShowcasePose out;
    if (index < 0 || count <= 0 || index >= count) return out;
    out.visible = true;

    // 沿屏幕四周环形均分：0 在正上，顺时针（上 → 右 → 下 → 左），中心区域完全留空
    const float step = 360.0f / static_cast<float>(std::max(count, 1));
    float angleDeg = showcase::kStartAngleDeg + step * static_cast<float>(index);
    angleDeg = std::fmod(angleDeg + 180.0f, 360.0f) - 180.0f;
    out.angleDeg = angleDeg;

    const glm::vec3 fwd = camera.forward();
    const glm::vec3 right = camera.right();
    const glm::vec3 up = camera.up();
    const float a = glm::radians(angleDeg);
    const float bob = showcase::kBobAmp * std::sin(elapsed * 2.1f + static_cast<float>(index) * 2.3f);
    out.pos = camera.position + fwd * showcase::kDistance + right * (std::cos(a) * showcase::kHalfWidth) +
              up * (std::sin(a) * showcase::kHalfHeight + bob);
    out.scale = std::max(displayLength, 0.05f) * showcase::kScaleMul;
    // V1.10.2：枪口统一朝视角正前方（射进场景），不再朝屏幕外
    out.fwd = fwd;

    // 局部基与手持武器一致：+X→右、+Y→上、+Z→前（相机前方）
    glm::mat4 basis(1.0f);
    basis[0] = glm::vec4(right, 0.0f);
    basis[1] = glm::vec4(up, 0.0f);
    basis[2] = glm::vec4(fwd, 0.0f);

    glm::mat4 m = glm::translate(glm::mat4(1.0f), out.pos);
    m = m * basis;
    // 模型包里枪口朝 -Z：补一次偏航让它指向局部 +Z（= 相机前方）
    const float alignDeg = std::cos(glm::radians(modelYawDeg)) < 0.0f ? modelYawDeg : (modelYawDeg + 180.0f);
    m = glm::rotate(m, glm::radians(alignDeg), glm::vec3(0.0f, 1.0f, 0.0f));
    // 绕自身枪管轴轻微侧倾：只改观感，不改变枪口朝向
    m = glm::rotate(m, glm::radians((index % 2 == 0) ? showcase::kRollDeg : -showcase::kRollDeg),
                    glm::vec3(0.0f, 0.0f, 1.0f));
    m = glm::scale(m, glm::vec3(out.scale));
    out.transform = m;

    // 归一化模型长度 = 1、轴心在中心：枪口在局部 +Z 的 0.5 处
    out.muzzle = out.pos + fwd * (0.5f * out.scale);
    return out;
}

} // namespace kese
