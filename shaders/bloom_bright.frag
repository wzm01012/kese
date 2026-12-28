#version 450 core
// V1.10.39：bloom 亮部提取（半分辨率，4 点采样抗闪烁）
in vec2 vUv;
layout(location = 0) out vec4 oColor;

uniform sampler2D uSource;
uniform vec2 uTexel;
uniform float uThreshold;

void main() {
    vec2 o = uTexel * 0.5;
    vec3 c = texture(uSource, vUv + vec2(-o.x, -o.y)).rgb +
             texture(uSource, vUv + vec2(o.x, -o.y)).rgb +
             texture(uSource, vUv + vec2(-o.x, o.y)).rgb +
             texture(uSource, vUv + vec2(o.x, o.y)).rgb;
    c *= 0.25;
    float l = dot(c, vec3(0.299, 0.587, 0.114));
    float w = smoothstep(uThreshold, uThreshold + 0.22, l);
    // 只保留超出阈值的部分，避免整体提亮
    vec3 bright = c * w;
    oColor = vec4(bright, 1.0);
}
