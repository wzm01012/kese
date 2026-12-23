#include "game/AlchemyLab.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

namespace kese {
namespace {

constexpr float kPi = 3.14159265358979f;

float hash01(unsigned int n) {
    n = (n ^ 61u) ^ (n >> 16);
    n *= 9u;
    n ^= n >> 4;
    n *= 0x27d4eb2du;
    n ^= n >> 15;
    return static_cast<float>(n & 0xFFFFFFu) / static_cast<float>(0xFFFFFFu);
}

float fract(float x) { return x - std::floor(x); }

glm::mat4 segmentMat(const glm::vec3& a, const glm::vec3& b, float thickness) {
    const glm::vec3 d = b - a;
    const float len = glm::length(d);
    if (len < 1.0e-5f) return glm::mat4(1.0f);
    const glm::vec3 z = d / len;
    const glm::vec3 up = std::abs(z.y) > 0.99f ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::vec3 x = glm::normalize(glm::cross(up, z));
    const glm::vec3 y = glm::cross(z, x);
    glm::mat4 rot(1.0f);
    rot[0] = glm::vec4(x, 0.0f);
    rot[1] = glm::vec4(y, 0.0f);
    rot[2] = glm::vec4(z, 0.0f);
    return glm::translate(glm::mat4(1.0f), (a + b) * 0.5f) * rot *
           glm::scale(glm::mat4(1.0f), glm::vec3(thickness, thickness, len));
}

// 平放在地面上的细杆（法阵弦线用）
glm::mat4 flatBarMat(const glm::vec3& a, const glm::vec3& b, float width, float height) {
    const glm::vec3 d = b - a;
    const float len = glm::length(d);
    if (len < 1.0e-5f) return glm::mat4(1.0f);
    const glm::vec3 z = d / len;
    const glm::vec3 x = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), z));
    const glm::vec3 y(0.0f, 1.0f, 0.0f);
    glm::mat4 rot(1.0f);
    rot[0] = glm::vec4(x, 0.0f);
    rot[1] = glm::vec4(y, 0.0f);
    rot[2] = glm::vec4(z, 0.0f);
    return glm::translate(glm::mat4(1.0f), (a + b) * 0.5f) * rot *
           glm::scale(glm::mat4(1.0f), glm::vec3(width, height, len));
}

} // namespace

// ============================================================================
// 药水球：脉冲发光液体 + 玻璃壳 + 高光 + 气泡 + 电弧 + 旋转能量环
// ============================================================================

