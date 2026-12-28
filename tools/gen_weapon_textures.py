#!/usr/bin/env python3
"""生成 V1.10.39 武器共享贴图图集：albedo / normal / spec / emissive。

配合 tools/gen_weapon_models.py 使用：模型的 UV 按 tools/weapon_atlas_def.py 的
4x4 分格落到材质；本脚本按同一份材质表程序化绘制图案，输出 4 张 1024x1024 PNG：
- weapons_atlas_albedo.png    反照率（含划痕、油污、木纹、能量条纹）
- weapons_atlas_normal.png    切线空间法线（由高度场 Sobel 得到，承载细碎表面起伏）
- weapons_atlas_spec.png      R=粗糙度 G=金属度 B=环境遮蔽
- weapons_atlas_emissive.png  自发光（只有能量材质有内容）

全部图案由本脚本生成，无第三方素材，按 CC0 / 公共领域随仓库发布。
依赖：numpy（仅开发期生成资产用；生成的 PNG 已入库，运行游戏不需要 numpy）。
用法：python3 tools/gen_weapon_textures.py
"""
import os
import struct
import sys
import zlib

import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from weapon_atlas_def import ATLAS_SIZE, CELL, GRID, MATERIALS  # noqa: E402

OUT_DIR = os.path.join(ROOT, "assets", "weapons")


def value_noise(size, freq, rng):
    """双线性平滑插值的 value noise（0–1）。"""
    g = rng.random((freq + 1, freq + 1))
    xs = np.linspace(0.0, freq, size, endpoint=False)
    ys = np.linspace(0.0, freq, size, endpoint=False)
    x0 = np.floor(xs).astype(int)
    y0 = np.floor(ys).astype(int)
    tx = xs - x0
    ty = ys - y0
    tx = tx * tx * (3.0 - 2.0 * tx)
    ty = ty * ty * (3.0 - 2.0 * ty)
    ix0 = np.clip(x0, 0, freq - 1)
    iy0 = np.clip(y0, 0, freq - 1)
    top = g[iy0][:, ix0] * (1.0 - tx)[None, :] + g[iy0][:, ix0 + 1] * tx[None, :]
    bot = g[iy0 + 1][:, ix0] * (1.0 - tx)[None, :] + g[iy0 + 1][:, ix0 + 1] * tx[None, :]
    return top * (1.0 - ty)[:, None] + bot * ty[:, None]


def fbm(size, rng, octaves=(4, 8, 16, 32), weights=(0.55, 0.26, 0.13, 0.06)):
    out = np.zeros((size, size))
    for f, w in zip(octaves, weights):
        out += value_noise(size, f, rng) * w
    out -= out.min()
    mx = out.max()
    return out / mx if mx > 1e-6 else out


