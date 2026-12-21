#pragma once
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>

namespace kese {

// 第一人称相机：yaw=0 时朝向 -Z
struct Camera {
    glm::vec3 position{0.0f, 1.62f, 8.0f};
    float yawDeg = 0.0f;
    float pitchDeg = 0.0f;
    float fovYDeg = 60.0f;
    float aspect = 16.0f / 9.0f;
    float nearZ = 0.05f;
    float farZ = 200.0f;
    float rollDeg = 0.0f;

    glm::vec3 forward() const {
        const float yaw = glm::radians(yawDeg);
        const float pitch = glm::radians(pitchDeg);
        const float cp = std::cos(pitch);
        return glm::normalize(glm::vec3(std::sin(yaw) * cp, std::sin(pitch), -std::cos(yaw) * cp));
    }

    glm::vec3 right() const {
        const float yaw = glm::radians(yawDeg);
        return glm::vec3(std::cos(yaw), 0.0f, std::sin(yaw));
    }

    glm::vec3 up() const {
        return glm::normalize(glm::cross(right(), forward()));
    }

    glm::mat4 view() const {
        glm::mat4 v = glm::lookAt(position, position + forward(), glm::vec3(0.0f, 1.0f, 0.0f));
        if (rollDeg != 0.0f) {
            v = glm::rotate(v, glm::radians(rollDeg), glm::vec3(0.0f, 0.0f, 1.0f));
        }
        return v;
    }

    glm::mat4 proj() const {
        return glm::perspective(glm::radians(fovYDeg), aspect, nearZ, farZ);
    }

    glm::mat4 viewProj() const { return proj() * view(); }
};

inline float clampPitch(float deg) { return std::clamp(deg, -89.0f, 89.0f); }

} // namespace kese
