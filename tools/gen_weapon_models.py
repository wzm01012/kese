#!/usr/bin/env python3
"""生成 V1.10.39 的 8 把高清武器模型（*_hd.obj）。

为什么自制：V1.10.38 用的 CC0 低模只有平色、没有 UV/材质，放大到第一人称仍显粗糙；
外部带 PBR 贴图的枪械包来源和许可不可控，因此按团队规则改为本仓库程序化建模 + 程序化贴图
（CC0 / 公共领域，可商用，来源即本脚本）。

约定（与仓库既有逻辑保持一致，握持 / 悬浮 / 枪口挂点 / 弹道均不改）：
- 枪械：枪口朝本地 -Z、+Y 朝上（WeaponAssetDef.yawDeg = 180）；无人机沿用 yaw 0，镜头/枪口朝 +Z。
- 近战刀：刀刃长轴 = 本地 +Y（Viewmodel 近战分支按 +Y 挥砍）。
- 每个面写 uv，按 tools/weapon_atlas_def.py 的 4x4 图集分格落到对应材质；
  贴图由 tools/gen_weapon_textures.py 生成（albedo / normal / spec / emissive）。
- 单位是米，运行时 AssetLibrary::normalizeModel 仍会归一化（与旧资产同一条路径）。

用法：python3 tools/gen_weapon_models.py
"""
import math
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from weapon_atlas_def import M, cell_uv  # noqa: E402

OUT_DIR = os.path.join(ROOT, "assets", "weapons")
UV_SCALE = 1.30          # 每米重复 1.3 次图集格内图案（保证细节密度，且单面不跨格）


def _rot(p, deg):
    """绕 X→Y→Z 依次旋转（角度制）。"""
    x, y, z = p
    rx, ry, rz = (math.radians(a) for a in deg)
    if rx:
        c, s = math.cos(rx), math.sin(rx)
        y, z = y * c - z * s, y * s + z * c
    if ry:
        c, s = math.cos(ry), math.sin(ry)
        x, z = x * c + z * s, -x * s + z * c
    if rz:
        c, s = math.cos(rz), math.sin(rz)
        x, y = x * c - y * s, x * s + y * c
    return (x, y, z)


def _norm(v):
    ln = math.sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2])
    if ln < 1e-9:
        return (0.0, 1.0, 0.0)
    return (v[0] / ln, v[1] / ln, v[2] / ln)


def _sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def _cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


