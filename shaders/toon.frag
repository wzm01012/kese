#version 450 core
// 卡通材质：半兰伯特 3 阶色阶 + 单阶硬高光 + 硬边阴影
in vec3 vWorldPos;
in vec3 vNormalWorld;
in vec3 vNormalView;
in vec2 vUv;
in float vViewDepth;

#include "common.glsl"
#include "pbr.glsl"

layout(location = 0) out vec4 oColor;   // 颜色
layout(location = 1) out vec4 oNormal;  // 视空间法线
layout(location = 2) out vec4 oDepth;   // 线性深度（视空间 z）

uniform sampler2D uShadowMap;
uniform sampler2D uAlbedo;   // 反照率贴图：无贴图时绑定 1x1 白图，平色路径结果不变
uniform sampler2D uNormalMap;
uniform sampler2D uSpecMap;
uniform sampler2D uEmissiveMap;

void main() {
    vec3 n = normalize(vNormalWorld);
    vec3 l = normalize(-uLightDir.xyz);
    vec3 v = normalize(uCameraPos.xyz - vWorldPos);

    vec3 base = uBaseColor.rgb * texture(uAlbedo, vUv).rgb;
    float shadow = sampleShadow(uShadowMap, vWorldPos, n);

    // V1.10.39：武器贴图 PBR（卡通模式下同样生效，避免切到 Toon 后武器变回平色）
    if (uMatParams2.x > 0.5) {
        vec3 nrmTex = texture(uNormalMap, vUv).rgb * 2.0 - 1.0;
        nrmTex.xy *= uMatParams2.w;
        vec3 np = normalize(buildTbn(n, vWorldPos, vUv) * nrmTex);
        vec4 sp = texture(uSpecMap, vUv);
        float rough = clamp(sp.r * uMatParams2.y, 0.04, 1.0);
        float metal = clamp(sp.g * uMatParams2.z, 0.0, 1.0);
        vec3 lit = pbrAmbient(base, np, v, rough, metal);
        lit += pbrDirect(base, np, v, l, rough, metal, shadow);
        lit += texture(uEmissiveMap, vUv).rgb * max(uMatParams.x, 0.0) * 1.6;
        lit = applyFog(lit, vViewDepth);
        oColor = vec4(lit, 1.0);
        oNormal = vec4(normalize(vNormalView), 1.0);
        oDepth = vec4(vViewDepth, 0.0, 0.0, 1.0);
        return;
    }

    float lambert = halfLambert(n, l);
    float band = toonStep3(lambert);                 // 0.45 / 0.75 / 1.0
    vec3 ambient = hemisphereAmbient(n);

    // V1.10.42：材质层次（不加 pass、不改几何）——
    // ① 接触阴影：贴地压暗，物件"站"在地上，不再像浮在平面上
    // ② 微观色差：世界坐标正弦噪声，打破大面积平色（墙面 / 地面 / 木箱）
    // ③ 冷色边缘光：轮廓处补一层环境反射，暗部也有体积
    float heightAo = mix(0.60, 1.0, smoothstep(0.0, 1.9, vWorldPos.y));
    float grain = sin(vWorldPos.x * 7.7) * sin(vWorldPos.z * 6.3) * 0.5 +
                  sin(vWorldPos.z * 5.1 + 1.7) * sin(vWorldPos.y * 8.3) * 0.5;
    float micro = 1.0 + grain * 0.115;
    base *= micro * heightAo;

    // 环境光按高度分层：贴地偏暖偏暗、高处偏冷偏亮（假 AO + 大气层次）
    ambient *= mix(0.76, 1.12, smoothstep(0.0, 4.2, vWorldPos.y));

    vec3 lit = base * (ambient + band * uLightColor.rgb * uLightDir.w * mix(0.42, 1.0, shadow));

    // 冷色边缘光：暗部也有体积感
    float rim = pow(1.0 - max(dot(n, v), 0.0), 2.4);
    lit += mix(vec3(0.50, 0.66, 0.92), uLightColor.rgb, 0.25) * rim * (0.15 + 0.24 * shadow) * (0.4 + 0.6 * band);
    // 地面反弹：朝下的面收到一点点暖色反射，避免死黑
    float bounce = smoothstep(0.2, 0.9, -n.y);
    lit += base * vec3(0.26, 0.19, 0.12) * bounce * 0.6;

    // 高光单独阶化：只要越过阈值就给一整阶，不做平滑
    vec3 h = normalize(l + v);
    float spec = pow(max(dot(n, h), 0.0), 48.0);
    float specBand = smoothstep(0.5, 0.53, spec) * shadow * uMatParams.w;
    lit += vec3(specBand) * uLightColor.rgb;

    // 自发光
    lit += base * uMatParams.x;
    lit = applyFog(lit, vViewDepth);   // V1.10.29：距离雾

    oColor = vec4(lit, 1.0);
    oNormal = vec4(normalize(vNormalView), 1.0);
    oDepth = vec4(vViewDepth, 0.0, 0.0, 1.0);
}
