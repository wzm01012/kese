#!/usr/bin/env python3
"""V1.10.39 武器贴图图集定义（模型生成与贴图生成共用同一份布局）。

图集是 4x4 格、每格 256 px、格内留 16 px 安全边（防止 mipmap 采样串色）：
模型 UV 按材质落到对应格，贴图按同一份表生成 albedo / normal / spec / emissive。
所有材质与图案参数集中在 MATERIALS，两边脚本 import 这一份，避免格子错位。
"""
import math

ATLAS_SIZE = 1024
GRID = 4
CELL = ATLAS_SIZE // GRID          # 256
MARGIN = 16                        # 每格安全边（px）

# 材质表：顺序即格子编号（0–15，行优先：cell = row*4 + col）
# albedo: 基色（线性空间的近似值，最终写成 sRGB 8 bit）
# rough/metal: 高光贴图 R=粗糙度、G=金属度（0–1）
# pattern: 程序化图案类型（贴图生成用）
# emissive: 自发光颜色（None = 该材质不自发光）
MATERIALS = [
    # 0 深色枪械钢
    {"name": "gunmetal", "albedo": (0.28, 0.29, 0.31), "rough": 0.44, "metal": 0.85,
     "pattern": "brushed", "emissive": None},
    # 1 亮钢 / 导轨
    {"name": "steel", "albedo": (0.56, 0.58, 0.61), "rough": 0.28, "metal": 0.95,
     "pattern": "brushed", "emissive": None},
    # 2 哑光聚合物
    {"name": "polymer", "albedo": (0.155, 0.16, 0.17), "rough": 0.70, "metal": 0.05,
     "pattern": "stipple", "emissive": None},
    # 3 沙色聚合物
    {"name": "tan", "albedo": (0.42, 0.35, 0.24), "rough": 0.66, "metal": 0.05,
     "pattern": "stipple", "emissive": None},
    # 4 木纹护木
    {"name": "wood", "albedo": (0.34, 0.21, 0.12), "rough": 0.58, "metal": 0.0,
     "pattern": "wood", "emissive": None},
    # 5 紫铜
    {"name": "copper", "albedo": (0.62, 0.33, 0.18), "rough": 0.36, "metal": 0.95,
     "pattern": "brushed", "emissive": None},
    # 6 黄铜
    {"name": "brass", "albedo": (0.70, 0.55, 0.24), "rough": 0.34, "metal": 0.95,
     "pattern": "brushed", "emissive": None},
    # 7 橡胶 / 握把
    {"name": "rubber", "albedo": (0.105, 0.108, 0.115), "rough": 0.86, "metal": 0.0,
     "pattern": "stipple", "emissive": None},
    # 8 青色能量条
    {"name": "emit_cyan", "albedo": (0.10, 0.42, 0.52), "rough": 0.22, "metal": 0.0,
     "pattern": "energy", "emissive": (0.30, 0.92, 1.00)},
    # 9 橙色能量 / 弹头
    {"name": "emit_orange", "albedo": (0.55, 0.22, 0.06), "rough": 0.30, "metal": 0.0,
     "pattern": "energy", "emissive": (1.00, 0.46, 0.10)},
    # 10 镜片 / 玻璃
    {"name": "glass", "albedo": (0.16, 0.24, 0.32), "rough": 0.06, "metal": 0.35,
     "pattern": "glass", "emissive": None},
    # 11 镀铬
    {"name": "chrome", "albedo": (0.78, 0.80, 0.83), "rough": 0.13, "metal": 1.0,
     "pattern": "brushed", "emissive": None},
    # 12 军绿
    {"name": "olive", "albedo": (0.31, 0.35, 0.25), "rough": 0.58, "metal": 0.10,
     "pattern": "stipple", "emissive": None},
    # 13 红漆
    {"name": "redpaint", "albedo": (0.52, 0.11, 0.10), "rough": 0.45, "metal": 0.15,
     "pattern": "brushed", "emissive": None},
    # 14 银灰
    {"name": "silver", "albedo": (0.66, 0.68, 0.71), "rough": 0.33, "metal": 0.85,
     "pattern": "brushed", "emissive": None},
    # 15 深木 / 枪托
    {"name": "darkwood", "albedo": (0.29, 0.18, 0.11), "rough": 0.55, "metal": 0.0,
     "pattern": "wood", "emissive": None},
]

# 便捷名字 → 格号（模型脚本用）
M = {m["name"]: i for i, m in enumerate(MATERIALS)}


def cell_rect(index):
    """返回格子的像素范围 (x0, y0, x1, y1)，含安全边。"""
    col = index % GRID
    row = index // GRID
    x0 = col * CELL + MARGIN
    y0 = row * CELL + MARGIN
    return (x0, y0, x0 + CELL - 2 * MARGIN, y0 + CELL - 2 * MARGIN)


def cell_uv(index, u, v):
    """局部 (u, v)（0–1，可超出后用 frac 平铺）→ 图集 UV。v=0 在贴图底部。"""
    x0, y0, x1, y1 = cell_rect(index)
    fu = u - math.floor(u)
    fv = v - math.floor(v)
    px = x0 + fu * (x1 - x0)
    py = y0 + fv * (y1 - y0)
    return (px / ATLAS_SIZE, py / ATLAS_SIZE)


if __name__ == "__main__":
    for i, m in enumerate(MATERIALS):
        print("%2d %-11s cell=%s" % (i, m["name"], cell_rect(i)))