class Mesh:
    """面片构建器：每个面独立顶点（硬边），圆柱侧面用径向法线（平滑）。"""

    def __init__(self):
        self.v = []
        self.vt = []
        self.vn = []
        self.f = []          # (材质名, [(v, vt, vn), ...])
        self._seed = 7

    def _uvjitter(self, mat):
        self._seed = (self._seed * 1103515245 + 12345) & 0x7FFFFFFF
        a = (self._seed % 997) / 997.0
        b = ((self._seed >> 7) % 991) / 991.0
        return (a * 3.17 + 0.31, b * 2.73 + 0.17)

    def add_quad(self, mat, p0, p1, p2, p3, uv2d, n0=None, n1=None, n2=None, n3=None):
        """四点面（按顺序），uv2d = 4 个 (u,v) 局部坐标（米）。"""
        pts = [p0, p1, p2, p3]
        if n0 is None:
            n = _norm(_cross(_sub(p1, p0), _sub(p3, p0)))
            n0 = n1 = n2 = n3 = n
        ns = [n0, n1, n2, n3]
        ou, ov = self._uvjitter(mat)
        idx = []
        for p, uv, n in zip(pts, uv2d, ns):
            self.v.append(p)
            self.vn.append(n)
            self.vt.append(cell_uv(M[mat], uv[0] * UV_SCALE + ou, uv[1] * UV_SCALE + ov))
            idx.append(len(self.v))
        self.f.append((mat, [(idx[0], idx[0], idx[0]), (idx[1], idx[1], idx[1]),
                             (idx[2], idx[2], idx[2]), (idx[3], idx[3], idx[3])]))

    def add_tri(self, mat, p0, p1, p2, uv2d, n=None):
        if n is None:
            n = _norm(_cross(_sub(p1, p0), _sub(p2, p0)))
        ou, ov = self._uvjitter(mat)
        idx = []
        for p, uv in zip((p0, p1, p2), uv2d):
            self.v.append(p)
            self.vn.append(n)
            self.vt.append(cell_uv(M[mat], uv[0] * UV_SCALE + ou, uv[1] * UV_SCALE + ov))
            idx.append(len(self.v))
        self.f.append((mat, [(i, i, i) for i in idx]))

    # —— 基础体 ——
    def box(self, mat, center, size, rot=(0, 0, 0)):
        hx, hy, hz = size[0] * 0.5, size[1] * 0.5, size[2] * 0.5
        corners = [(-hx, -hy, -hz), (hx, -hy, -hz), (hx, hy, -hz), (-hx, hy, -hz),
                   (-hx, -hy, hz), (hx, -hy, hz), (hx, hy, hz), (-hx, hy, hz)]
        pts = [tuple(a + b for a, b in zip(_rot(c, rot), center)) for c in corners]
        # 面：-Z, +Z, -X, +X, -Y, +Y（外法线朝外）
        faces = [(0, 3, 2, 1), (4, 5, 6, 7), (0, 4, 7, 3), (1, 2, 6, 5), (0, 1, 5, 4), (3, 7, 6, 2)]
        uvs = [[(-hx, -hy), (-hx, hy), (hx, hy), (hx, -hy)],
               [(-hx, -hy), (hx, -hy), (hx, hy), (-hx, hy)],
               [(-hz, -hy), (-hz, hy), (hz, hy), (hz, -hy)],
               [(-hz, -hy), (hz, -hy), (hz, hy), (-hz, hy)],
               [(-hx, -hz), (-hx, hz), (hx, hz), (hx, -hz)],
               [(-hx, -hz), (hx, -hz), (hx, hz), (-hx, hz)]]
        for q, uv in zip(faces, uvs):
            self.add_quad(mat, pts[q[0]], pts[q[1]], pts[q[2]], pts[q[3]], uv)

    def octbox(self, mat, center, size, chamfer=0.01, rot=(0, 0, 0)):
        """XY 截面切角八边形，沿 Z 挤出（机匣/护木用，比方块更“有倒角”）。"""
        hx, hy, hz = size[0] * 0.5, size[1] * 0.5, size[2] * 0.5
        c = min(chamfer, min(hx, hy) * 0.45)
        prof = [(-hx + c, -hy), (hx - c, -hy), (hx, -hy + c), (hx, hy - c),
                (hx - c, hy), (-hx + c, hy), (-hx, hy - c), (-hx, -hy + c)]
        # 侧面
        for i in range(8):
            a = prof[i]
            b = prof[(i + 1) % 8]
            pa = _rot((a[0], a[1], -hz), rot)
            pb = _rot((b[0], b[1], -hz), rot)
            pc = _rot((b[0], b[1], hz), rot)
            pd = _rot((a[0], a[1], hz), rot)
            pa = tuple(x + y for x, y in zip(pa, center))
            pb = tuple(x + y for x, y in zip(pb, center))
            pc = tuple(x + y for x, y in zip(pc, center))
            pd = tuple(x + y for x, y in zip(pd, center))
            self.add_quad(mat, pa, pb, pc, pd, [(a[0], -hz), (b[0], -hz), (b[0], hz), (a[0], hz)])
        # 前后盖（扇形三角）
        for sign, z in ((1, -hz), (-1, hz)):
            ctr = tuple(x + y for x, y in zip(_rot((0.0, 0.0, z), rot), center))
            for i in range(8):
                a = prof[i]
                b = prof[(i + 1) % 8]
                pa = tuple(x + y for x, y in zip(_rot((a[0], a[1], z), rot), center))
                pb = tuple(x + y for x, y in zip(_rot((b[0], b[1], z), rot), center))
                n = _norm(_rot((0.0, 0.0, float(sign)), rot))
                if sign > 0:
                    self.add_tri(mat, ctr, pa, pb, [(a[0], a[1]), (b[0], b[1]), (0.0, 0.0)], n)
                else:
                    self.add_tri(mat, ctr, pb, pa, [(b[0], b[1]), (a[0], a[1]), (0.0, 0.0)], n)

    def cyl(self, mat, axis, center, radius, length, segs=20, rot=(0, 0, 0), inner=0.0,
            cap=True, smooth=True):
        """沿 axis('x'/'y'/'z') 的圆柱 / 圆管（inner>0 时是环形端面）。"""
        half = length * 0.5
        base_pts = []
        for i in range(segs):
            a = 2.0 * math.pi * i / segs
            base_pts.append((math.cos(a), math.sin(a)))
        ax = {"x": (1.0, 0.0, 0.0), "y": (0.0, 1.0, 0.0), "z": (0.0, 0.0, 1.0)}[axis]
        u_ax = {"x": (0.0, 0.0, 1.0), "y": (1.0, 0.0, 0.0), "z": (1.0, 0.0, 0.0)}[axis]
        w_ax = {"x": (0.0, 1.0, 0.0), "y": (0.0, 0.0, 1.0), "z": (0.0, 1.0, 0.0)}[axis]

        def place(cu, cw, along):
            p = (ax[0] * along + u_ax[0] * cu * radius + w_ax[0] * cw * radius,
                 ax[1] * along + u_ax[1] * cu * radius + w_ax[1] * cw * radius,
                 ax[2] * along + u_ax[2] * cu * radius + w_ax[2] * cw * radius)
            return tuple(x + y for x, y in zip(_rot(p, rot), center))

        def normal(cu, cw, along):
            p = (u_ax[0] * cu + w_ax[0] * cw, u_ax[1] * cu + w_ax[1] * cw, u_ax[2] * cu + w_ax[2] * cw)
            _ = along
            return _norm(_rot(p, rot))

        # 侧面
        for i in range(segs):
            a0 = base_pts[i]
            a1 = base_pts[(i + 1) % segs]
            p0 = place(a0[0], a0[1], -half)
            p1 = place(a1[0], a1[1], -half)
            p2 = place(a1[0], a1[1], half)
            p3 = place(a0[0], a0[1], half)
            if smooth:
                n0 = normal(a0[0], a0[1], 0)
                n1 = normal(a1[0], a1[1], 0)
                u0 = i / segs * 2.0 * math.pi * radius
                u1 = (i + 1) / segs * 2.0 * math.pi * radius
                self.add_quad(mat, p0, p1, p2, p3, [(u0, -half), (u1, -half), (u1, half), (u0, half)],
                              n0, n1, n1, n0)
            else:
                self.add_quad(mat, p0, p1, p2, p3, [(0, -half), (radius, -half), (radius, half), (0, half)])

        if not cap:
            return
        # 端面
        for sign, along in ((1, -half), (-1, half)):
            n = _norm(_rot(tuple(a * sign for a in ax), rot))
            ctr = tuple(x + y for x, y in zip(_rot(tuple(a * along for a in ax), rot), center))
            if inner <= 0.0:
                for i in range(segs):
                    a0 = base_pts[i]
                    a1 = base_pts[(i + 1) % segs]
                    p0 = place(a0[0], a0[1], along)
                    p1 = place(a1[0], a1[1], along)
                    uv = [(a0[0] * radius, a0[1] * radius), (a1[0] * radius, a1[1] * radius), (0.0, 0.0)]
                    if sign > 0:
                        self.add_tri(mat, ctr, p0, p1, uv, n)
                    else:
                        self.add_tri(mat, ctr, p1, p0, uv, n)
            else:
                ri = inner
                for i in range(segs):
                    a0 = base_pts[i]
                    a1 = base_pts[(i + 1) % segs]
                    o0 = place(a0[0], a0[1], along)
                    o1 = place(a1[0], a1[1], along)

                    def ip(cu, cw):
                        p = (ax[0] * along + u_ax[0] * cu * ri + w_ax[0] * cw * ri,
                             ax[1] * along + u_ax[1] * cu * ri + w_ax[1] * cw * ri,
                             ax[2] * along + u_ax[2] * cu * ri + w_ax[2] * cw * ri)
                        return tuple(x + y for x, y in zip(_rot(p, rot), center))

                    i0 = ip(a0[0], a0[1])
                    i1 = ip(a1[0], a1[1])
                    uv = [(a0[0] * radius, a0[1] * radius), (a1[0] * radius, a1[1] * radius),
                          (a1[0] * ri, a1[1] * ri), (a0[0] * ri, a0[1] * ri)]
                    if sign > 0:
                        self.add_quad(mat, o0, o1, i1, i0, uv, n, n, n, n)
                    else:
                        self.add_quad(mat, o1, o0, i0, i1, uv, n, n, n, n)

    def sphere(self, mat, center, radius, segs=14, rings=8, rot=(0, 0, 0)):
        for r in range(rings):
            v0 = -0.5 * math.pi + math.pi * r / rings
            v1 = -0.5 * math.pi + math.pi * (r + 1) / rings
            for s in range(segs):
                u0 = 2.0 * math.pi * s / segs
                u1 = 2.0 * math.pi * (s + 1) / segs

                def pt(u, v):
                    p = (math.cos(v) * math.cos(u) * radius, math.sin(v) * radius,
                         math.cos(v) * math.sin(u) * radius)
                    return tuple(x + y for x, y in zip(_rot(p, rot), center))

                def nr(u, v):
                    p = (math.cos(v) * math.cos(u), math.sin(v), math.cos(v) * math.sin(u))
                    return _norm(_rot(p, rot))

                p00, p10 = pt(u0, v0), pt(u1, v0)
                p11, p01 = pt(u1, v1), pt(u0, v1)
                n00, n10 = nr(u0, v0), nr(u1, v0)
                n11, n01 = nr(u1, v1), nr(u0, v1)
                uv = [(u0 * radius, v0 * radius), (u1 * radius, v0 * radius),
                      (u1 * radius, v1 * radius), (u0 * radius, v1 * radius)]
                self.add_quad(mat, p00, p10, p11, p01, uv, n00, n10, n11, n01)

    def prism(self, mat, profile, z0, z1, center=(0, 0, 0), rot=(0, 0, 0)):
        """XY 凸多边形沿 Z 挤出（刀身等）。"""
        def tr(p):
            return tuple(x + y for x, y in zip(_rot(p, rot), center))

        n = len(profile)
        for i in range(n):
            a = profile[i]
            b = profile[(i + 1) % n]
            self.add_quad(mat, tr((a[0], a[1], z0)), tr((b[0], b[1], z0)),
                          tr((b[0], b[1], z1)), tr((a[0], a[1], z1)),
                          [(a[0], z0), (b[0], z0), (b[0], z1), (a[0], z1)])
        for sign, z in ((1, z0), (-1, z1)):
            nn = _norm(_rot((0.0, 0.0, float(sign)), rot))
            ctr = tr((sum(p[0] for p in profile) / n, sum(p[1] for p in profile) / n, z))
            for i in range(n):
                a = profile[i]
                b = profile[(i + 1) % n]
                pa, pb = tr((a[0], a[1], z)), tr((b[0], b[1], z))
                uv = [(a[0], a[1]), (b[0], b[1]), (0.0, 0.0)]
                if sign > 0:
                    self.add_tri(mat, ctr, pa, pb, uv, nn)
                else:
                    self.add_tri(mat, ctr, pb, pa, uv, nn)

    # —— 输出 ——
    def write(self, path, title):
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w", encoding="utf-8") as f:
            f.write("# kese %s（V1.10.39 程序化高模，本仓库自制 CC0 / 公共领域）\n" % title)
            f.write("# 生成脚本：tools/gen_weapon_models.py；贴图：assets/weapons/weapons_atlas_*.png\n")
            f.write("# 坐标约定：枪械枪口 -Z、+Y 朝上；刀长轴 +Y；无人机镜头 +Z\n")
            f.write("o %s\n" % title)
            for p in self.v:
                f.write("v %.5f %.5f %.5f\n" % p)
            for t in self.vt:
                f.write("vt %.5f %.5f\n" % t)
            for n in self.vn:
                f.write("vn %.5f %.5f %.5f\n" % n)
            for mat, quad in self.f:
                f.write("usemtl %s\n" % mat)
                f.write("f " + " ".join("%d/%d/%d" % q for q in quad) + "\n")
        tris = sum(1 for _ in self.f) * 2
        print("%-22s %5d 顶点 / %5d 面 / %5d 三角形" % (os.path.basename(path), len(self.v), len(self.f), tris))
        return tris


