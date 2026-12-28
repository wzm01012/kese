#version 450 core
// V1.10.39：bloom 高斯模糊（可分离，9 抽样；uDir 决定横向/纵向）
in vec2 vUv;
layout(location = 0) out vec4 oColor;

uniform sampler2D uSource;
uniform vec2 uDir;   // 已乘以 1/分辨率

void main() {
    const float w0 = 0.2270270270;
    const float w1 = 0.1945945946;
    const float w2 = 0.1216216216;
    const float w3 = 0.0540540541;
    const float w4 = 0.0162162162;
    vec3 c = texture(uSource, vUv).rgb * w0;
    c += (texture(uSource, vUv + uDir * 1.0).rgb + texture(uSource, vUv - uDir * 1.0).rgb) * w1;
    c += (texture(uSource, vUv + uDir * 2.0).rgb + texture(uSource, vUv - uDir * 2.0).rgb) * w2;
    c += (texture(uSource, vUv + uDir * 3.0).rgb + texture(uSource, vUv - uDir * 3.0).rgb) * w3;
    c += (texture(uSource, vUv + uDir * 4.0).rgb + texture(uSource, vUv - uDir * 4.0).rgb) * w4;
    oColor = vec4(c, 1.0);
}
