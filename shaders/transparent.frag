#version 450 core
// 透明队列：只写颜色（不写 MRT 法线/深度），远到近、关深度写
in vec3 vWorldPos;
in vec3 vNormalWorld;
in vec3 vNormalView;
in vec2 vUv;
in float vViewDepth;

#include "common.glsl"

layout(location = 0) out vec4 oColor;

uniform sampler2D uAlbedo;   // 无贴图时绑定 1x1 白图

void main() {
    vec3 c = uBaseColor.rgb * texture(uAlbedo, vUv).rgb * (1.0 + uMatParams.x);
    c = applyFog(c, vViewDepth);
    oColor = vec4(c, uMatParams.y);
}
