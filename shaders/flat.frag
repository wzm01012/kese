#version 450 core
// 调试用 flat 材质：只做常规兰伯特 + 硬阴影，不带高光
in vec3 vWorldPos;
in vec3 vNormalWorld;

#include "common.glsl"

layout(location = 0) out vec4 oColor;

uniform sampler2D uShadowMap;

void main() {
    vec3 n = normalize(vNormalWorld);
    vec3 l = normalize(-uLightDir.xyz);
    float shadow = sampleShadow(uShadowMap, vWorldPos, n);
    float ndl = max(dot(n, l), 0.0) * mix(0.42, 1.0, shadow);
    vec3 color = uBaseColor.rgb * (hemisphereAmbient(n) + ndl * uLightColor.rgb * uLightDir.w);
    color += uBaseColor.rgb * uMatParams.x;

    oColor = vec4(color, 1.0);
}
