#version 450 core
// 默认材质：常规兰伯特 + 硬阴影 + 轻高光；V1.10.39 起支持金属/粗糙度贴图 PBR 分支
in vec3 vWorldPos;
in vec3 vNormalWorld;
in vec3 vNormalView;
in vec2 vUv;
in float vViewDepth;

#include "common.glsl"
#include "pbr.glsl"

layout(location = 0) out vec4 oColor;
layout(location = 1) out vec4 oNormal;
layout(location = 2) out vec4 oDepth;

uniform sampler2D uShadowMap;
uniform sampler2D uAlbedo;
uniform sampler2D uNormalMap;    // 切线空间法线（默认 1x1 平法线）
uniform sampler2D uSpecMap;      // R=粗糙度 G=金属度
uniform sampler2D uEmissiveMap;  // 自发光（默认 1x1 黑）

void main() {
    vec3 n = normalize(vNormalWorld);
    vec3 l = normalize(-uLightDir.xyz);
    vec3 v = normalize(uCameraPos.xyz - vWorldPos);
    float shadow = sampleShadow(uShadowMap, vWorldPos, n);
    vec3 albedo = uBaseColor.rgb * texture(uAlbedo, vUv).rgb;
    vec3 color;

    if (uMatParams2.x > 0.5) {
        // —— 带贴图 PBR：武器专用（敌人与场景仍走旧分支，逐像素不变）——
        vec3 nrmTex = texture(uNormalMap, vUv).rgb * 2.0 - 1.0;
        nrmTex.xy *= uMatParams2.w;
        vec3 np = normalize(buildTbn(n, vWorldPos, vUv) * nrmTex);
        vec4 sp = texture(uSpecMap, vUv);
        float rough = clamp(sp.r * uMatParams2.y, 0.04, 1.0);
        float metal = clamp(sp.g * uMatParams2.z, 0.0, 1.0);
        color = pbrAmbient(albedo, np, v, rough, metal);
        color += pbrDirect(albedo, np, v, l, rough, metal, shadow);
        color += texture(uEmissiveMap, vUv).rgb * max(uMatParams.x, 0.0) * 1.6;
        color = applyFog(color, vViewDepth);
        oColor = vec4(color, 1.0);
        oNormal = vec4(normalize(vNormalView), 1.0);
        oDepth = vec4(vViewDepth, 0.0, 0.0, 1.0);
        return;
    }

    float ndl = max(dot(n, l), 0.0) * mix(0.42, 1.0, shadow);
    color = albedo * (hemisphereAmbient(n) + ndl * uLightColor.rgb * uLightDir.w);

    // V1.10.39：轻量高光（按物件 specular 权重，敌人哑光 0.08 几乎不可见，金属地面/楼体更亮）
    if (uMatParams.w > 0.001) {
        vec3 h = normalize(l + v);
        float spec = pow(max(dot(n, h), 0.0), 42.0) * uMatParams.w * shadow * 0.45;
        color += vec3(spec) * uLightColor.rgb * uLightDir.w;
    }
    color += albedo * uMatParams.x;
    color = applyFog(color, vViewDepth);

    oColor = vec4(color, 1.0);
    oNormal = vec4(normalize(vNormalView), 1.0);
    oDepth = vec4(vViewDepth, 0.0, 0.0, 1.0);
}