void AlchemyLab::emitVats(std::vector<RenderObject>& opaque, std::vector<RenderObject>& transparent, float time,
                          const glm::vec3& cameraPos) const {
    for (size_t vi = 0; vi < mVats.size(); ++vi) {
        const Vat& v = mVats[vi];
        const float R = v.radius;
        const float pulse = 0.5f + 0.5f * std::sin(time * 0.9f + v.phase * 6.283f);

        // 液体主体：不透明 + 自发光 → 进入 MRT 与描边
        {
            RenderObject core;
            core.mesh = &prims::sphere();
            const float rr = R * (0.905f + 0.012f * pulse);
            core.model = glm::translate(glm::mat4(1.0f), v.center) *
                         glm::scale(glm::mat4(1.0f), glm::vec3(rr * 2.0f));
            core.color = glm::vec4(v.liquid * (0.94f + 0.10f * pulse), 1.0f);
            core.emissive = 0.55f + 0.16f * pulse;
            core.specular = 0.45f;
            core.castShadow = false;
            opaque.push_back(core);
        }

        const glm::vec3 toCam = cameraPos - v.center;
        const float camDist = glm::length(toCam);
        const glm::vec3 dirCam = camDist > 1.0e-4f ? toCam / camDist : glm::vec3(0.0f, 0.0f, 1.0f);
        const glm::vec3 upW(0.0f, 1.0f, 0.0f);
        const glm::vec3 camRight = glm::normalize(glm::cross(upW, dirCam));
        const glm::vec3 camUp = glm::normalize(glm::cross(dirCam, camRight));

        // 玻璃壳（透明两遍叠加出边缘增厚）
        {
            RenderObject glass;
            glass.mesh = &prims::sphere();
            const float rg = R * 1.04f;
            glass.model = glm::translate(glm::mat4(1.0f), v.center) *
                          glm::scale(glm::mat4(1.0f), glm::vec3(rg * 2.0f));
            glass.color = glm::vec4(v.glass, 0.075f + 0.02f * pulse);
            glass.alpha = glass.color.a;
            glass.emissive = 0.55f;
            glass.castShadow = false;
            transparent.push_back(glass);
        }

        // 玻璃高光（一大一小，朝向相机上半球）
        {
            glm::mat4 basis(1.0f);
            basis[0] = glm::vec4(camRight, 0.0f);
            basis[1] = glm::vec4(camUp, 0.0f);
            basis[2] = glm::vec4(dirCam, 0.0f);
            const glm::vec3 hlDir = glm::normalize(dirCam * 0.80f + camUp * 0.50f - camRight * 0.42f);
            const glm::vec3 hp = v.center + hlDir * (R * 0.955f);
            RenderObject hl;
            hl.mesh = &prims::sphere();
            hl.model = glm::translate(glm::mat4(1.0f), hp) * basis *
                       glm::scale(glm::mat4(1.0f), glm::vec3(R * 0.40f, R * 0.17f, R * 0.09f));
            hl.color = glm::vec4(1.0f, 0.93f, 0.98f, 0.42f + 0.10f * pulse);
            hl.alpha = hl.color.a;
            hl.emissive = 1.0f;
            hl.castShadow = false;
            transparent.push_back(hl);

            const glm::vec3 hl2Dir = glm::normalize(dirCam * 0.86f - camUp * 0.36f + camRight * 0.44f);
            const glm::vec3 hp2 = v.center + hl2Dir * (R * 0.965f);
            RenderObject hl2;
            hl2.mesh = &prims::sphere();
            hl2.model = glm::translate(glm::mat4(1.0f), hp2) * basis *
                        glm::scale(glm::mat4(1.0f), glm::vec3(R * 0.13f, R * 0.07f, R * 0.05f));
            hl2.color = glm::vec4(1.0f, 0.85f, 0.95f, 0.30f);
            hl2.alpha = 0.30f;
            hl2.emissive = 1.0f;
            hl2.castShadow = false;
            transparent.push_back(hl2);
        }

        // 气泡：沿球面外侧自下而上冒出
        const int bubbles = 6 + static_cast<int>(R * 3.0f);
        for (int b = 0; b < bubbles; ++b) {
            const unsigned int s = static_cast<unsigned int>(vi * 97u + b * 131u + 5u);
            const float h0 = hash01(s);
            const float h1 = hash01(s + 1u);
            const float h2 = hash01(s + 2u);
            const float h3 = hash01(s + 3u);
            const float speed = 0.24f + 0.30f * h0;
            const float ph = fract(h1 + time * speed);
            const float yn = -0.76f + 1.52f * ph;
            const float ring = std::sqrt(std::max(0.02f, 1.0f - yn * yn * 0.95f));
            const float ang = h2 * 2.0f * kPi + time * (h0 > 0.5f ? 1.0f : -1.0f) * (0.18f + 0.22f * h3);
            const glm::vec3 bp = v.center + glm::vec3(std::sin(ang) * ring * R * 0.955f, yn * R * 0.955f,
                                                      std::cos(ang) * ring * R * 0.955f);
            const float fade = std::min(1.0f, (1.0f - ph) * 5.0f);
            const float bd = R * (0.05f + 0.06f * h3) * (0.55f + 0.55f * fade);
            RenderObject bub;
            bub.mesh = &prims::sphere();
            bub.model = glm::translate(glm::mat4(1.0f), bp) * glm::scale(glm::mat4(1.0f), glm::vec3(bd * 2.0f));
            const glm::vec3 bc = glm::mix(v.liquid, glm::vec3(1.0f), 0.62f);
            bub.color = glm::vec4(bc, 0.55f * fade);
            bub.alpha = 0.55f * fade;
            bub.emissive = 1.15f;
            bub.castShadow = false;
            transparent.push_back(bub);
        }

        // 主反应球：电弧 + 两条倾斜旋转的能量环
        if (v.lightning) {
            const float tickF = time * 11.0f;
            const int tick = static_cast<int>(std::floor(tickF));
            for (int k = 0; k < 3; ++k) {
                const float kf = fract(time * 1.35f + static_cast<float>(k) * 0.31f);
                if (kf > 0.58f) continue;
                const float flash = 1.0f - kf / 0.58f;
                const unsigned int seed = static_cast<unsigned int>((tick + k * 17) * 73856093u + 19349663u);
                const float a0 = (hash01(seed + 1u) * 2.0f - 1.0f) * 1.15f;
                const float a1 = (hash01(seed + 2u) * 2.0f - 1.0f) * 1.15f;
                const float y0 = 0.55f + 0.28f * hash01(seed + 3u);
                const float y1 = -0.60f - 0.22f * hash01(seed + 4u);
                const int segs = 5;
                glm::vec3 prev(0.0f);
                for (int s = 0; s <= segs; ++s) {
                    const float u = static_cast<float>(s) / static_cast<float>(segs);
                    const bool interior = (s > 0 && s < segs);
                    const float ang = glm::mix(a0, a1, u) +
                                      (interior ? (hash01(seed + 10u + static_cast<unsigned int>(s) * 3u) - 0.5f) * 0.60f
                                                : 0.0f);
                    float y = glm::mix(y0, y1, u) +
                              (interior ? (hash01(seed + 11u + static_cast<unsigned int>(s) * 3u) - 0.5f) * 0.22f
                                        : 0.0f);
                    y = glm::clamp(y, -0.92f, 0.92f);
                    const float rxz = std::sqrt(std::max(0.02f, 1.0f - y * y));
                    const glm::vec3 dir = dirCam * (rxz * std::cos(ang)) + camRight * (rxz * std::sin(ang)) + upW * y;
                    const glm::vec3 p = v.center + glm::normalize(dir) * (R * 0.972f);
                    if (s > 0) {
                        RenderObject bolt;
                        bolt.mesh = &prims::cube();
                        const float thick =
                            R * 0.017f * (0.65f + 0.70f * hash01(seed + 40u + static_cast<unsigned int>(s)));
                        bolt.model = segmentMat(prev, p, thick);
                        const glm::vec3 bc = glm::mix(v.liquid, glm::vec3(1.0f), 0.72f);
                        bolt.color = glm::vec4(bc, 0.85f * flash);
                        bolt.alpha = 0.85f * flash;
                        bolt.emissive = 1.7f;
                        bolt.castShadow = false;
                        transparent.push_back(bolt);
                    }
                    prev = p;
                }
            }
        }
        if (v.swirl) {
            for (int ri = 0; ri < 2; ++ri) {
                RenderObject ring;
                ring.mesh = &prims::torus();
                const float tilt = (ri == 0) ? 24.0f : -32.0f;
                const float spin = time * ((ri == 0) ? 18.0f : -26.0f);
                glm::mat4 m = glm::translate(glm::mat4(1.0f), v.center);
                m = glm::rotate(m, glm::radians(tilt), glm::vec3(1.0f, 0.0f, 0.0f));
                m = glm::rotate(m, glm::radians(spin), glm::vec3(0.0f, 1.0f, 0.0f));
                m = m * glm::scale(glm::mat4(1.0f), glm::vec3(R * 2.02f, R * 0.52f, R * 2.02f));
                ring.model = m;
                const glm::vec3 rc = glm::mix(v.liquid, glm::vec3(1.0f, 0.92f, 0.98f), 0.45f);
                const float alpha = 0.30f + 0.12f * pulse;
                ring.color = glm::vec4(rc, alpha);
                ring.alpha = alpha;
                ring.emissive = 1.3f;
                ring.castShadow = false;
                transparent.push_back(ring);
            }
        }
    }
}