# ============================================================================
#  步枪
# ============================================================================
def build_rifle():
    m = Mesh()
    # 机匣（切角）+ 上导轨
    m.octbox("gunmetal", (0.0, 0.012, 0.03), (0.084, 0.108, 0.40), 0.012)
    m.box("steel", (0.0, 0.079, 0.02), (0.044, 0.012, 0.31))
    for i in range(8):
        z = -0.115 + 0.040 * i
        m.box("steel", (0.0, 0.088, z), (0.050, 0.010, 0.020))
    # 护木 + 散热槽
    m.octbox("polymer", (0.0, 0.004, -0.245), (0.078, 0.088, 0.28), 0.010)
    for i in range(5):
        z = -0.335 + 0.045 * i
        for sx in (-1.0, 1.0):
            m.box("rubber", (sx * 0.036, 0.010, z), (0.008, 0.030, 0.024))
    # 枪管 + 枪口制退器
    m.cyl("steel", "z", (0.0, 0.022, -0.375), 0.0145, 0.205, 22)
    for i in range(3):
        m.cyl("gunmetal", "z", (0.0, 0.022, -0.452 + 0.017 * i), 0.0235, 0.010, 20, inner=0.012)
    m.cyl("chrome", "z", (0.0, 0.022, -0.470), 0.019, 0.018, 20, inner=0.011)
    # 导气箍 / 前准星
    m.box("gunmetal", (0.0, 0.048, -0.300), (0.034, 0.030, 0.055))
    m.box("steel", (0.0, 0.076, -0.300), (0.010, 0.028, 0.014))
    for sx in (-1.0, 1.0):
        m.box("steel", (sx * 0.020, 0.076, -0.300), (0.008, 0.020, 0.012))
    # 弹匣（三段微弯）+ 底板
    for i in range(3):
        m.box("polymer", (0.0, -0.095 - 0.048 * i, 0.055 + 0.012 * i), (0.050, 0.052, 0.098),
              rot=(-10.0 - 4.0 * i, 0, 0))
    m.box("rubber", (0.0, -0.235, 0.095), (0.054, 0.012, 0.100), rot=(-22.0, 0, 0))
    # 握把 + 防滑背带
    m.box("polymer", (0.0, -0.095, 0.162), (0.044, 0.138, 0.056), rot=(18.0, 0, 0))
    m.box("rubber", (0.0, -0.095, 0.190), (0.040, 0.130, 0.010), rot=(18.0, 0, 0))
    # 扳机护圈 + 扳机
    m.box("gunmetal", (0.0, -0.048, 0.105), (0.020, 0.010, 0.075))
    m.box("gunmetal", (0.0, -0.030, 0.070), (0.020, 0.036, 0.010))
    m.box("steel", (0.0, -0.036, 0.100), (0.010, 0.030, 0.008), rot=(12.0, 0, 0))
    # 枪托 / 贴腮 / 缓冲垫
    m.box("polymer", (0.0, 0.004, 0.268), (0.050, 0.082, 0.17))
    m.box("polymer", (0.0, 0.052, 0.255), (0.044, 0.024, 0.12), rot=(-4.0, 0, 0))
    m.box("rubber", (0.0, 0.004, 0.360), (0.056, 0.096, 0.022))
    # 拉机柄 / 抛壳口 / 螺钉
    m.box("steel", (0.0, 0.050, 0.135), (0.014, 0.014, 0.055))
    m.box("steel", (0.015, 0.050, 0.160), (0.030, 0.020, 0.016))
    m.box("rubber", (0.043, 0.040, 0.030), (0.006, 0.022, 0.062))
    for sx in (-1.0, 1.0):
        for z in (0.13, -0.06):
            m.cyl("steel", "x", (sx * 0.042, -0.010, z), 0.0055, 0.006, 10)
    # 侧导轨 + 弹壳偏转器
    for i in range(4):
        m.box("steel", (0.043, 0.045, -0.10 + 0.035 * i), (0.006, 0.014, 0.018))
    return m


