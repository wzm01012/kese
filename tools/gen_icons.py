#!/usr/bin/env python3
"""生成武器/道具图标（PNG）。

- 武器图标：读取 assets/weapons/*.obj（CC0，不改动原文件），用极简软件光栅器
  做正交 3/4 视角渲染，输出 128x128 带透明通道的 PNG。
- 道具图标：用基础图元（圆/矩形/三角形）程序化绘制 26 件道具图标。

只依赖 Python 标准库（zlib 手写 PNG 编码）。
用法：
    python3 tools/gen_icons.py                 # 生成全部图标
    python3 tools/gen_icons.py --debug-side    # 额外输出 /tmp 侧视图（调朝向用）
"""
import math
import os
import struct
import sys
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WEAPONS = [
    # (输出名, obj 文件, 基准色, 偏航角度（度，模型绕 Y 轴）)
    ("rifle", "m16.obj", (0.42, 0.44, 0.47), 180.0),
    ("pistol", "pistol.obj", (0.46, 0.47, 0.50), 180.0),
    ("shotgun", "12_gauge.obj", (0.52, 0.38, 0.26), 180.0),
    ("laser", "sniper.obj", (0.30, 0.52, 0.66), 180.0),
    ("blade", "karambit.obj", (0.70, 0.74, 0.80), 180.0),
    ("tesla", "stg44.obj", (0.40, 0.40, 0.62), 0.0),
    ("grenade", "rpg7_1.obj", (0.36, 0.44, 0.32), 0.0),
    ("drone", "drone.obj", (0.34, 0.46, 0.40), 180.0),
]


def load_obj(path):
    """返回 (三角形列表, 每个三角形用 3 个 (x,y,z) 顶点)。"""
    verts = []
    tris = []
    for line in open(path, "r", encoding="utf-8", errors="ignore"):
        if line.startswith("v "):
            p = line.split()
            verts.append((float(p[1]), float(p[2]), float(p[3])))
        elif line.startswith("f "):
            idx = []
            for tok in line.split()[1:]:
                i = int(tok.split("/")[0])
                idx.append(i - 1 if i > 0 else len(verts) + i)
            for k in range(1, len(idx) - 1):
                if all(0 <= idx[j] < len(verts) for j in (0, k, k + 1)):
                    tris.append((verts[idx[0]], verts[idx[k]], verts[idx[k + 1]]))
    return tris


def normalize(tris):
    mn = [1e9] * 3
    mx = [-1e9] * 3
    for t in tris:
        for p in t:
            for i in range(3):
                mn[i] = min(mn[i], p[i])
                mx[i] = max(mx[i], p[i])
    ctr = [(mn[i] + mx[i]) * 0.5 for i in range(3)]
    size = max(mx[i] - mn[i] for i in range(3)) or 1.0
    out = []
    for t in tris:
        out.append(tuple(tuple((p[i] - ctr[i]) / size for i in range(3)) for p in t))
    return out


def rot_y(p, deg):
    r = math.radians(deg)
    c, s = math.cos(r), math.sin(r)
    return (p[0] * c + p[2] * s, p[1], -p[0] * s + p[2] * c)


def rot_x(p, deg):
    r = math.radians(deg)
    c, s = math.cos(r), math.sin(r)
    return (p[0], p[1] * c - p[2] * s, p[1] * s + p[2] * c)