// ============================================================================
// 烛火：不透明火焰（带描边）+ 透明光晕，逐支独立闪烁
// ============================================================================

void AlchemyLab::emitCandles(std::vector<RenderObject>& opaque, std::vector<RenderObject>& transparent,
                             float time) const {
    for (const Candle& c : mCandles) {
        const float f = 0.86f + 0.10f * std::sin(time * 10.5f + c.phase * 6.283f) +
                        0.06f * std::sin(time * 23.0f + c.phase * 19.0f);
        const float sway = 0.012f * std::sin(time * 7.1f + c.phase * 11.0f);
        const float s = c.scale;
        const glm::vec3 fp = c.tip + glm::vec3(sway * s, 0.105f * s * f, 0.0f);
        RenderObject flame;
        flame.mesh = &prims::sphere();
        flame.model = glm::translate(glm::mat4(1.0f), fp) *
                      glm::scale(glm::mat4(1.0f), glm::vec3(0.115f * s, 0.25f * s * f, 0.115f * s));
        flame.color = glm::vec4(1.0f, 0.64f, 0.18f, 1.0f);
        flame.emissive = 1.55f + 0.45f * f;
        flame.specular = 0.0f;
        flame.castShadow = false;
        opaque.push_back(flame);

        RenderObject halo;
        halo.mesh = &prims::sphere();
        halo.model = glm::translate(glm::mat4(1.0f), fp + glm::vec3(0.0f, 0.03f * s, 0.0f)) *
                     glm::scale(glm::mat4(1.0f), glm::vec3(0.68f * s * f));
        halo.color = glm::vec4(1.0f, 0.54f, 0.20f, 0.12f);
        halo.alpha = 0.12f;
        halo.emissive = 1.0f;
        halo.castShadow = false;
        transparent.push_back(halo);
    }
}