# ============================================================================
#  手枪
# ============================================================================
def build_pistol():
    m = Mesh()
    m.box("gunmetal", (0.0, 0.048, 0.005), (0.036, 0.044, 0.245))
    m.box("steel", (0.0, 0.073, 0.005), (0.024, 0.008, 0.22))
    # 套筒防滑纹
    for i in range(7):
        z = 0.045 + 0.014 * i
        for sx in (-1.0, 1.0):
            m.box("gunmetal", (sx * 0.019, 0.048, z), (0.004, 0.032, 0.006))
    # 枪管 / 消焰口
    m.cyl("steel", "z", (0.0, 0.048, -0.130), 0.0115, 0.030, 20)
    m.cyl("chrome", "z", (0.0, 0.048, -0.146), 0.0125, 0.006, 20, inner=0.007)
    # 套筒座 / 下导轨
    m.octbox("polymer", (0.0, 0.012, 0.005), (0.036, 0.036, 0.215), 0.006)
    m.box("steel", (0.0, -0.008, -0.070), (0.024, 0.012, 0.120))
    for i in range(4):
        m.box("steel", (0.0, -0.016, -0.115 + 0.032 * i), (0.030, 0.008, 0.014))
    # 握把 + 防滑纹 + 握把片
    m.box("polymer", (0.0, -0.082, 0.072), (0.040, 0.145, 0.062), rot=(14.0, 0, 0))
    for i in range(5):
        for sx in (-1.0, 1.0):
            m.box("rubber", (sx * 0.021, -0.060 - 0.024 * i, 0.066 + 0.006 * i),
                  (0.006, 0.014, 0.046), rot=(14.0, 0, 0))
    m.box("rubber", (0.0, -0.158, 0.092), (0.044, 0.012, 0.070), rot=(14.0, 0, 0))
    # 扳机护圈 + 扳机
    m.box("polymer", (0.0, -0.030, 0.095), (0.018, 0.008, 0.062))
    m.box("polymer", (0.0, -0.010, 0.064), (0.018, 0.032, 0.010))
    m.box("steel", (0.0, -0.014, 0.094), (0.008, 0.026, 0.008), rot=(10.0, 0, 0))
    # 准星 / 照门
    m.box("steel", (0.0, 0.081, -0.104), (0.006, 0.012, 0.010))
    for sx in (-1.0, 1.0):
        m.box("steel", (sx * 0.011, 0.082, 0.104), (0.008, 0.014, 0.012))
    # 弹匣底板 / 挂绳环
    m.box("rubber", (0.0, -0.168, 0.098), (0.046, 0.014, 0.074), rot=(14.0, 0, 0))
    m.cyl("steel", "x", (0.0, -0.150, 0.130), 0.010, 0.008, 12, inner=0.006)
    return m