def render(tris, size=128, yaw=32.0, pitch=-18.0, base=(0.5, 0.5, 0.5), ss=3):
    """正交 3/4 视角渲染（自动缩放到画布 92%），返回 RGBA 像素（size*size*4）。"""
    W = size * ss
    color = bytearray(W * W * 4)
    zbuf = [1e9] * (W * W)
    light = (-0.45, 0.72, 0.52)

    # 先做旋转与包围盒，再统一缩放居中（每把武器都尽量占满图标）
    rotated = []
    mnx = mny = 1e9
    mxx = mxy = -1e9
    for t in tris:
        pts = [rot_y(rot_x(p, pitch), yaw) for p in t]
        rotated.append(pts)
        for p in pts:
            mnx = min(mnx, p[0]); mxx = max(mxx, p[0])
            mny = min(mny, p[1]); mxy = max(mxy, p[1])
    ext = max(mxx - mnx, mxy - mny, 1e-6)
    scale = 0.92 / ext
    cx = (mnx + mxx) * 0.5
    cy = (mny + mxy) * 0.5

    for pts in rotated:
        ax, ay, az = pts[1][0] - pts[0][0], pts[1][1] - pts[0][1], pts[1][2] - pts[0][2]
        bx, by, bz = pts[2][0] - pts[0][0], pts[2][1] - pts[0][1], pts[2][2] - pts[0][2]
        nx, ny, nz = ay * bz - az * by, az * bx - ax * bz, ax * by - ay * bx
        ln = math.sqrt(nx * nx + ny * ny + nz * nz) or 1.0
        nx, ny, nz = nx / ln, ny / ln, nz / ln
        if nz < 0:   # 背面剔除（相机看向 -Z）
            continue
        lam = max(0.0, nx * light[0] + ny * light[1] + nz * light[2])
        rim = 0.25 * max(0.0, nz)
        shade = 0.30 + 0.78 * lam + rim
        col = (min(1.0, base[0] * shade), min(1.0, base[1] * shade), min(1.0, base[2] * shade))

        scr = []
        for p in pts:
            sx = ((p[0] - cx) * scale + 0.5) * W
            sy = (0.5 - (p[1] - cy) * scale) * W
            scr.append((sx, sy, -p[2]))

        minx = max(0, int(min(s[0] for s in scr)))
        maxx = min(W - 1, int(max(s[0] for s in scr)) + 1)
        miny = max(0, int(min(s[1] for s in scr)))
        maxy = min(W - 1, int(max(s[1] for s in scr)) + 1)
        (x0, y0, z0), (x1, y1, z1), (x2, y2, z2) = scr
        den = (y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2)
        if abs(den) < 1e-9:
            continue
        for py in range(miny, maxy + 1):
            for px in range(minx, maxx + 1):
                ccx, ccy = px + 0.5, py + 0.5
                w0 = ((y1 - y2) * (ccx - x2) + (x2 - x1) * (ccy - y2)) / den
                w1 = ((y2 - y0) * (ccx - x2) + (x0 - x2) * (ccy - y2)) / den
                w2 = 1.0 - w0 - w1
                if w0 < 0 or w1 < 0 or w2 < 0:
                    continue
                z = w0 * z0 + w1 * z1 + w2 * z2
                o = py * W + px
                if z >= zbuf[o]:
                    continue
                zbuf[o] = z
                k = o * 4
                color[k] = int(col[0] * 255)
                color[k + 1] = int(col[1] * 255)
                color[k + 2] = int(col[2] * 255)
                color[k + 3] = 255

    # 超采样降采样
    out = bytearray(size * size * 4)
    for y in range(size):
        for x in range(size):
            r = g = b = a = n = 0
            for dy in range(ss):
                for dx in range(ss):
                    o = ((y * ss + dy) * W + (x * ss + dx)) * 4
                    r += color[o]
                    g += color[o + 1]
                    b += color[o + 2]
                    a += color[o + 3]
                    n += 1
            k = (y * size + x) * 4
            out[k] = r // n
            out[k + 1] = g // n
            out[k + 2] = b // n
            out[k + 3] = a // n
    return out


def write_png(path, w, h, rgba):
    raw = b"".join(b"\x00" + bytes(rgba[y * w * 4:(y + 1) * w * 4]) for y in range(h))

    def chunk(tag, data):
        return (struct.pack(">I", len(data)) + tag + data +
                struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF))

    png = (b"\x89PNG\r\n\x1a\n" +
           chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)) +
           chunk(b"IDAT", zlib.compress(raw, 9)) +
           chunk(b"IEND", b""))
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(png)