// ============================================================================
// 地面 / 墙面光斑：模拟药水与烛火对环境的染色
// ============================================================================

void AlchemyLab::emitPools(std::vector<RenderObject>& transparent, float time) const {
    // 每片光斑拆成 3 层同心圆，中心亮、边缘淡，避免出现生硬的圆边
    for (const Pool& p : mPools) {
        const float pulse = 0.84f + 0.16f * std::sin(time * 0.75f + p.phase);
        const float radiusScale[3] = {1.0f, 0.68f, 0.42f};
        const float alphaScale[3] = {0.50f, 0.42f, 0.34f};
        for (int layer = 0; layer < 3; ++layer) {
            RenderObject o;
            o.mesh = &prims::cylinder();
            glm::mat4 m = glm::translate(glm::mat4(1.0f), p.pos);
            if (p.vertical) m = glm::rotate(m, glm::radians(90.0f), glm::vec3(1.0f, 0.0f, 0.0f));
            const float r = p.radius * radiusScale[layer];
            m = glm::scale(m, glm::vec3(r * 2.0f, 0.02f, r * 2.0f));
            o.model = m;
            const float alpha = p.alpha * alphaScale[layer] * pulse;
            o.color = glm::vec4(p.color, alpha);
            o.alpha = alpha;
            o.emissive = 1.0f;
            o.castShadow = false;
            transparent.push_back(o);
        }
    }
}

// ============================================================================
// 体积光柱：透明圆锥
// ============================================================================

void AlchemyLab::emitShafts(std::vector<RenderObject>& transparent) const {
    for (const Shaft& s : mShafts) {
        RenderObject o;
        o.mesh = &prims::cone();
        // 圆锥网格：底在 y=-0.5、顶点在 y=+0.5；把本地 +Y 对齐到 bottom→apex
        const glm::vec3 d = s.apex - s.bottom;
        const float len = glm::length(d);
        if (len < 1.0e-4f) continue;
        const glm::vec3 y = d / len;
        const glm::vec3 ref = std::abs(y.y) > 0.99f ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
        const glm::vec3 x = glm::normalize(glm::cross(ref, y));
        const glm::vec3 z = glm::cross(x, y);
        glm::mat4 rot(1.0f);
        rot[0] = glm::vec4(x, 0.0f);
        rot[1] = glm::vec4(y, 0.0f);
        rot[2] = glm::vec4(z, 0.0f);
        o.model = glm::translate(glm::mat4(1.0f), (s.bottom + s.apex) * 0.5f) * rot *
                  glm::scale(glm::mat4(1.0f), glm::vec3(s.bottomDiameter, len, s.bottomDiameter));
        o.color = glm::vec4(s.color, s.alpha);
        o.alpha = s.alpha;
        o.emissive = 0.25f;
        o.castShadow = false;
        transparent.push_back(o);
    }
}

// ============================================================================
// 地面法阵：呼吸脉冲 + 双层反向旋转光环 + 刻度 + 内三角
// ============================================================================

