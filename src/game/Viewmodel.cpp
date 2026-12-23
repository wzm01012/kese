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
        // 近战：刀握在右下方，挥砍时向屏幕中间带
        base = camera.position + fwd * 0.46f + right * (0.18f - 0.13f * (1.0f - pose.swing)) -
               up * (0.19f + 0.10f * pose.raise);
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

    const float len = glm::max(displayLength, 0.05f);
    // 模型归一化后长度 = 1、轴心在中心：稍微前推，让枪托留在手边、枪口朝前
    const glm::vec3 center = base + fwd * (0.10f * len) + up * (0.004f * pose.kick);

    glm::mat4 m = glm::translate(glm::mat4(1.0f), center);
    m = m * basis;
    if (melee) {
        // 挥砍：绕本地 Y 轴扫过（与旧灰盒一致的观感），再叠一点抬手
        m = glm::rotate(m, glm::radians(52.0f - 104.0f * (1.0f - pose.swing)), glm::vec3(0.0f, 1.0f, 0.0f));
        m = glm::rotate(m, glm::radians(-18.0f), glm::vec3(1.0f, 0.0f, 0.0f));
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

ShowcasePose planShowcase(int index, int count, const Camera& camera, float elapsed, float displayLength) {
    ShowcasePose out;
    if (index < 0 || count <= 0 || index >= count) return out;
    out.visible = true;

    // 水平弧：count 把武器在 ±36° 内均匀铺开；居中索引正好落在视线正中
    const float mid = (static_cast<float>(count) - 1.0f) * 0.5f;
    const float slot = static_cast<float>(index) - mid;
    const float maxSpread = 36.0f;
    const float stepDeg = count > 1 ? (maxSpread * 2.0f) / static_cast<float>(count - 1) : 0.0f;
    const float angleDeg = slot * std::min(stepDeg, 30.0f);
    out.angleDeg = angleDeg;

    const glm::vec3 fwd = camera.forward();
    const glm::vec3 right = camera.right();
    const glm::vec3 up = camera.up();
    const float radius = 1.02f + 0.05f * std::cos(elapsed * 1.3f + static_cast<float>(index) * 1.7f);
    const float a = glm::radians(angleDeg);
    const glm::vec3 dir = glm::normalize(fwd * std::cos(a) + right * std::sin(a));
    const float bob = 0.028f * std::sin(elapsed * 2.1f + static_cast<float>(index) * 2.3f);
    out.pos = camera.position + dir * radius + up * (0.02f + bob);
    out.scale = std::max(displayLength, 0.05f) * 1.15f;
    if (count == 1) {
        // 单把悬浮时稍微偏右下，别正好压住准心
        out.pos += camera.right() * 0.16f - camera.up() * 0.04f;
    }

    // 与手持武器同一套局部基（+X→右、+Y→上、+Z→前），保证模型朝向可预期；
    // 再绕 Y 轴朝视线中心偏转，像悬浮陈列架。
    glm::mat4 basis(1.0f);
    basis[0] = glm::vec4(right, 0.0f);
    basis[1] = glm::vec4(up, 0.0f);
    basis[2] = glm::vec4(fwd, 0.0f);
    glm::mat4 m = glm::translate(glm::mat4(1.0f), out.pos);
    m = m * basis;
    m = glm::rotate(m, glm::radians(-angleDeg * 0.55f), glm::vec3(0.0f, 1.0f, 0.0f));
    m = glm::rotate(m, glm::radians(-7.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    // 交替侧倾，像参考图那样一把把斜着漂在眼前
    m = glm::rotate(m, glm::radians((index % 2 == 0) ? 24.0f : -24.0f), glm::vec3(0.0f, 0.0f, 1.0f));
    m = glm::scale(m, glm::vec3(out.scale));
    out.transform = m;
    return out;
}

} // namespace kese
