#version 450 core
// 标准材质：半球环境光 + 平滑半兰伯特 + 平滑高光 + 硬边阴影
// V1.4.9：移除 3 阶色阶（明暗量化分段）与高光阶化，光照改为连续过渡
in vec3 vWorldPos;
in vec3 vNormalWorld;

#include "common.glsl"

layout(location = 0) out vec4 oColor;   // 颜色

uniform sampler2D uShadowMap;

void main() {
    vec3 n = normalize(vNormalWorld);
    vec3 l = normalize(-uLightDir.xyz);
    vec3 v = normalize(uCameraPos.xyz - vWorldPos);

    float lambert = halfLambert(n, l);
    float shadow = sampleShadow(uShadowMap, vWorldPos, n);

    vec3 base = uBaseColor.rgb;
    vec3 ambient = hemisphereAmbient(n);   // 半球环境光，保证暗部不塌成全黑
    vec3 lit = base * (ambient + lambert * uLightColor.rgb * uLightDir.w * mix(0.42, 1.0, shadow));

    // 高光：常规 Blinn-Phong 连续衰减，不再阶化
    vec3 h = normalize(l + v);
    float spec = pow(max(dot(n, h), 0.0), 48.0) * shadow * uMatParams.w;
    lit += vec3(spec) * uLightColor.rgb;

    // 自发光
    lit += base * uMatParams.x;

    oColor = vec4(lit, 1.0);
}