# ============================================================================
#  霰弹枪
# ============================================================================
def build_shotgun():
    m = Mesh()
    m.octbox("gunmetal", (0.0, 0.020, 0.075), (0.078, 0.108, 0.245), 0.012)
    m.box("steel", (0.0, 0.082, 0.060), (0.030, 0.010, 0.19))
    # 枪管 + 散热罩
    m.cyl("steel", "z", (0.0, 0.055, -0.27), 0.0195, 0.47, 24)
    for i in range(4):
        m.cyl("gunmetal", "z", (0.0, 0.055, -0.16 - 0.075 * i), 0.024, 0.014, 22, inner=0.019)
    m.cyl("chrome", "z", (0.0, 0.055, -0.508), 0.022, 0.014, 22, inner=0.016)
    # 弹管
    m.cyl("gunmetal", "z", (0.0, 0.005, -0.255), 0.016, 0.40, 18)
    m.cyl("brass", "z", (0.0, 0.005, -0.462), 0.018, 0.014, 18, inner=0.014)
    # 泵动护木 + 防滑棱
    m.box("wood", (0.0, 0.004, -0.245), (0.070, 0.062, 0.165))
    for i in range(6):
        m.box("darkwood", (0.0, 0.004, -0.315 + 0.030 * i), (0.074, 0.066, 0.008))
    # 木质枪托 / 贴腮 / 缓冲垫
    m.box("wood", (0.0, 0.000, 0.285), (0.052, 0.090, 0.225), rot=(-6.0, 0, 0))
    m.box("wood", (0.0, 0.052, 0.265), (0.044, 0.026, 0.14), rot=(-8.0, 0, 0))
    m.box("rubber", (0.0, -0.014, 0.398), (0.058, 0.100, 0.024), rot=(-6.0, 0, 0))
    # 握把 + 扳机
    m.box("wood", (0.0, -0.075, 0.155), (0.044, 0.115, 0.058), rot=(20.0, 0, 0))
    m.box("gunmetal", (0.0, -0.036, 0.112), (0.020, 0.010, 0.078))
    m.box("steel", (0.0, -0.022, 0.100), (0.010, 0.030, 0.008), rot=(14.0, 0, 0))
    # 侧面备用弹（3 发）
    for i in range(3):
        m.cyl("redpaint", "z", (0.043, 0.020, -0.02 + 0.060 * i), 0.0105, 0.048, 14)
        m.cyl("brass", "z", (0.043, 0.020, -0.048 + 0.060 * i), 0.0115, 0.014, 14)
    # 珠形准星
    m.sphere("brass", (0.0, 0.079, -0.492), 0.006, 10, 6)
    return m