void AlchemyLab::emitRune(std::vector<RenderObject>& transparent, float time) const {
    const float pulse = 0.80f + 0.20f * std::sin(time * 1.6f);

    auto addGlowDisc = [&](float y, float radius, const glm::vec3& col, float alpha) {
        RenderObject o;
        o.mesh = &prims::cylinder();
        o.model = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, y, 0.0f)) *
                  glm::scale(glm::mat4(1.0f), glm::vec3(radius * 2.0f, 0.02f, radius * 2.0f));
        o.color = glm::vec4(col, alpha * pulse);
        o.alpha = alpha * pulse;
        o.emissive = 1.0f;
        o.castShadow = false;
        transparent.push_back(o);
    };
    addGlowDisc(0.026f, 6.2f, glm::vec3(0.25f, 0.80f, 0.95f), 0.030f);
    addGlowDisc(0.030f, 4.4f, glm::vec3(0.95f, 0.35f, 0.68f), 0.038f);

    auto addRing = [&](float diameter, float spinDeg, const glm::vec3& col, float alpha) {
        RenderObject o;
        o.mesh = &prims::torus();
        glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.055f, 0.0f));
        m = glm::rotate(m, glm::radians(spinDeg), glm::vec3(0.0f, 1.0f, 0.0f));
        m = glm::scale(m, glm::vec3(diameter, diameter * 0.16f, diameter));
        o.model = m;
        o.color = glm::vec4(col, alpha * pulse);
        o.alpha = alpha * pulse;
        o.emissive = 1.4f;
        o.castShadow = false;
        transparent.push_back(o);
    };
    addRing(10.4f, time * 6.0f, glm::vec3(0.32f, 0.90f, 1.0f), 0.52f);
    addRing(7.4f, -time * 9.0f, glm::vec3(1.0f, 0.44f, 0.74f), 0.46f);

    for (int k = 0; k < 12; ++k) {
        const float a = glm::radians(time * 6.0f) + static_cast<float>(k) * 2.0f * kPi / 12.0f;
        const float r = 5.2f;
        RenderObject bar;
        bar.mesh = &prims::cube();
        glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(std::sin(a) * r, 0.05f, std::cos(a) * r));
        m = glm::rotate(m, a, glm::vec3(0.0f, 1.0f, 0.0f));
        m = glm::scale(m, glm::vec3(0.16f, 0.02f, 0.95f));
        bar.model = m;
        bar.color = glm::vec4(0.30f, 0.88f, 1.0f, 0.50f * pulse);
        bar.alpha = 0.50f * pulse;
        bar.emissive = 1.4f;
        bar.castShadow = false;
        transparent.push_back(bar);
    }

    for (int k = 0; k < 3; ++k) {
        const float base = -glm::radians(time * 9.0f) + static_cast<float>(k) * 2.0f * kPi / 3.0f + 0.52f;
        const float a0 = base;
        const float a1 = base + 2.0f * kPi / 3.0f;
        const glm::vec3 p0(std::sin(a0) * 2.45f, 0.045f, std::cos(a0) * 2.45f);
        const glm::vec3 p1(std::sin(a1) * 2.45f, 0.045f, std::cos(a1) * 2.45f);
        RenderObject bar;
        bar.mesh = &prims::cube();
        bar.model = flatBarMat(p0, p1, 0.13f, 0.025f);
        bar.color = glm::vec4(1.0f, 0.50f, 0.78f, 0.48f * pulse);
        bar.alpha = 0.48f * pulse;
        bar.emissive = 1.4f;
        bar.castShadow = false;
        transparent.push_back(bar);
    }
}

// ============================================================================
// 漂浮粒子：暖色余烬 + 粉/青/紫光点，带闪烁与缓慢上升
// ============================================================================

