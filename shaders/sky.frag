#version 450 core
// V1.10.39：程序化天空背景（只画颜色，不写深度/法线 MRT）
// 用逆视投影还原每个像素的视线方向，做“顶部色 → 地平线色”渐变 + 太阳/主光方向的光晕，
// 让室外三关有真正的远景层次，而不是一块纯色 clearColor。
in vec2 vUv;
layout(location = 0) out vec4 oColor;

uniform mat4 uInvViewProj;
uniform vec3 uCameraPos;
uniform vec3 uSkyTop;
uniform vec3 uSkyHorizon;
uniform vec3 uSunDir;      // 光线传播方向（指向场景），与光照一致
uniform vec3 uSunColor;

void main() {
    vec4 far = uInvViewProj * vec4(vUv * 2.0 - 1.0, 1.0, 1.0);
    vec3 dir = normalize(far.xyz / max(far.w, 1e-5) - uCameraPos);
    float up = clamp(dir.y, -1.0, 1.0);
    float t = pow(clamp(up, 0.0, 1.0), 0.55);
    vec3 c = mix(uSkyHorizon, uSkyTop, t);
    // 地平线以下压暗，避免镜头俯视时出现亮色地板底
    c = mix(uSkyHorizon * 0.72, c, smoothstep(-0.22, 0.05, up));
    // 主光方向的光晕（太阳 / 天光）
    float sun = pow(max(dot(dir, -normalize(uSunDir)), 0.0), 26.0);
    c += uSunColor * sun * 0.55;
    oColor = vec4(c, 1.0);
}
