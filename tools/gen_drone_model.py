#!/usr/bin/env python3
"""生成无人机（Drone 武器）模型：assets/weapons/drone.obj。

机体系程序化几何（本仓库自制，CC0/公共领域，无第三方版权），
用于补齐 8 把武器里没有现成 CC0 模型的长机位。
运行：python3 tools/gen_drone_model.py
"""
import math
import os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "assets", "weapons", "drone.obj")

V = []   # 顶点
F = []   # 面（四边形/三角形，顶点索引 1 起）


def add_box(cx, cy, cz, sx, sy, sz):
    """轴对齐长方体，返回面列表。"""
    hx, hy, hz = sx * 0.5, sy * 0.5, sz * 0.5
    base = len(V) + 1
    for dx in (-hx, hx):
        for dy in (-hy, hy):
            for dz in (-hz, hz):
                V.append((cx + dx, cy + dy, cz + dz))
    # 顶点编号：0(-,-,-) 1(-,-,+) 2(-,+,-) 3(-,+,+) 4(+,-,-) 5(+,-,+) 6(+,+,-) 7(+,+,+)
    quads = [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1),
             (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)]
    for q in quads:
        F.append(tuple(base + i for i in q))


def add_cylinder(cx, cy, cz, radius, height, segments=16, axis="y"):
    """沿 Y 轴的圆柱（旋翼盘用薄盘）。"""
    base = len(V) + 1
    half = height * 0.5
    for i in range(segments):
        a = 2.0 * math.pi * i / segments
        x = cx + math.cos(a) * radius
        z = cz + math.sin(a) * radius
        V.append((x, cy - half, z))
        V.append((x, cy + half, z))
    for i in range(segments):
        i0 = base + i * 2
        i1 = base + ((i + 1) % segments) * 2
        F.append((i0, i1, i1 + 1, i0 + 1))


def main():
    # 机体
    add_box(0.0, 0.0, 0.0, 0.30, 0.12, 0.46)
    # 顶部整流罩
    add_box(0.0, 0.10, -0.02, 0.20, 0.08, 0.28)
    # 四条机臂 + 旋翼
    for sx in (-1.0, 1.0):
        for sz in (-1.0, 1.0):
            ax, az = 0.36 * sx, 0.34 * sz
            add_box(ax * 0.55, 0.02, az * 0.55, 0.10, 0.05, 0.44 if abs(sz) > 0 else 0.10)
            add_box(ax * 0.55, 0.02, az * 0.55, 0.44, 0.05, 0.10)
            add_cylinder(ax, 0.06, az, 0.19, 0.02, 18)
            add_cylinder(ax, 0.015, az, 0.045, 0.10, 12)
    # 前置镜头
    add_box(0.0, -0.02, 0.27, 0.11, 0.11, 0.09)
    add_cylinder(0.0, -0.02, 0.34, 0.045, 0.06, 14)
    # 底部挂载
    add_box(0.0, -0.10, 0.05, 0.10, 0.07, 0.18)

    with open(OUT, "w", encoding="utf-8") as f:
        f.write("# kese 无人机模型（程序化生成，CC0/公共领域）\n")
        f.write("# 生成脚本：tools/gen_drone_model.py\n")
        f.write("o Drone\n")
        for v in V:
            f.write("v %.5f %.5f %.5f\n" % v)
        for q in F:
            f.write("f %s\n" % " ".join(str(i) for i in q))
    print("已生成 %s：%d 顶点 / %d 面" % (OUT, len(V), len(F)))


if __name__ == "__main__":
    main()
