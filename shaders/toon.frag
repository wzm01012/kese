#version 450 core
// 卡通材质：半兰伯特 3 阶色阶（可关）+ 单阶硬高光 + 硬边阴影
in vec3 vWorldPos;
in vec3 vNormalWorld;
in vec3 vNormalView;
in vec2 vUv;
in float vViewDepth;

#include "common.glsl"

layout(location = 0) out vec4 oColor;   // 颜色
layout(location = 1) out vec4 oNormal;  // 视空间法线
layout(location = 2) out vec4 oDepth;   // 线性深度（视空间 z）

uniform sampler2D uShadowMap;
uniform int uBanding;   // 1 = 3 阶色阶分段；0 = 连续过渡（V1.4.9 默认关）

void main() {
    vec3 n = normalize(vNormalWorld);
    vec3 l = normalize(-uLightDir.xyz);
    vec3 v = normalize(uCameraPos.xyz - vWorldPos);

    float lambert = halfLambert(n, l);
    // 关色阶时用同一亮度区间的连续斜坡，避免暗部塌掉，且不产生分段
    float band = (uBanding != 0) ? toonStep3(lambert) : (0.45 + 0.55 * lambert);
    float shadow = sampleShadow(uShadowMap, vWorldPos, n);

    vec3 base = uBaseColor.rgb;
    vec3 ambient = hemisphereAmbient(n);   // 半球环境光，保证暗部不塌成全黑
    vec3 lit = base * (ambient + band * uLightColor.rgb * uLightDir.w * mix(0.42, 1.0, shadow));

    // 高光单独阶化：只要越过阈值就给一整阶，不做平滑
    vec3 h = normalize(l + v);
    float spec = pow(max(dot(n, h), 0.0), 48.0);
    float specBand = smoothstep(0.5, 0.53, spec) * shadow * uMatParams.w;
    lit += vec3(specBand) * uLightColor.rgb;

    // 自发光
    lit += base * uMatParams.x;

    oColor = vec4(lit, 1.0);
    oNormal = vec4(normalize(vNormalView), 1.0);
    oDepth = vec4(vViewDepth, 0.0, 0.0, 1.0);
}
