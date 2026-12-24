// 公共声明：相机 UBO / 材质 UBO / 公共光照函数
// 所有着色器共享同一份内存布局，C++ 端见 Pipeline.cpp 的 CameraBlock / MaterialBlock

layout(std140, binding = 0) uniform CameraBlock {
    mat4 uView;
    mat4 uProj;
    mat4 uViewProj;
    mat4 uLightViewProj;
    vec4 uCameraPos;    // xyz = 相机世界坐标
    vec4 uLightDir;     // xyz = 光线传播方向（指向场景），w = 光照强度
    vec4 uLightColor;   // rgb = 平行光颜色
    vec4 uCamParams;    // x = 时间, y = 曝光, z = 描边基准宽度, w = 阴影开关
};

layout(std140, binding = 1) uniform MaterialBlock {
    mat4 uModel;
    mat4 uNormalMat;
    vec4 uBaseColor;
    vec4 uMatParams;    // x = 自发光, y = 不透明度, z = 无光照标记, w = 高光强度
};

// 半球环境光：天空色 / 地面色，按法线朝上程度插值（直接进光照，不加 pass、不加 shadow map）
uniform vec3 uAmbientSky;      // 半球环境光·天空色（C++ 侧可配）
uniform vec3 uAmbientGround;   // 半球环境光·地面色（C++ 侧可配）

// V1.10.29：距离雾（x = 密度 1/m，y = 起始距离 m），只改颜色
uniform vec3 uFogColor;
uniform vec4 uFogParams;

vec3 applyFog(vec3 color, float dist) {
    if (uFogParams.x <= 0.0) return color;
    float f = 1.0 - exp(-uFogParams.x * max(dist - uFogParams.y, 0.0));
    return mix(color, uFogColor, clamp(f, 0.0, 0.85));
}

vec3 hemisphereAmbient(vec3 n) {
    return mix(uAmbientGround, uAmbientSky, n.y * 0.5 + 0.5);
}

// 半兰伯特
float halfLambert(vec3 n, vec3 l) {
    return dot(n, l) * 0.5 + 0.5;
}

// 3 阶色阶：阶梯边界过渡宽度 0.03（说明要求 0.02–0.05）
float toonStep3(float x) {
    float a = smoothstep(0.345, 0.375, x);
    float b = smoothstep(0.665, 0.695, x);
    return 0.45 + 0.30 * a + 0.25 * b;
}

// 硬边阴影采样（不做 PCF）：返回 0（被遮挡）或 1（受光）
// 背光面直接返回受光（该面本来就只有最暗阶），并用法线偏移 + 斜率偏移抑制掠射角走样
float sampleShadow(sampler2D shadowMap, vec3 worldPos, vec3 normal) {
    if (uCamParams.w < 0.5) {
        return 1.0;
    }
    vec3 l = normalize(-uLightDir.xyz);
    float ndl = dot(normal, l);
    if (ndl < 0.08) {
        return 1.0;
    }
    float slope = clamp(1.0 - ndl, 0.0, 1.0);
    vec3 offsetPos = worldPos + normal * (0.02 + 0.12 * slope);
    vec4 lp = uLightViewProj * vec4(offsetPos, 1.0);
    vec3 pc = lp.xyz / max(lp.w, 1e-5);
    pc = pc * 0.5 + 0.5;
    if (pc.x < 0.0 || pc.x > 1.0 || pc.y < 0.0 || pc.y > 1.0 || pc.z > 1.0) {
        return 1.0;
    }
    float depth = texture(shadowMap, pc.xy).r;
    float bias = 0.0012 + 0.006 * slope;
    return (pc.z - bias > depth) ? 0.0 : 1.0;
}
