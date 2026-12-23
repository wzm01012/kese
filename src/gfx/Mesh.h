#pragma once
#include <glad/glad.h>
#include <cstdint>
#include <vector>
#include <glm/glm.hpp>

namespace kese {

struct Vertex {
    glm::vec3 pos;
    glm::vec3 normal;
    glm::vec2 uv;
};

class Mesh {
public:
    void upload(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices);
    void destroy();
    void draw() const;
    GLsizei indexCount() const { return mIndexCount; }
    bool valid() const { return mVao != 0; }

private:
    GLuint mVao = 0;
    GLuint mVbo = 0;
    GLuint mIbo = 0;
    GLsizei mIndexCount = 0;
};

// 灰盒基础几何体（单位尺寸，中心在原点）
namespace prims {
const Mesh& cube();       // 1x1x1
const Mesh& cylinder();   // 直径 1，高 1，轴向 Y
const Mesh& plane();      // 1x1，法线 +Y
const Mesh& sphere();     // 直径 1 的 UV 球
const Mesh& cone();       // 底圆直径 1（y=-0.5），顶点（y=+0.5），轴向 Y
const Mesh& torus();      // 主直径 1，管径 0.06，轴向 Y
void shutdown();
} // namespace prims

} // namespace kese