# ============================================================================
#  激光枪
# ============================================================================
def build_laser():
    m = Mesh()
    m.octbox("gunmetal", (0.0, 0.018, 0.055), (0.072, 0.100, 0.44), 0.014)
    # 前段护罩 + 散热槽
    m.octbox("polymer", (0.0, 0.018, -0.270), (0.058, 0.078, 0.30), 0.010)
    for i in range(6):
        z = -0.365 + 0.048 * i
        for sx in (-1.0, 1.0):
            m.box("rubber", (sx * 0.028, 0.030, z), (0.006, 0.020, 0.028))
    # 枪管 / 发射器 / 镜片
    m.cyl("chrome", "z", (0.0, 0.018, -0.445), 0.0125, 0.115, 22)
    m.cyl("gunmetal", "z", (0.0, 0.018, -0.505), 0.020, 0.020, 22, inner=0.014)
    m.cyl("glass", "z", (0.0, 0.018, -0.516), 0.0135, 0.004, 22)
    # 瞄准镜
    m.cyl("gunmetal", "z", (0.0, 0.100, 0.010), 0.029, 0.225, 22)
    m.cyl("chrome", "z", (0.0, 0.100, -0.108), 0.032, 0.016, 22, inner=0.026)
    m.cyl("glass", "z", (0.0, 0.100, -0.104), 0.026, 0.004, 22)
    m.cyl("chrome", "z", (0.0, 0.100, 0.128), 0.028, 0.014, 22, inner=0.022)
    for i in range(3):
        m.box("steel", (0.0, 0.072, -0.060 + 0.058 * i), (0.020, 0.022, 0.016))
    # 能量电池 + 发光环
    m.cyl("copper", "y", (0.0, -0.055, 0.105), 0.030, 0.115, 18)
    m.cyl("emit_cyan", "y", (0.0, -0.055, 0.105), 0.031, 0.014, 18, inner=0.0)
    # 侧面能量条
    for sx in (-1.0, 1.0):
        m.box("emit_cyan", (sx * 0.036, 0.026, 0.040), (0.006, 0.012, 0.30))
    # 枪托 / 贴腮 / 缓冲垫
    m.box("polymer", (0.0, 0.006, 0.300), (0.050, 0.080, 0.17))
    m.box("polymer", (0.0, 0.050, 0.290), (0.042, 0.020, 0.12))
    m.box("rubber", (0.0, 0.006, 0.390), (0.054, 0.090, 0.020))
    # 握把 / 扳机
    m.box("polymer", (0.0, -0.090, 0.152), (0.044, 0.130, 0.056), rot=(16.0, 0, 0))
    m.box("gunmetal", (0.0, -0.048, 0.108), (0.020, 0.010, 0.072))
    m.box("emit_cyan", (0.0, -0.036, 0.100), (0.008, 0.026, 0.008), rot=(12.0, 0, 0))
    return m


