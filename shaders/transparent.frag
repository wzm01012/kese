#version 450 core
// 透明队列：只写颜色，远到近、关深度写
#include "common.glsl"

layout(location = 0) out vec4 oColor;

void main() {
    vec3 c = uBaseColor.rgb * (1.0 + uMatParams.x);
    oColor = vec4(c, uMatParams.y);
}
