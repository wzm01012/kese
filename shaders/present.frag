#version 450 core

in vec2 vUv;
layout(location = 0) out vec4 oColor;

uniform sampler2D uSource;

void main() {
    // 最终画面拷贝：用全屏 quad 代替 glBlitFramebuffer，避免部分驱动 blit 静默失败
    oColor = vec4(texture(uSource, vUv).rgb, 1.0);
}