def dir_noise(size, rng, stretch=1):
    """沿 X 拉长的噪声（拉丝金属的横向纹理）。"""
    n = value_noise(size, max(3, 64 // stretch), rng)
    n2 = value_noise(size, 12, rng)
    return 0.7 * n + 0.3 * n2


def add_scratches(img, rng, count, alpha, bright=True):
    h, w = img.shape[:2]
    for _ in range(count):
        x0, y0 = rng.random() * w, rng.random() * h
        ang = rng.random() * np.pi
        ln = 8 + rng.random() * 46
        dx, dy = np.cos(ang), np.sin(ang)
        steps = int(ln * 2)
        for s in range(steps):
            t = s / steps
            x = int(x0 + dx * ln * t) % w
            y = int(y0 + dy * ln * t) % h
            v = alpha * (1.0 - t * 0.5)
            if bright:
                img[y, x] = np.clip(img[y, x] + v, 0.0, 1.0)
            else:
                img[y, x] = np.clip(img[y, x] - v, 0.0, 1.0)


def build_cell(mat, rng, size):
    """返回 (albedo, height, rough, metal, ao, emissive) 六张 size×size 图。"""
    base = np.array(mat["albedo"], dtype=np.float64)
    alb = np.tile(base, (size, size, 1))
    pattern = mat["pattern"]
    rough = np.full((size, size), mat["rough"])
    metal = np.full((size, size), mat["metal"])
    emissive = np.zeros((size, size, 3))

    n_mid = fbm(size, rng)
    n_fine = fbm(size, rng, (16, 32, 64, 96), (0.4, 0.3, 0.2, 0.1))
    height = 0.35 * n_mid + 0.65 * n_fine

    if pattern == "brushed":
        streak = dir_noise(size, rng, stretch=3)
        alb *= (0.90 + 0.20 * streak)[:, :, None]
        # 机加工细纹：沿 v 方向的周期凹槽
        groove = 0.5 + 0.5 * np.sin(np.linspace(0.0, np.pi * 2.0 * 26.0, size))[None, :]
        alb *= (0.96 + 0.05 * groove)[:, :, None]
        rough = np.clip(rough + (streak - 0.5) * 0.16 + groove * 0.05, 0.03, 0.98)
        height = 0.55 * height + 0.45 * (0.5 * groove + 0.5 * streak)
        add_scratches(alb, rng, 5, 0.13)
        add_scratches(alb, rng, 4, 0.12, bright=False)
    elif pattern == "stipple":
        grain = fbm(size, rng, (32, 64, 96), (0.5, 0.3, 0.2))
        alb *= (0.86 + 0.26 * grain)[:, :, None]
        # 防滑颗粒：稀疏亮点
        dots = (n_fine > 0.80).astype(np.float64)
        alb += dots[:, :, None] * 0.08
        rough = np.clip(rough + (grain - 0.5) * 0.18, 0.10, 0.99)
        metal = np.clip(metal + (grain - 0.5) * 0.05, 0.0, 1.0)
        height = 0.25 * height + 0.75 * grain
    elif pattern == "wood":
        warp = fbm(size, rng, (3, 6, 12), (0.6, 0.3, 0.1))
        axis = np.linspace(0.0, 1.0, size)[:, None]
        rings = 0.5 + 0.5 * np.sin((axis * 7.0 + warp * 1.8) * np.pi * 2.0)
        alb *= (0.78 + 0.42 * rings)[:, :, None]
        alb *= (0.92 + 0.16 * n_fine)[:, :, None]
        rough = np.clip(rough + (rings - 0.5) * 0.10, 0.15, 0.95)
        height = 0.5 * rings + 0.5 * n_fine
        add_scratches(alb, rng, 4, 0.10, bright=False)
    elif pattern == "energy":
        bars = 0.5 + 0.5 * np.sin(np.linspace(0.0, np.pi * 2.0 * 9.0, size))[None, :]
        dots = (n_mid > 0.55).astype(np.float64)
        glow = 0.45 + 0.55 * bars
        emissive = np.tile(np.array(mat["emissive"], dtype=np.float64), (size, size, 1)) * glow[:, :, None]
        alb += emissive * 0.35
        rough = np.clip(rough + (dots - 0.5) * 0.08, 0.05, 0.6)
        height = 0.2 * height + 0.8 * bars
    elif pattern == "glass":
        sheen = value_noise(size, 3, rng)
        alb *= (0.85 + 0.30 * sheen)[:, :, None]
        rough = np.clip(rough + (sheen - 0.5) * 0.03, 0.02, 0.2)
        height = 0.2 * n_fine

    # 油污 / 灰尘：低频斑点压暗并提高粗糙度
    grime = fbm(size, rng, (3, 6, 10), (0.6, 0.3, 0.1))
    dirt = np.clip((grime - 0.52) * 2.2, 0.0, 1.0)
    alb *= (1.0 - 0.22 * dirt)[:, :, None]
    rough = np.clip(rough + 0.10 * dirt, 0.03, 1.0)
    ao = 1.0 - 0.22 * dirt

    return (np.clip(alb, 0.0, 1.0), height, np.clip(rough, 0.0, 1.0),
            np.clip(metal, 0.0, 1.0), ao, np.clip(emissive, 0.0, 1.0))


def normal_from_height(height, strength=2.2):
    dx = np.gradient(height, axis=1)
    dy = np.gradient(height, axis=0)
    nx = -dx * strength
    ny = -dy * strength
    nz = np.ones_like(height)
    ln = np.sqrt(nx * nx + ny * ny + nz * nz)
    return np.stack([nx / ln, ny / ln, nz / ln], axis=-1) * 0.5 + 0.5


def write_png(path, rgb):
    h, w, _ = rgb.shape
    data = np.clip(rgb * 255.0 + 0.5, 0, 255).astype(np.uint8)
    rows = [b"\x00" + data[y].tobytes() for y in range(h)]
    raw = b"".join(rows)

    def chunk(tag, payload):
        return (struct.pack(">I", len(payload)) + tag + payload +
                struct.pack(">I", zlib.crc32(tag + payload) & 0xFFFFFFFF))

    png = (b"\x89PNG\r\n\x1a\n" +
           chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) +
           chunk(b"IDAT", zlib.compress(raw, 9)) +
           chunk(b"IEND", b""))
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(png)
    print("写出 %-42s %dx%d" % (os.path.basename(path), w, h))


def main():
    rng = np.random.default_rng(20261228)
    size = CELL
    albedo = np.zeros((ATLAS_SIZE, ATLAS_SIZE, 3))
    normal = np.zeros((ATLAS_SIZE, ATLAS_SIZE, 3))
    spec = np.zeros((ATLAS_SIZE, ATLAS_SIZE, 3))
    emissive = np.zeros((ATLAS_SIZE, ATLAS_SIZE, 3))

    for idx, mat in enumerate(MATERIALS):
        alb, height, rough, metal, ao, emi = build_cell(mat, rng, size)
        nrm = normal_from_height(height)
        col = idx % GRID
        row = idx // GRID
        x0, y0 = col * size, row * size
        albedo[y0:y0 + size, x0:x0 + size] = alb
        normal[y0:y0 + size, x0:x0 + size] = nrm
        spec[y0:y0 + size, x0:x0 + size, 0] = rough
        spec[y0:y0 + size, x0:x0 + size, 1] = metal
        spec[y0:y0 + size, x0:x0 + size, 2] = ao
        emissive[y0:y0 + size, x0:x0 + size] = emi
        print("材质 %2d %-11s 完成" % (idx, mat["name"]))

    write_png(os.path.join(OUT_DIR, "weapons_atlas_albedo.png"), albedo)
    write_png(os.path.join(OUT_DIR, "weapons_atlas_normal.png"), normal)
    write_png(os.path.join(OUT_DIR, "weapons_atlas_spec.png"), spec)
    write_png(os.path.join(OUT_DIR, "weapons_atlas_emissive.png"), emissive)
    return 0


if __name__ == "__main__":
    sys.exit(main())
