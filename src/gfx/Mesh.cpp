#include "gfx/Mesh.h"
#include <cmath>
#include <memory>

namespace kese {

void Mesh::upload(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices) {
    destroy();
    glGenVertexArrays(1, &mVao);
    glGenBuffers(1, &mVbo);
    glGenBuffers(1, &mIbo);

    glBindVertexArray(mVao);
    glBindBuffer(GL_ARRAY_BUFFER, mVbo);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(vertices.size() * sizeof(Vertex)),
                 vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mIbo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(indices.size() * sizeof(uint32_t)),
                 indices.data(), GL_STATIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<void*>(offsetof(Vertex, pos)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<void*>(offsetof(Vertex, normal)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<void*>(offsetof(Vertex, uv)));

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    mIndexCount = static_cast<GLsizei>(indices.size());
}

void Mesh::destroy() {
    if (mVao) glDeleteVertexArrays(1, &mVao);
    if (mVbo) glDeleteBuffers(1, &mVbo);
    if (mIbo) glDeleteBuffers(1, &mIbo);
    mVao = mVbo = mIbo = 0;
    mIndexCount = 0;
}

void Mesh::draw() const {
    if (!mVao) return;
    glBindVertexArray(mVao);
    glDrawElements(GL_TRIANGLES, mIndexCount, GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);
}

namespace prims {
namespace {

Mesh* makeCube() {
    auto* mesh = new Mesh();
    const glm::vec3 n[6] = {
        {0, 0, 1}, {0, 0, -1}, {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0},
    };
    // 每个面 4 个顶点
    const glm::vec3 corners[24] = {
        // +Z
        {-0.5f, -0.5f, 0.5f}, {0.5f, -0.5f, 0.5f}, {0.5f, 0.5f, 0.5f}, {-0.5f, 0.5f, 0.5f},
        // -Z
        {0.5f, -0.5f, -0.5f}, {-0.5f, -0.5f, -0.5f}, {-0.5f, 0.5f, -0.5f}, {0.5f, 0.5f, -0.5f},
        // +X
        {0.5f, -0.5f, 0.5f}, {0.5f, -0.5f, -0.5f}, {0.5f, 0.5f, -0.5f}, {0.5f, 0.5f, 0.5f},
        // -X
        {-0.5f, -0.5f, -0.5f}, {-0.5f, -0.5f, 0.5f}, {-0.5f, 0.5f, 0.5f}, {-0.5f, 0.5f, -0.5f},
        // +Y
        {-0.5f, 0.5f, 0.5f}, {0.5f, 0.5f, 0.5f}, {0.5f, 0.5f, -0.5f}, {-0.5f, 0.5f, -0.5f},
        // -Y
        {-0.5f, -0.5f, -0.5f}, {0.5f, -0.5f, -0.5f}, {0.5f, -0.5f, 0.5f}, {-0.5f, -0.5f, 0.5f},
    };
    std::vector<Vertex> verts;
    verts.reserve(24);
    for (int f = 0; f < 6; ++f) {
        for (int v = 0; v < 4; ++v) {
            const glm::vec3& p = corners[f * 4 + v];
            const glm::vec2 uv = (v == 0 || v == 3) ? glm::vec2(0.0f, 0.0f) : glm::vec2(1.0f, 1.0f);
            verts.push_back({p, n[f], uv});
        }
    }
    std::vector<uint32_t> idx;
    idx.reserve(36);
    for (int f = 0; f < 6; ++f) {
        const uint32_t base = static_cast<uint32_t>(f * 4);
        idx.insert(idx.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    }
    mesh->upload(verts, idx);
    return mesh;
}

Mesh* makePlane() {
    auto* mesh = new Mesh();
    std::vector<Vertex> verts = {
        {{-0.5f, 0.0f, -0.5f}, {0, 1, 0}, {0, 0}},
        {{0.5f, 0.0f, -0.5f}, {0, 1, 0}, {1, 0}},
        {{0.5f, 0.0f, 0.5f}, {0, 1, 0}, {1, 1}},
        {{-0.5f, 0.0f, 0.5f}, {0, 1, 0}, {0, 1}},
    };
    std::vector<uint32_t> idx = {0, 1, 2, 0, 2, 3};
    mesh->upload(verts, idx);
    return mesh;
}

Mesh* makeCylinder(int segments) {
    auto* mesh = new Mesh();
    std::vector<Vertex> verts;
    std::vector<uint32_t> idx;
    const float radius = 0.5f;
    const float halfH = 0.5f;

    for (int i = 0; i <= segments; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(segments);
        const float a = t * 6.28318530718f;
        const float x = std::cos(a) * radius;
        const float z = std::sin(a) * radius;
        const glm::vec3 normal = glm::normalize(glm::vec3(x, 0.0f, z));
        verts.push_back({{x, -halfH, z}, normal, {t, 0.0f}});
        verts.push_back({{x, halfH, z}, normal, {t, 1.0f}});
    }
    for (int i = 0; i < segments; ++i) {
        const uint32_t b = static_cast<uint32_t>(i * 2);
        idx.insert(idx.end(), {b, b + 2, b + 1, b + 1, b + 2, b + 3});
    }

    const uint32_t topCenter = static_cast<uint32_t>(verts.size());
    verts.push_back({{0.0f, halfH, 0.0f}, {0, 1, 0}, {0.5f, 0.5f}});
    for (int i = 0; i <= segments; ++i) {
        const float a = static_cast<float>(i) / static_cast<float>(segments) * 6.28318530718f;
        verts.push_back({{std::cos(a) * radius, halfH, std::sin(a) * radius}, {0, 1, 0}, {0, 0}});
    }
    for (int i = 0; i < segments; ++i) {
        idx.insert(idx.end(), {topCenter, topCenter + 1 + static_cast<uint32_t>(i),
                               topCenter + 2 + static_cast<uint32_t>(i)});
    }

    const uint32_t bottomCenter = static_cast<uint32_t>(verts.size());
    verts.push_back({{0.0f, -halfH, 0.0f}, {0, -1, 0}, {0.5f, 0.5f}});
    for (int i = 0; i <= segments; ++i) {
        const float a = static_cast<float>(i) / static_cast<float>(segments) * 6.28318530718f;
        verts.push_back({{std::cos(a) * radius, -halfH, std::sin(a) * radius}, {0, -1, 0}, {0, 0}});
    }
    for (int i = 0; i < segments; ++i) {
        idx.insert(idx.end(), {bottomCenter, bottomCenter + 2 + static_cast<uint32_t>(i),
                               bottomCenter + 1 + static_cast<uint32_t>(i)});
    }

    mesh->upload(verts, idx);
    return mesh;
}

Mesh* makeSphere(int segments, int rings) {
    auto* mesh = new Mesh();
    std::vector<Vertex> verts;
    std::vector<uint32_t> idx;
    for (int j = 0; j <= rings; ++j) {
        const float phi = 3.14159265358979f * static_cast<float>(j) / static_cast<float>(rings);
        const float y = std::cos(phi) * 0.5f;
        const float r = std::sin(phi) * 0.5f;
        for (int i = 0; i <= segments; ++i) {
            const float theta = 6.28318530718f * static_cast<float>(i) / static_cast<float>(segments);
            const float x = std::cos(theta) * r;
            const float z = std::sin(theta) * r;
            const glm::vec3 n = glm::normalize(glm::vec3(x, y, z));
            verts.push_back({glm::vec3(x, y, z), n,
                             glm::vec2(static_cast<float>(i) / segments, static_cast<float>(j) / rings)});
        }
    }
    const int stride = segments + 1;
    for (int j = 0; j < rings; ++j) {
        for (int i = 0; i < segments; ++i) {
            const uint32_t a = static_cast<uint32_t>(j * stride + i);
            const uint32_t b = a + 1;
            const uint32_t c = a + static_cast<uint32_t>(stride);
            const uint32_t d = c + 1;
            idx.insert(idx.end(), {a, b, c, b, d, c});
        }
    }
    mesh->upload(verts, idx);
    return mesh;
}

Mesh* makeCone(int segments) {
    auto* mesh = new Mesh();
    std::vector<Vertex> verts;
    std::vector<uint32_t> idx;
    const float radius = 0.5f;
    const float halfH = 0.5f;
    // 侧面法线：母线斜率 = R / H（H = 1）
    for (int i = 0; i <= segments; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(segments);
        const float a = t * 6.28318530718f;
        const float cx = std::cos(a);
        const float cz = std::sin(a);
        const glm::vec3 n = glm::normalize(glm::vec3(cx, radius, cz));
        verts.push_back({{cx * radius, -halfH, cz * radius}, n, {t, 0.0f}});
        verts.push_back({{0.0f, halfH, 0.0f}, n, {t * 0.5f + 0.25f, 1.0f}});
    }
    for (int i = 0; i < segments; ++i) {
        const uint32_t b0 = static_cast<uint32_t>(i * 2);
        idx.insert(idx.end(), {b0, b0 + 1, b0 + 2});
    }
    const uint32_t bottomCenter = static_cast<uint32_t>(verts.size());
    verts.push_back({{0.0f, -halfH, 0.0f}, {0, -1, 0}, {0.5f, 0.5f}});
    for (int i = 0; i <= segments; ++i) {
        const float a = static_cast<float>(i) / static_cast<float>(segments) * 6.28318530718f;
        verts.push_back({{std::cos(a) * radius, -halfH, std::sin(a) * radius}, {0, -1, 0}, {0, 0}});
    }
    for (int i = 0; i < segments; ++i) {
        idx.insert(idx.end(), {bottomCenter, bottomCenter + 2 + static_cast<uint32_t>(i),
                               bottomCenter + 1 + static_cast<uint32_t>(i)});
    }
    mesh->upload(verts, idx);
    return mesh;
}

Mesh* makeTorus(int majorSegments, int minorSegments) {
    auto* mesh = new Mesh();
    std::vector<Vertex> verts;
    std::vector<uint32_t> idx;
    const float major = 0.5f;
    const float minor = 0.03f;
    for (int i = 0; i <= majorSegments; ++i) {
        const float u = 6.28318530718f * static_cast<float>(i) / static_cast<float>(majorSegments);
        const float cu = std::cos(u);
        const float su = std::sin(u);
        for (int j = 0; j <= minorSegments; ++j) {
            const float v = 6.28318530718f * static_cast<float>(j) / static_cast<float>(minorSegments);
            const float cv = std::cos(v);
            const float sv = std::sin(v);
            const float rr = major + minor * cv;
            const glm::vec3 p(rr * cu, minor * sv, rr * su);
            const glm::vec3 n = glm::normalize(glm::vec3(cu * cv, sv, su * cv));
            verts.push_back({p, n,
                             glm::vec2(static_cast<float>(i) / majorSegments, static_cast<float>(j) / minorSegments)});
        }
    }
    const int stride = minorSegments + 1;
    for (int i = 0; i < majorSegments; ++i) {
        for (int j = 0; j < minorSegments; ++j) {
            const uint32_t a = static_cast<uint32_t>(i * stride + j);
            const uint32_t b = static_cast<uint32_t>((i + 1) * stride + j);
            const uint32_t c = a + 1;
            const uint32_t d = b + 1;
            idx.insert(idx.end(), {a, c, b, b, c, d});
        }
    }
    mesh->upload(verts, idx);
    return mesh;
}

} // namespace

const Mesh& cube() {
    static Mesh* mesh = makeCube();
    return *mesh;
}

const Mesh& plane() {
    static Mesh* mesh = makePlane();
    return *mesh;
}

const Mesh& cylinder() {
    static Mesh* mesh = makeCylinder(32);
    return *mesh;
}

const Mesh& sphere() {
    static Mesh* mesh = makeSphere(24, 16);
    return *mesh;
}

const Mesh& cone() {
    static Mesh* mesh = makeCone(32);
    return *mesh;
}

const Mesh& torus() {
    static Mesh* mesh = makeTorus(48, 10);
    return *mesh;
}

void shutdown() {
    // 进程退出时销毁；GL 上下文可能已失效，这里只做释放，不做 GL 调用保护
}

} // namespace prims
} // namespace kese
