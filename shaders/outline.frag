#version 450 core
// 屏幕空间描边：深度不连续 ∪ 法线不连续（两种判据取并集，必须 OR）
// 深度判据一：邻域重建位置相对「中心像素切平面」的有符号距离 > eps
//   —— 中心平面法线直接取 MRT 的视空间法线（不用 dFdx/dFdy 叉积，silhouette 处导数是脏的）
//   —— 掠射面上偏差恒为 0，抑制整片黑边
// 深度判据二（粗判据）：|depthDiff| > eps_coarse，只负责捞远处薄几何（薄墙、栏杆、敌人武器边缘）
// eps = base × (1080/height) × max(1, depth / ref)，单位是视图空间（米）
// 分辨率项方向：像素越小（分辨率越高）→ 世界空间容差越小，否则 4K 会漏边、720p 会把掠射黑带放回来
in vec2 vUv;
layout(location = 0) out vec4 oColor;

uniform sampler2D uColorTex;
uniform sampler2D uDepthTex;
uniform sampler2D uNormalTex;
uniform mat4 uInvProj;
uniform vec2 uTexelSize;
uniform float uWidth;         // 描边宽度（像素，默认 1.5）
uniform float uDepthEps;      // 1080p 下的基准 epsilon（米），建议 0.02–0.04
uniform float uDepthRef;      // 参考距离（米）
uniform float uDepthCoarse;   // 1080p 粗判据基准（米），比 uDepthEps 大一个量级
uniform float uNormalEps;     // 法线判据阈值
uniform float uResScale;      // 1080 / 当前高度：高分辨率像素更小，世界空间阈值应更小
uniform int   uDebugMode;     // 1 = 描边来源调试（红=平面项 蓝=粗深度项 绿=法线项）
uniform vec3 uOutlineColor;

float depthAt(vec2 uv) { return texture(uDepthTex, uv).r; }
vec3 normalAt(vec2 uv) { return normalize(texture(uNormalTex, uv).xyz); }

// 由线性深度反推视空间位置
vec3 viewPos(vec2 uv, float depth) {
    vec4 clip = vec4(uv * 2.0 - 1.0, -1.0, 1.0);
    vec4 v = uInvProj * clip;
    v.xyz /= v.w;
    float t = depth / max(-v.z, 1.0e-6);
    return v.xyz * t;
}

void main() {
    vec3 base = texture(uColorTex, vUv).rgb;
    float d0 = depthAt(vUv);
    vec3 n0 = normalAt(vUv);

    if (d0 > 1.0e5 || d0 <= 0.0) {
        oColor = vec4(base, 1.0);
        return;
    }

    const float depthScale = max(1.0, d0 / max(uDepthRef, 0.001));
    const float eps = uDepthEps * uResScale * depthScale;
    // 粗判据只捞「远处薄几何」：掠射面上每像素深度跳变 ∝ depth²，所以阈值也按 depth² 放大，
    // 否则贴地/贴墙的掠射面会被整片判成边（V0 首版的实测问题）
    const float epsCoarse = min(uDepthCoarse * uResScale * depthScale * depthScale, 6.0);
    const vec3 p0 = viewPos(vUv, d0);
    const vec2 o = uTexelSize * max(uWidth, 0.25);

    // 4 邻域足够
    const vec2 kOffsets[4] = vec2[4](
        vec2( 1.0,  0.0), vec2(-1.0,  0.0),
        vec2( 0.0,  1.0), vec2( 0.0, -1.0)
    );

    bool ePlane = false;
    bool eCoarse = false;
    bool eNormal = false;
    for (int i = 0; i < 4; ++i) {
        vec2 uv = vUv + kOffsets[i] * o;
        float d = depthAt(uv);
        if (d > 1.0e5 || d <= 0.0) {
            continue;
        }
        // 判据一：有符号距离超阈值（对掠射面无误报）
        const float signedPlaneDist = dot(viewPos(uv, d) - p0, n0);
        if (abs(signedPlaneDist) > eps) {
            ePlane = true;
        }
        // 判据二：粗深度差，兜住远处薄几何
        if (abs(d - d0) > epsCoarse) {
            eCoarse = true;
        }
        // 判据三：法线不连续
        if (1.0 - dot(normalAt(uv), n0) > uNormalEps) {
            eNormal = true;
        }
    }

    if (uDebugMode != 0) {
        // 调试视图：标出每条边由哪个判据触发，便于关卡改几何后回归排查
        vec3 dbg = base * 0.22;
        if (ePlane)  dbg += vec3(1.00, 0.10, 0.10) * 0.90;
        if (eCoarse) dbg += vec3(0.10, 0.40, 1.00) * 0.90;
        if (eNormal) dbg += vec3(0.10, 0.95, 0.30) * 0.90;
        oColor = vec4(clamp(dbg, 0.0, 1.0), 1.0);
        return;
    }

    const float edge = (ePlane || eCoarse || eNormal) ? 1.0 : 0.0;
    oColor = vec4(mix(base, uOutlineColor, edge), 1.0);
}
