#version 450 core
// 公共顶点着色器：toon / flat / transparent 共用同一份顶点输入布局
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUv;

#include "common.glsl"

out vec3 vWorldPos;
out vec3 vNormalWorld;
out vec3 vNormalView;
out vec2 vUv;
out float vViewDepth;

// V1.10.42：敌人分段变形（轻量程序化骨骼）——不改模型、不改碰撞与攻击时序，
// 只按局部高度权重做「腿摆 / 手臂反摆 / 躯干起伏 / 攻击前倾 / 受击抖动」。
// uAnim.z（受击）驱动高频侧抖，uAnim.x（走路相位）驱动步态。
void applyEnemyDeform(inout vec3 p) {
    if (uAnim.w < 0.5) return;
    const float PI = 3.14159265;
    float amp = (uAnim.w > 2.5) ? 1.30 : ((uAnim.w > 1.5) ? 1.12 : 1.0);   // 小怪 / 精英 / 首领
    float h = max(uAnimSeg.y, 1.0e-3);
    float y = clamp((p.y - uAnimSeg.x) / h, 0.0, 1.0);
    float side = (p.x < 0.0) ? -1.0 : 1.0;

    float legW = smoothstep(0.62, 0.02, y);
    float armW = smoothstep(0.16, 0.32, abs(p.x)) * smoothstep(0.30, 0.52, y) * (1.0 - smoothstep(0.70, 0.86, y));
    float torsoW = smoothstep(0.18, 0.42, y) * (1.0 - smoothstep(0.74, 0.94, y));
    float headW = smoothstep(0.80, 0.96, y);

    float stepPhase = sin(uAnim.x);
    float stride = 0.130 * amp;
    p.z += stepPhase * side * stride * legW;          // 左右腿反相前后摆
    p.y += max(0.0, stepPhase * side) * 0.065 * amp * legW;   // 迈步的那条腿抬脚（避免滑步感）
    p.z -= stepPhase * side * stride * 0.85 * armW;   // 手臂与同侧腿反相
    p.y += (0.5 - 0.5 * cos(uAnim.x * 2.0)) * 0.028 * amp * torsoW;   // 每步一次起伏

    float lean = uAnim.y * 0.22 - uAnim.z * 0.18;     // 攻击前倾 / 受击后仰（绕髋部）
    p.z += lean * (y - 0.42) * 1.35 * (torsoW + headW * 0.6);
    p.x += uAnim.z * 0.045 * sin(uAnim.z * 26.0 + y * 5.0) * amp;     // 受击侧抖
    p.y -= uAnim.z * 0.028 * headW;
}

void main() {
    vec3 pos = aPos;
    applyEnemyDeform(pos);
    vec4 world = uModel * vec4(pos, 1.0);
    vec4 view = uView * world;
    gl_Position = uProj * view;

    vWorldPos = world.xyz;
    vNormalWorld = normalize(mat3(uNormalMat) * aNormal);
    vNormalView = normalize(mat3(uView) * vNormalWorld);
    vUv = aUv;
    vViewDepth = -view.z;
}
