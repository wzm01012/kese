#version 450 core
// 调试用 flat 材质：不做色阶，只做常规兰伯特 + 硬阴影，输出同一套 MRT
in vec3 vWorldPos;
in vec3 vNormalWorld;
in vec3 vNormalView;
in vec2 vUv;
in float vViewDepth;

#include "common.glsl"

layout(location = 0) out vec4 oColor;
layout(location = 1) out vec4 oNormal;
layout(location = 2) out vec4 oDepth;

uniform sampler2D uShadowMap;
uniform sampler2D uAlbedo;

void main() {
    vec3 n = normalize(vNormalWorld);
    vec3 l = normalize(-uLightDir.xyz);
    float shadow = sampleShadow(uShadowMap, vWorldPos, n);
    float ndl = max(dot(n, l), 0.0) * mix(0.42, 1.0, shadow);
    vec3 albedo = uBaseColor.rgb * texture(uAlbedo, vUv).rgb;
    vec3 color = albedo * (hemisphereAmbient(n) + ndl * uLightColor.rgb * uLightDir.w);
    color += albedo * uMatParams.x;
    color = applyFog(color, vViewDepth);

    oColor = vec4(color, 1.0);
    oNormal = vec4(normalize(vNormalView), 1.0);
    oDepth = vec4(vViewDepth, 0.0, 0.0, 1.0);
}