# ============================================================================
#  振动刀
# ============================================================================
def build_blade():
    m = Mesh()
    # 刀身：不对称匕首轮廓，刃口在 +X 侧
    profile = [(-0.030, 0.00), (-0.033, 0.34), (-0.027, 0.47), (0.000, 0.645),
               (0.036, 0.43), (0.038, 0.10), (0.026, 0.00)]
    m.prism("chrome", profile, -0.006, 0.006)
    # 血槽（两侧内凹亮条）
    m.box("steel", (0.004, 0.255, 0.0), (0.016, 0.30, 0.0130))
    m.box("silver", (0.004, 0.255, 0.0), (0.006, 0.30, 0.0136))
    # 护手 + 刀根
    m.box("steel", (0.0, 0.005, 0.0), (0.140, 0.022, 0.034))
    m.box("gunmetal", (0.0, -0.012, 0.0), (0.055, 0.018, 0.024))
    # 刀柄 + 缠绳
    m.cyl("rubber", "y", (0.0, -0.110, 0.0), 0.017, 0.195, 16)
    for i in range(6):
        m.cyl("silver" if i % 2 == 0 else "rubber", "y", (0.0, -0.035 - 0.030 * i, 0.0),
              0.0185, 0.010, 16)
    # 尾锤 + 挂绳孔
    m.cyl("steel", "y", (0.0, -0.213, 0.0), 0.021, 0.018, 16)
    m.cyl("steel", "z", (0.0, -0.213, 0.0), 0.006, 0.026, 12)
    return m


# ============================================================================
#  电磁枪
# ============================================================================
def build_tesla():
    m = Mesh()
    m.octbox("gunmetal", (0.0, 0.020, 0.060), (0.078, 0.100, 0.42), 0.012)
    # 后部电池包 + 铜环
    m.cyl("copper", "z", (0.0, 0.000, 0.275), 0.044, 0.185, 20)
    for i in range(3):
        m.cyl("brass", "z", (0.0, 0.000, 0.210 + 0.065 * i), 0.047, 0.012, 20, inner=0.040)
    # 线圈组（5 环）+ 能量核心
    for i in range(5):
        z = -0.325 + 0.050 * i
        m.cyl("copper", "z", (0.0, 0.022, z), 0.046, 0.016, 22, inner=0.028)
    m.cyl("emit_cyan", "z", (0.0, 0.022, -0.225), 0.021, 0.235, 18)
    # 三根放电针
    for k in range(3):
        a = math.radians(90.0 + 120.0 * k)
        x = math.cos(a) * 0.032
        y = 0.022 + math.sin(a) * 0.032
        m.cyl("steel", "z", (x, y, -0.415), 0.006, 0.115, 12)
        m.sphere("emit_cyan", (x, y, -0.478), 0.008, 10, 6)
    # 顶部线圈罩 / 散热鳍
    for i in range(5):
        m.box("steel", (0.0, 0.078, -0.24 + 0.045 * i), (0.030, 0.014, 0.014))
    # 握把 / 扳机 / 枪托
    m.box("polymer", (0.0, -0.092, 0.165), (0.044, 0.132, 0.056), rot=(16.0, 0, 0))
    m.box("gunmetal", (0.0, -0.048, 0.112), (0.020, 0.010, 0.074))
    m.box("emit_cyan", (0.0, -0.036, 0.104), (0.008, 0.024, 0.008), rot=(12.0, 0, 0))
    m.box("polymer", (0.0, 0.010, 0.400), (0.048, 0.078, 0.095))
    m.box("rubber", (0.0, 0.010, 0.450), (0.052, 0.086, 0.018))
    # 侧面能量槽
    for sx in (-1.0, 1.0):
        m.box("emit_cyan", (sx * 0.038, 0.028, 0.070), (0.005, 0.010, 0.24))
    return m


