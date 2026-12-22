#version 450 core
// 公共顶点着色器：toon / flat / transparent 共用同一份顶点输入布局
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUv;

#include "common.glsl"

out vec3 vWorldPos;
out vec3 vNormalWorld;

void main() {
    vec4 world = uModel * vec4(aPos, 1.0);
    gl_Position = uProj * uView * world;

    vWorldPos = world.xyz;
    vNormalWorld = normalize(mat3(uNormalMat) * aNormal);
}
