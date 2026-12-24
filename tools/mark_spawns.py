#!/usr/bin/env python3
"""在第一关俯瞰图上标出四个出怪点（与 CityBlock::mSpawns 保持一致）。

用法：tools/mark_spawns.py <输入 PNG> <输出 PNG>
相机参数必须与 src/verify/Capture.cpp::exportMapShots 的 city_top 机位一致：
  eye(0.5, 53, 3) → target(0, 0, -0.5)，fovY 64°，1280×720。
"""
import math
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

EYE = np.array([0.5, 53.0, 3.0])
TARGET = np.array([0.0, 0.0, -0.5])
FOV_Y = 64.0
SPAWNS = [(-14.0, 0.0, 0.0), (14.0, 0.0, 0.0), (0.0, 0.0, -13.0), (0.0, 0.0, 0.0)]
FONT = "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc"


def project(p, w, h):
    f = TARGET - EYE
    f = f / np.linalg.norm(f)
    right = np.cross(f, np.array([0.0, 1.0, 0.0]))
    right = right / np.linalg.norm(right)
    up = np.cross(right, f)
    d = p - EYE
    depth = float(np.dot(d, f))
    ty = math.tan(math.radians(FOV_Y) * 0.5)
    tx = ty * (w / h)
    ndc_x = float(np.dot(d, right)) / (depth * tx)
    ndc_y = float(np.dot(d, up)) / (depth * ty)
    return (ndc_x + 1.0) * 0.5 * w, (1.0 - ndc_y) * 0.5 * h


def main(src, dst):
    img = Image.open(src).convert("RGB")
    w, h = img.size
    d = ImageDraw.Draw(img, "RGBA")
    f = ImageFont.truetype(FONT, 26, index=2)
    fs = ImageFont.truetype(FONT, 20, index=2)
    for i, p in enumerate(SPAWNS):
        x, y = project(np.array(p, dtype=float), w, h)
        r = 30
        d.ellipse([x - r, y - r, x + r, y + r], outline=(255, 140, 40, 255), width=4)
        d.ellipse([x - 5, y - 5, x + 5, y + 5], fill=(255, 140, 40, 255))
        label = f"{i + 1}"
        d.text((x - 8, y - r - 34), label, font=f, fill=(255, 190, 90, 255))
        d.text((x + r + 6, y - 10), f"({p[0]:.0f}, {p[2]:.0f})", font=fs, fill=(255, 214, 150, 235))
    d.text((24, h - 46), "橙圈 = 四个出怪点（均在马路 / 十字路口开阔处，周围净空 ≥2.5 m）",
           font=fs, fill=(255, 214, 150, 240))
    img.save(dst)
    print(dst, img.size)


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
