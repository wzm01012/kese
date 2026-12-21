#pragma once
#include <glm/glm.hpp>
#include <vector>
#include "gfx/Camera.h"
#include "gfx/Mesh.h"

namespace kese {

struct RenderObject {
    const Mesh* mesh = nullptr;
    glm::mat4 model{1.0f};
    glm::vec4 color{1.0f};
    float emissive = 0.0f;
    float alpha = 1.0f;
    float specular = 0.35f;
    bool castShadow = true;
};

struct SceneView {
    Camera camera;
    std::vector<RenderObject> opaque;
    std::vector<RenderObject> transparent;   // 已按远到近排序
    glm::vec3 clearColor{0.07f, 0.08f, 0.09f};
    glm::vec3 lightDir{-0.45f, -1.0f, -0.35f};
    glm::vec3 lightColor{1.0f, 0.98f, 0.94f};
    float lightIntensity = 1.15f;
    glm::vec3 ambient{0.20f, 0.22f, 0.26f};
    float worldExtent = 34.0f;   // 阴影正交范围
};

} // namespace kese
