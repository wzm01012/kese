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
    // V1.10.39：PBR 开关（x=1 才走贴图 PBR 分支；旧物件为 0，逐像素不变）
    // y = 粗糙度倍率, z = 金属度倍率, w = 法线强度
    vec4 uMatParams2;
    // V1.10.42：敌人分段变形（x=走路相位 y=攻击权重 z=受击权重 w=体型档，0=不启用）
    vec4 uAnim;
    vec4 uAnimSeg;    // x = 脚底局部 Y, y = 局部身高, z = 髋部比例
};

// 半球环境光：天空色 / 地面色，按法线朝上程度插值（直接进光照，不加 pass、不加 shadow map）
uniform vec3 uAmbientSky;      // 半球环境光·天空色（C++ 侧可配）
uniform vec3 uAmbientGround;   // 半球环境光·地面色（C++ 侧可配）

// V1.10.29：距离雾（x = 密度 1/m，y = 起始距离 m），只改颜色
uniform vec3 uFogColor;
uniform vec4 uFogParams;
// V1.10.39：软阴影开关（1 = 3x3 PCF），由 GameParams.softShadows 控制
uniform float uShadowSoft;
// V1.10.39：手持武器强制受光（第一人称模型不该被身后墙体的阴影压黑）
uniform float uForceLit;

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

// 硬边阴影采样（单次采样）；uShadowSoft > 0.5 时走 3x3 PCF 软阴影（V1.10.39）
// 背光面直接返回受光（该面本来就只有最暗阶），并用法线偏移 + 斜率偏移抑制掠射角走样
float sampleShadow(sampler2D shadowMap, vec3 worldPos, vec3 normal) {
    if (uCamParams.w < 0.5 || uForceLit > 0.5) {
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
    float bias = 0.0012 + 0.006 * slope;
    if (uShadowSoft < 0.5) {
        float depth = texture(shadowMap, pc.xy).r;
        return (pc.z - bias > depth) ? 0.0 : 1.0;
    }
    // 3x3 PCF：纹素 1/2048，半径 1.1 texel；返回 0–1 的连续遮挡比
    const float texel = 1.0 / 2048.0;
    float lit = 0.0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            vec2 off = vec2(float(x), float(y)) * texel * 1.1;
            float depth = texture(shadowMap, pc.xy + off).r;
            lit += (pc.z - bias > depth) ? 0.0 : 1.0;
        }
    }
    return lit / 9.0;
}

// 菲涅尔（Schlick）
vec3 fresnelSchlick(vec3 f0, float cosTheta) {
    return f0 + (vec3(1.0) - f0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

// V1.10.39：金属/粗糙度贴图 PBR（Blinn-Phong 归一化 + 菲涅尔 + 半球环境）
// albedo / n / v / l 均为世界空间；shadow = 0–1；rough/metal 来自 spec 贴图。
vec3 pbrDirect(vec3 albedo, vec3 n, vec3 v, vec3 l, float rough, float metal, float shadow) {
    float ndl = max(dot(n, l), 0.0);
    vec3 h = normalize(l + v);
    float ndh = max(dot(n, h), 0.0);
    float vdh = max(dot(v, h), 0.0);
    float shininess = mix(220.0, 6.0, clamp(rough, 0.0, 1.0));
    float specTerm = pow(ndh, shininess) * (shininess + 8.0) / 25.133;
    vec3 f0 = mix(vec3(0.04), albedo, metal);
    vec3 f = fresnelSchlick(f0, vdh);
    // 非物理的“包裹光”：金属件背光面也保留一点自身颜色，避免第一人称武器糊成黑块
    vec3 diffuse = albedo * (1.0 - metal * 0.62) * (ndl * 0.78 + 0.22);
    vec3 spec = f * specTerm * ndl * mix(0.35, 1.0, shadow);
    return (diffuse + spec) * uLightColor.rgb * uLightDir.w * mix(0.42, 1.0, shadow);
}

// 环境项：金属用反射方向的半球光当廉价环境反射，非金属用漫反射环境
vec3 pbrAmbient(vec3 albedo, vec3 n, vec3 v, float rough, float metal) {
    vec3 f0 = mix(vec3(0.04), albedo, metal);
    vec3 r = reflect(-v, n);
    vec3 env = hemisphereAmbient(r);
    // 环境项刻意比物理值亮一点：第一人称金属件在暗场景里不能糊成黑块
    vec3 ambient = hemisphereAmbient(n) * albedo * (1.0 - metal * 0.45) * 1.75;
    vec3 envSpec = env * f0 * (1.0 - rough) * (0.55 + 0.45 * metal) * 2.10;
    // 第一人称补光：贴图基色抬一档 + 视角边缘提亮，暗场景里枪身侧壁不至于糊成黑块
    float rim = pow(1.0 - clamp(dot(n, v), 0.0, 1.0), 3.0);
    return ambient + envSpec + albedo * 0.20 + albedo * rim * 0.50;
}
