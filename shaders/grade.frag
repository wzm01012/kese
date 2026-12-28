#version 450 core
// 后处理末段：色阶（对比度/饱和/轻微提亮）+ 暗角 + V1.10.39 bloom 叠加，然后交给 ImGui 上屏
in vec2 vUv;
layout(location = 0) out vec4 oColor;

uniform sampler2D uSource;
uniform sampler2D uBloom;
uniform float uBloomStrength;
uniform float uSaturation;
uniform float uContrast;
uniform float uVignette;

void main() {
    vec3 c = texture(uSource, vUv).rgb;
    if (uBloomStrength > 0.0) {
        c += texture(uBloom, vUv).rgb * uBloomStrength;
    }

    c = (c - 0.5) * uContrast + 0.5;
    float l = dot(c, vec3(0.299, 0.587, 0.114));
    c = mix(vec3(l), c, uSaturation);

    vec2 q = (vUv - 0.5) * vec2(1.0, 1.0);
    float vig = smoothstep(0.92, 0.28, length(q) * 1.32);
    c *= mix(1.0 - uVignette, 1.0, vig);

    oColor = vec4(clamp(c, 0.0, 1.0), 1.0);
}
