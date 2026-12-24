#pragma once
#include <glm/glm.hpp>
#include <vector>
#include "gfx/Camera.h"
#include "gfx/Mesh.h"

namespace kese {

class Texture;

struct RenderObject {
    const Mesh* mesh = nullptr;
    const Texture* albedo = nullptr;   // 可选：反照率贴图（nullptr = 纯平色，旧路径不变）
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
    // 第一人称手持武器：独立队列，最后清深度再画（永不被场景遮挡）
    std::vector<RenderObject> viewmodel;
    glm::vec3 clearColor{0.07f, 0.08f, 0.09f};
    glm::vec3 lightDir{-0.45f, -1.0f, -0.35f};
    glm::vec3 lightColor{1.0f, 0.98f, 0.94f};
    float lightIntensity = 1.15f;
    glm::vec3 ambient{0.20f, 0.22f, 0.26f};
    // V1.10.29：半球环境光（天空 / 地面）由场景决定，默认值等于 GameParams 的历史取值
    glm::vec3 ambientSky{0.33f, 0.36f, 0.43f};
    glm::vec3 ambientGround{0.16f, 0.15f, 0.14f};
    // V1.10.29：距离雾（只影响颜色，不动法线 / 深度 MRT）。密度 0 = 关闭
    glm::vec3 fogColor{0.55f, 0.51f, 0.52f};
    float fogDensity = 0.0f;
    float fogStart = 0.0f;
    float worldExtent = 34.0f;   // 阴影正交范围
};

} // namespace kese