# ---------------------------------------------------------------------------
#  道具图标：程序化图元（96x96）
# ---------------------------------------------------------------------------
class Canvas:
    def __init__(self, w=96, h=96, ss=2):
        self.w, self.h, self.ss = w, h, ss
        self.px = bytearray(w * ss * h * ss * 4)

    def _put(self, x, y, col):
        if 0 <= x < self.w * self.ss and 0 <= y < self.h * self.ss:
            o = (y * self.w * self.ss + x) * 4
            a = col[3] / 255.0
            for i in range(3):
                self.px[o + i] = int(self.px[o + i] * (1 - a) + col[i] * a)
            self.px[o + 3] = max(self.px[o + 3], col[3])

    def disc(self, cx, cy, r, col):
        s = self.ss
        for y in range(int((cy - r) * s), int((cy + r) * s) + 1):
            for x in range(int((cx - r) * s), int((cx + r) * s) + 1):
                dx = (x + 0.5) / s - cx
                dy = (y + 0.5) / s - cy
                if dx * dx + dy * dy <= r * r:
                    self._put(x, y, col)

    def rect(self, x0, y0, x1, y1, col, r=0.0):
        s = self.ss
        for y in range(int(y0 * s), int(y1 * s)):
            for x in range(int(x0 * s), int(x1 * s)):
                cx, cy = (x + 0.5) / s, (y + 0.5) / s
                if r > 0:
                    qx = min(max(cx, x0 + r), x1 - r)
                    qy = min(max(cy, y0 + r), y1 - r)
                    if (cx - qx) ** 2 + (cy - qy) ** 2 > r * r:
                        continue
                self._put(x, y, col)

    def tri(self, p0, p1, p2, col):
        s = self.ss
        xs = [p0[0], p1[0], p2[0]]
        ys = [p0[1], p1[1], p2[1]]
        den = (p1[1] - p2[1]) * (p0[0] - p2[0]) + (p2[0] - p1[0]) * (p0[1] - p2[1])
        if abs(den) < 1e-6:
            return
        for y in range(int(min(ys) * s), int(max(ys) * s) + 1):
            for x in range(int(min(xs) * s), int(max(xs) * s) + 1):
                cx, cy = (x + 0.5) / s, (y + 0.5) / s
                w0 = ((p1[1] - p2[1]) * (cx - p2[0]) + (p2[0] - p1[0]) * (cy - p2[1])) / den
                w1 = ((p2[1] - p0[1]) * (cx - p2[0]) + (p0[0] - p2[0]) * (cy - p2[1])) / den
                if w0 >= 0 and w1 >= 0 and w0 + w1 <= 1.0:
                    self._put(x, y, col)

    def ring(self, cx, cy, r, width, col):
        s = self.ss
        for y in range(int((cy - r - width) * s), int((cy + r + width) * s) + 1):
            for x in range(int((cx - r - width) * s), int((cx + r + width) * s) + 1):
                d = math.hypot((x + 0.5) / s - cx, (y + 0.5) / s - cy)
                if abs(d - r) <= width:
                    self._put(x, y, col)

    def down(self):
        out = bytearray(self.w * self.h * 4)
        s = self.ss
        for y in range(self.h):
            for x in range(self.w):
                r = g = b = a = 0
                for dy in range(s):
                    for dx in range(s):
                        o = (((y * s + dy) * self.w * s) + x * s + dx) * 4
                        r += self.px[o]
                        g += self.px[o + 1]
                        b += self.px[o + 2]
                        a += self.px[o + 3]
                n = s * s
                k = (y * self.w + x) * 4
                out[k:k + 4] = bytes((r // n, g // n, b // n, a // n))
        return out


def rgba(col, a=255):
    return (int(col[0] * 255), int(col[1] * 255), int(col[2] * 255), a)


# 道具 id → (底色, 形状名)
ITEM_ICONS = {
    "i_dmg": ((0.90, 0.42, 0.32), "bullet"),
    "i_rate": ((0.92, 0.56, 0.30), "gears"),
    "i_crit": ((0.95, 0.35, 0.45), "scope"),
    "i_acc": ((0.45, 0.70, 0.95), "barrel"),
    "i_critmul": ((0.85, 0.30, 0.32), "bullet"),
    "i_ap": ((0.78, 0.52, 0.28), "bullet"),
    "i_burn": ((0.98, 0.50, 0.24), "flame"),
    "i_pierce": ((0.70, 0.80, 0.95), "arrow"),
    "i_range": ((0.35, 0.85, 0.95), "ring"),
    "i_hp": ((0.36, 0.85, 0.52), "heart"),
    "i_armor": ((0.55, 0.62, 0.72), "armor"),
    "i_buffer": ((0.40, 0.68, 0.60), "armor"),
    "i_shield": ((0.38, 0.66, 0.98), "shield"),
    "i_dodge": ((0.60, 0.86, 0.70), "boot"),
    "i_adren": ((0.95, 0.40, 0.40), "heart"),
    "i_magnet": ((0.62, 0.50, 0.90), "magnet"),
    "i_notes": ((0.80, 0.76, 0.56), "book"),
    "i_scav": ((0.85, 0.72, 0.38), "badge"),
    "i_boots": ((0.58, 0.70, 0.86), "boot"),
    "i_magnetcore": ((0.70, 0.45, 0.95), "magnet"),
    "i_luck": ((0.92, 0.78, 0.40), "gear"),
    "i_cash": ((0.95, 0.80, 0.35), "coin"),
    "i_coupon": ((0.55, 0.85, 0.62), "ticket"),
    "i_interest": ((0.85, 0.70, 0.45), "chip"),
    "i_license": ((0.50, 0.78, 0.90), "badge"),
    "i_freereroll": ((0.72, 0.62, 0.95), "gear"),
}


def draw_item_icon(kind, col):
    c = Canvas()
    base = rgba(col)
    dark = rgba(tuple(v * 0.55 for v in col))
    lite = rgba(tuple(min(1.0, v * 1.35 + 0.10) for v in col))
    if kind == "bullet":
        c.rect(42, 26, 54, 70, base, 5)
        c.tri((36, 34), (48, 16), (60, 34), lite)
        c.rect(38, 62, 58, 72, dark, 3)
    elif kind == "gears":
        c.disc(48, 48, 24, base)
        for i in range(8):
            a = i * math.pi / 4
            c.disc(48 + math.cos(a) * 24, 48 + math.sin(a) * 24, 7, base)
        c.disc(48, 48, 12, dark)
    elif kind == "scope":
        c.ring(48, 48, 26, 5, base)
        c.rect(46, 18, 50, 78, base)
        c.rect(18, 46, 78, 50, base)
        c.disc(48, 48, 4, lite)
    elif kind == "barrel":
        c.rect(24, 40, 72, 54, base, 4)
        c.rect(28, 44, 68, 48, dark, 2)
        c.rect(66, 36, 76, 58, lite, 3)
    elif kind == "flame":
        c.tri((48, 12), (68, 52), (48, 82), base)
        c.tri((48, 12), (28, 52), (48, 82), base)
        c.tri((48, 38), (58, 60), (48, 74), lite)
    elif kind == "arrow":
        c.rect(30, 44, 62, 52, base, 2)
        c.tri((58, 30), (80, 48), (58, 66), lite)
    elif kind == "ring":
        c.ring(48, 48, 28, 4, base)
        c.ring(48, 48, 16, 3, lite)
        c.disc(48, 48, 5, lite)
    elif kind == "heart":
        c.disc(38, 40, 15, base)
        c.disc(58, 40, 15, base)
        c.tri((24, 46), (72, 46), (48, 78), base)
        c.disc(41, 37, 6, lite)
    elif kind == "armor":
        c.rect(26, 26, 70, 70, base, 8)
        c.rect(38, 38, 58, 58, dark, 5)
        c.rect(26, 44, 70, 50, lite, 2)
    elif kind == "shield":
        c.tri((24, 24), (72, 24), (48, 82), base)
        c.rect(24, 18, 72, 30, base, 4)
        c.tri((40, 34), (56, 34), (48, 58), lite)
    elif kind == "boot":
        c.rect(32, 20, 52, 62, base, 4)
        c.rect(32, 58, 74, 76, base, 5)
        c.rect(30, 70, 76, 78, dark, 3)
    elif kind == "magnet":
        c.ring(48, 44, 26, 10, base)
        c.rect(22, 44, 74, 74, (0, 0, 0, 0))
        c.rect(20, 46, 34, 76, base, 2)
        c.rect(62, 46, 76, 76, base, 2)
        c.rect(20, 68, 34, 78, lite, 2)
        c.rect(62, 68, 76, 78, lite, 2)
    elif kind == "book":
        c.rect(24, 22, 72, 74, base, 4)
        c.rect(30, 26, 66, 70, rgba((0.95, 0.93, 0.86)), 2)
        c.rect(46, 26, 50, 70, dark, 1)
    elif kind == "badge":
        c.disc(48, 42, 24, base)
        c.tri((28, 52), (40, 78), (52, 52), dark)
        c.tri((44, 52), (56, 78), (68, 52), dark)
        c.disc(48, 42, 11, lite)
    elif kind == "gear":
        c.disc(48, 48, 22, base)
        for i in range(6):
            a = i * math.pi / 3
            c.disc(48 + math.cos(a) * 22, 48 + math.sin(a) * 22, 7, base)
        c.disc(48, 48, 9, dark)
    elif kind == "coin":
        c.disc(48, 48, 26, base)
        c.ring(48, 48, 26, 3, lite)
        c.rect(45, 32, 51, 64, dark, 2)
        c.disc(48, 48, 12, lite)
        c.disc(48, 48, 9, base)
    elif kind == "ticket":
        c.rect(20, 32, 76, 64, base, 4)
        c.disc(28, 48, 6, (0, 0, 0, 0))
        c.disc(68, 48, 6, (0, 0, 0, 0))
        c.rect(34, 44, 62, 52, lite, 2)
    elif kind == "chip":
        c.rect(28, 28, 68, 68, base, 5)
        for i in range(4):
            c.rect(24, 34 + i * 9, 30, 38 + i * 9, lite, 1)
            c.rect(66, 34 + i * 9, 72, 38 + i * 9, lite, 1)
        c.rect(38, 38, 58, 58, dark, 3)
        c.rect(44, 44, 52, 52, lite, 2)
    return c.down()


def main():
    debug = "--debug-side" in sys.argv
    icon_dir = os.path.join(ROOT, "assets", "icons")
    for name, obj, col, yaw in WEAPONS:
        path = os.path.join(ROOT, "assets", "weapons", obj)
        tris = normalize(load_obj(path))
        rgba_img = render(tris, 128, yaw=32.0, pitch=-16.0, base=col)
        write_png(os.path.join(icon_dir, "weapons", name + ".png"), 128, 128, rgba_img)
        print("武器图标：%s <- %s（%d 三角形）" % (name + ".png", obj, len(tris)))
        if debug:
            side = render(tris, 128, yaw=0.0, pitch=0.0, base=col)
            write_png("/tmp/side_%s.png" % name, 128, 128, side)

    for item_id, (col, kind) in ITEM_ICONS.items():
        img = draw_item_icon(kind, col)
        write_png(os.path.join(icon_dir, "items", item_id + ".png"), 96, 96, img)
    print("道具图标：%d 个" % len(ITEM_ICONS))


if __name__ == "__main__":
    main()
