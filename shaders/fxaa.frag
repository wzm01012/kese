#version 450 core
// FXAA（基于亮度边缘的简化版），MSAA 关闭，保持 1x
in vec2 vUv;
layout(location = 0) out vec4 oColor;

uniform sampler2D uSource;
uniform vec2 uTexelSize;

float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }

void main() {
    vec3 rgbM = texture(uSource, vUv).rgb;
    vec3 rgbN = texture(uSource, vUv + vec2(0.0, -uTexelSize.y)).rgb;
    vec3 rgbS = texture(uSource, vUv + vec2(0.0,  uTexelSize.y)).rgb;
    vec3 rgbW = texture(uSource, vUv + vec2(-uTexelSize.x, 0.0)).rgb;
    vec3 rgbE = texture(uSource, vUv + vec2( uTexelSize.x, 0.0)).rgb;

    float lumaM = luma(rgbM);
    float lumaN = luma(rgbN);
    float lumaS = luma(rgbS);
    float lumaW = luma(rgbW);
    float lumaE = luma(rgbE);

    float lumaMin = min(lumaM, min(min(lumaN, lumaS), min(lumaW, lumaE)));
    float lumaMax = max(lumaM, max(max(lumaN, lumaS), max(lumaW, lumaE)));
    float range = lumaMax - lumaMin;

    if (range < max(0.0312, lumaMax * 0.125)) {
        oColor = vec4(rgbM, 1.0);
        return;
    }

    vec3 rgbNW = texture(uSource, vUv + vec2(-uTexelSize.x, -uTexelSize.y)).rgb;
    vec3 rgbNE = texture(uSource, vUv + vec2( uTexelSize.x, -uTexelSize.y)).rgb;
    vec3 rgbSW = texture(uSource, vUv + vec2(-uTexelSize.x,  uTexelSize.y)).rgb;
    vec3 rgbSE = texture(uSource, vUv + vec2( uTexelSize.x,  uTexelSize.y)).rgb;

    float lumaNW = luma(rgbNW);
    float lumaNE = luma(rgbNE);
    float lumaSW = luma(rgbSW);
    float lumaSE = luma(rgbSE);

    vec2 dir;
    dir.x = -((lumaNW + lumaNE) - (lumaSW + lumaSE));
    dir.y =  ((lumaNW + lumaSW) - (lumaNE + lumaSE));

    float dirReduce = max((lumaNW + lumaNE + lumaSW + lumaSE) * 0.03125, 0.0078125);
    float rcp = 1.0 / (min(abs(dir.x), abs(dir.y)) + dirReduce);
    dir = clamp(dir * rcp, vec2(-8.0), vec2(8.0)) * uTexelSize;

    vec3 rgbA = 0.5 * (
        texture(uSource, vUv + dir * (1.0 / 3.0 - 0.5)).rgb +
        texture(uSource, vUv + dir * (2.0 / 3.0 - 0.5)).rgb);
    vec3 rgbB = rgbA * 0.5 + 0.25 * (
        texture(uSource, vUv - dir * 0.5).rgb +
        texture(uSource, vUv + dir * 0.5).rgb);

    float lumaB = luma(rgbB);
    oColor = vec4(((lumaB < lumaMin) || (lumaB > lumaMax)) ? rgbA : rgbB, 1.0);
}
