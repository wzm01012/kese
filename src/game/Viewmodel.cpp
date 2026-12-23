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
    // 屏幕平面内的“向外”方向（从准心指向该武器的方位）
    const glm::vec3 outward = glm::normalize(right * std::cos(a) + up * std::sin(a));
    const float bob = showcase::kBobAmp * std::sin(elapsed * 2.1f + static_cast<float>(index) * 2.3f);
    out.pos = camera.position + fwd * showcase::kDistance + right * (std::cos(a) * showcase::kHalfWidth) +
              up * (std::sin(a) * showcase::kHalfHeight + bob);
    out.scale = std::max(displayLength, 0.05f) * showcase::kScaleMul;
    out.fwd = outward;

    // 局部基：+Z → 屏幕外（枪口朝向），+Y 尽量贴相机上方，+X 由右手系补齐
    glm::vec3 z = outward;
    glm::vec3 x = glm::cross(up, z);
    if (glm::dot(x, x) < 1.0e-4f) x = right;   // 正上 / 正下时退化
    x = glm::normalize(x);
    const glm::vec3 y = glm::cross(z, x);

    glm::mat4 basis(1.0f);
    basis[0] = glm::vec4(x, 0.0f);
    basis[1] = glm::vec4(y, 0.0f);
    basis[2] = glm::vec4(z, 0.0f);

    glm::mat4 m = glm::translate(glm::mat4(1.0f), out.pos);
    m = m * basis;
    // 模型包里枪口朝 -Z：补一次偏航让它指向局部 +Z（= 屏幕外）
    const float alignDeg = std::cos(glm::radians(modelYawDeg)) < 0.0f ? modelYawDeg : (modelYawDeg + 180.0f);
    m = glm::rotate(m, glm::radians(alignDeg), glm::vec3(0.0f, 1.0f, 0.0f));
    // 绕自身枪管轴轻微侧倾：只改观感，不改变枪口朝向
    m = glm::rotate(m, glm::radians((index % 2 == 0) ? showcase::kRollDeg : -showcase::kRollDeg),
                    glm::vec3(0.0f, 0.0f, 1.0f));
    m = glm::scale(m, glm::vec3(out.scale));
    out.transform = m;

    // 归一化模型长度 = 1、轴心在中心：枪口在局部 +Z 的 0.5 处
    out.muzzle = out.pos + outward * (0.5f * out.scale);
    return out;
}

} // namespace kese
