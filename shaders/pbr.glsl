// V1.10.39：武器 PBR 专用（只用片元着色器，因为用到了 dFdx/dFdy）
// V1.10.39：用屏幕空间导数构造切线基（模型不带切线属性，省一份顶点数据）
mat3 buildTbn(vec3 n, vec3 worldPos, vec2 uv) {
    vec3 dp1 = dFdx(worldPos);
    vec3 dp2 = dFdy(worldPos);
    vec2 duv1 = dFdx(uv);
    vec2 duv2 = dFdy(uv);
    vec3 t = dp1 * duv2.y - dp2 * duv1.y;
    vec3 b = -dp1 * duv2.x + dp2 * duv1.x;
    if (dot(t, t) < 1e-12 || dot(b, b) < 1e-12) {
        return mat3(1.0);
    }
    t = normalize(t);
    b = normalize(b);
    vec3 nt = cross(t, b);
    // 保证副法线方向和几何法线同侧，否则法线贴图会“反凹”
    if (dot(nt, n) < 0.0) {
        nt = -nt;
    }
    return mat3(t, b, nt);
}