void AlchemyLab::emitParticles(std::vector<RenderObject>& transparent, float time) const {
    const int count = 64;
    for (int i = 0; i < count; ++i) {
        const unsigned int s = static_cast<unsigned int>(i) * 131u + 7u;
        const float hx = hash01(s);
        const float hz = hash01(s + 1u);
        const float hy = hash01(s + 2u);
        const float hs = hash01(s + 3u);
        const float hc = hash01(s + 4u);
        const float hp = hash01(s + 5u);
        const float tw = time * (0.25f + hs * 0.35f) + hp * 6.283f;
        const float x = (hx * 2.0f - 1.0f) * 22.0f + std::sin(tw) * 0.8f;
        const float z = (hz * 2.0f - 1.0f) * 15.0f + std::cos(tw * 0.8f) * 0.8f;
        const float speed = 0.16f + hs * 0.30f;
        const float y = 0.25f + fract(hy + time * speed / 10.5f) * 10.5f;

        glm::vec3 col;
        if (hc < 0.42f) {
            col = glm::vec3(1.0f, 0.62f, 0.26f);
        } else if (hc < 0.68f) {
            col = glm::vec3(1.0f, 0.40f, 0.70f);
        } else if (hc < 0.88f) {
            col = glm::vec3(0.40f, 0.86f, 1.0f);
        } else {
            col = glm::vec3(0.72f, 0.55f, 1.0f);
        }
        const float twinkle = 0.5f + 0.5f * std::sin(time * (1.2f + hs * 1.8f) + hp * 6.283f);
        const float alpha = 0.22f + 0.52f * twinkle;
        const float size = 0.045f + 0.10f * hz * hs * 2.0f;
        RenderObject p;
        p.mesh = &prims::cube();
        p.model = glm::translate(glm::mat4(1.0f), glm::vec3(x, y, z)) *
                  glm::scale(glm::mat4(1.0f), glm::vec3(size));
        p.color = glm::vec4(col, alpha);
        p.alpha = alpha;
        p.emissive = 1.4f;
        p.castShadow = false;
        transparent.push_back(p);
    }
}

// ============================================================================
// 大锅：沸腾气泡（不透明发光）+ 蒸汽（透明）
// ============================================================================

void AlchemyLab::emitCauldrons(std::vector<RenderObject>& opaque, std::vector<RenderObject>& transparent,
                               float time) const {
    for (size_t ci = 0; ci < mCauldrons.size(); ++ci) {
        const CauldronFx& c = mCauldrons[ci];
        for (int b = 0; b < 6; ++b) {
            const unsigned int s = static_cast<unsigned int>(ci * 53u + b * 11u + 3u);
            const float h0 = hash01(s);
            const float h1 = hash01(s + 1u);
            const float h2 = hash01(s + 2u);
            const float ph = fract(h1 + time * (0.35f + 0.30f * h0));
            const float ang = h2 * 2.0f * kPi + time * (0.3f + 0.3f * h0);
            const float rad = c.radius * (0.12f + 0.72f * h0);
            const float size = (0.11f + 0.10f * h2) * (1.0f - ph * 0.55f);
            RenderObject bub;
            bub.mesh = &prims::sphere();
            const glm::vec3 bp = c.center + glm::vec3(std::sin(ang) * rad, (ph - 0.35f) * 0.42f, std::cos(ang) * rad);
            bub.model = glm::translate(glm::mat4(1.0f), bp) * glm::scale(glm::mat4(1.0f), glm::vec3(size * 2.0f));
            bub.color = glm::vec4(glm::mix(c.color, glm::vec3(1.0f), 0.45f), 1.0f);
            bub.emissive = 0.95f;
            bub.specular = 0.4f;
            bub.castShadow = false;
            opaque.push_back(bub);
        }
        for (int s2 = 0; s2 < 4; ++s2) {
            const unsigned int s = static_cast<unsigned int>(ci * 71u + s2 * 17u + 9u);
            const float h0 = hash01(s);
            const float h1 = hash01(s + 1u);
            const float ph = fract(h0 + time * 0.16f);
            const float drift = std::sin(time * 0.7f + h1 * 6.283f) * 0.35f;
            RenderObject puff;
            puff.mesh = &prims::sphere();
            const glm::vec3 pp = c.center + glm::vec3(drift, 0.18f + ph * 1.75f, drift * 0.6f);
            const float d = 0.5f + 1.15f * ph;
            puff.model = glm::translate(glm::mat4(1.0f), pp) * glm::scale(glm::mat4(1.0f), glm::vec3(d));
            const float alpha = 0.15f * (1.0f - ph);
            puff.color = glm::vec4(0.62f, 0.86f, 0.84f, alpha);
            puff.alpha = alpha;
            puff.emissive = 0.55f;
            puff.castShadow = false;
            transparent.push_back(puff);
        }
    }
}

} // namespace kese