# ============================================================================
#  榴弹发射器
# ============================================================================
def build_grenade():
    m = Mesh()
    # 粗管身（中空）
    m.cyl("gunmetal", "z", (0.0, 0.045, -0.235), 0.056, 0.345, 24, inner=0.040)
    m.cyl("chrome", "z", (0.0, 0.045, -0.418), 0.060, 0.020, 24, inner=0.040)
    m.cyl("rubber", "z", (0.0, 0.045, -0.400), 0.058, 0.012, 24, inner=0.041)
    # 弹鼓（6 个弹巢）
    m.cyl("gunmetal", "z", (0.0, 0.005, 0.010), 0.090, 0.135, 26)
    for k in range(6):
        a = 2.0 * math.pi * k / 6.0
        m.cyl("brass", "z", (math.cos(a) * 0.055, 0.005 + math.sin(a) * 0.055, 0.010), 0.021, 0.140, 14)
    m.cyl("steel", "z", (0.0, 0.005, 0.010), 0.024, 0.145, 16)
    # 机匣 / 导轨
    m.box("polymer", (0.0, -0.020, 0.115), (0.082, 0.105, 0.165))
    m.box("steel", (0.0, 0.062, 0.075), (0.030, 0.010, 0.170))
    for i in range(5):
        m.box("steel", (0.0, 0.070, 0.005 + 0.038 * i), (0.034, 0.008, 0.016))
    # 握把 / 扳机 / 枪托
    m.box("polymer", (0.0, -0.105, 0.165), (0.046, 0.140, 0.058), rot=(15.0, 0, 0))
    m.box("gunmetal", (0.0, -0.052, 0.130), (0.020, 0.010, 0.080))
    m.box("steel", (0.0, -0.038, 0.118), (0.010, 0.028, 0.008), rot=(12.0, 0, 0))
    m.box("polymer", (0.0, 0.002, 0.300), (0.050, 0.080, 0.165))
    m.box("rubber", (0.0, 0.002, 0.390), (0.054, 0.088, 0.020))
    # 瞄具
    m.box("steel", (0.0, 0.086, -0.360), (0.010, 0.020, 0.014))
    m.cyl("steel", "x", (0.0, 0.088, 0.070), 0.018, 0.008, 14, inner=0.011)
    return m


# ============================================================================
#  无人机（镜头 / 枪口朝 +Z，与 yaw 0 约定一致）
# ============================================================================
def build_drone():
    m = Mesh()
    m.octbox("gunmetal", (0.0, 0.0, 0.0), (0.165, 0.075, 0.195), 0.020)
    m.box("steel", (0.0, 0.045, 0.0), (0.105, 0.014, 0.125))
    m.box("emit_cyan", (0.0, 0.055, 0.0), (0.070, 0.004, 0.090))
    # 四臂 + 旋翼
    for sx in (-1.0, 1.0):
        for sz in (-1.0, 1.0):
            ax, az = 0.150 * sx, 0.150 * sz
            yaw = 45.0 if sx * sz > 0 else -45.0
            m.box("polymer", (ax * 0.55, 0.006, az * 0.55), (0.026, 0.020, 0.185), rot=(0, yaw, 0))
            m.cyl("gunmetal", "y", (ax, 0.030, az), 0.070, 0.016, 22, inner=0.056)
            m.cyl("copper", "y", (ax, 0.030, az), 0.019, 0.022, 14)
            m.box("steel", (ax, 0.041, az), (0.118, 0.003, 0.020))
            m.box("steel", (ax, 0.041, az), (0.020, 0.003, 0.118))
            m.box("rubber", (ax * 0.62, -0.045, az * 0.62), (0.014, 0.055, 0.014), rot=(0, yaw, 0))
            m.box("rubber", (ax * 0.80, -0.070, az * 0.80), (0.090, 0.012, 0.016), rot=(0, yaw, 0))
    # 云台 + 枪管 + 镜头（+Z）
    m.sphere("gunmetal", (0.0, -0.048, 0.070), 0.034, 14, 8)
    m.cyl("steel", "z", (0.0, -0.052, 0.125), 0.009, 0.070, 14)
    m.cyl("chrome", "z", (0.0, -0.052, 0.162), 0.012, 0.010, 14, inner=0.008)
    m.cyl("glass", "z", (0.0, -0.052, 0.164), 0.0085, 0.003, 14)
    m.box("emit_orange", (0.0, -0.048, 0.042), (0.020, 0.008, 0.006))
    # 天线 + 状态灯 + 尾部散热
    m.cyl("steel", "y", (0.052, 0.075, -0.060), 0.0035, 0.085, 8)
    m.sphere("emit_orange", (0.052, 0.118, -0.060), 0.007, 8, 5)
    m.sphere("emit_cyan", (-0.052, 0.040, -0.075), 0.007, 8, 5)
    for i in range(3):
        m.box("rubber", (0.0, -0.010, -0.095 - 0.016 * i), (0.070, 0.010, 0.008))
    return m


WEAPONS = [
    ("rifle", "步枪（战术突击步枪）", build_rifle),
    ("pistol", "手枪（制式手枪）", build_pistol),
    ("shotgun", "霰弹枪（泵动霰弹枪）", build_shotgun),
    ("laser", "激光枪（长管能量狙击）", build_laser),
    ("blade", "振动刀（战术匕首）", build_blade),
    ("tesla", "电磁枪（线圈发射器）", build_tesla),
    ("grenade", "榴弹发射器（弹鼓式）", build_grenade),
    ("drone", "无人机（四旋翼炮塔）", build_drone),
]


def main():
    total = 0
    for key, title, builder in WEAPONS:
        mesh = builder()
        total += mesh.write(os.path.join(OUT_DIR, key + "_hd.obj"), title)
    print("完成：%d 个模型，合计 %d 三角形" % (len(WEAPONS), total))
    return 0


if __name__ == "__main__":
    sys.exit(main())
