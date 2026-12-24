#!/usr/bin/env python3
"""把二进制 FBX（7.x）模型转成游戏可用的 OBJ（几何 + UV），贴图保持原 PNG 不动。

为什么需要这个脚本：现有资源管线只吃 OBJ（src/gfx/ModelLoader.cpp）+ 单张 PNG 贴图
（src/game/AssetLibrary.cpp），而 OpenGameArt 等 CC0 站点常只提供 .fbx。
本脚本离线解析 FBX 的 Geometry（顶点 / 多边形 / UV），运行时不引入 FBX 解析。

用法：
    python3 tools/import_fbx.py in.fbx out.obj --height 1.0 --bend-arms 62

参数：
    --height F      归一化到该身高（脚底 y=0、x/z 居中；0 = 不缩放）
    --bend-arms DEG 把 T 姿手臂绕肩关节整体下压（度）；0 = 保持原姿势
    --yaw DEG       绕 Y 轴旋转，把「模型正前轴」校正到本工程约定的 +Z

坐标系：FBX 里常见的 Z-up（Blender 老导出器）在这里换成引擎的 Y-up：
    (x, y, z) -> (x, z, -y)    —— 正交旋转，不镜像
"""

import argparse
import math
import struct
import sys
import zlib

MAGIC = b"Kaydara FBX Binary  \x00"


# ---------------------------------------------------------------------------
#  二进制 FBX 读取（只实现本脚本需要的部分）
# ---------------------------------------------------------------------------
def _read_prop(d, off):
    t = chr(d[off])
    off += 1
    if t == "Y":
        return struct.unpack_from("<h", d, off)[0], off + 2
    if t == "C":
        return bool(d[off]), off + 1
    if t == "I":
        return struct.unpack_from("<i", d, off)[0], off + 4
    if t == "F":
        return struct.unpack_from("<f", d, off)[0], off + 4
    if t == "D":
        return struct.unpack_from("<d", d, off)[0], off + 8
    if t == "L":
        return struct.unpack_from("<q", d, off)[0], off + 8
    if t in "fdlib":
        n, enc, clen = struct.unpack_from("<III", d, off)
        off += 12
        raw = d[off:off + clen]
        off += clen
        if enc == 1:
            raw = zlib.decompress(raw)
        fmt = {"f": "f", "d": "d", "l": "q", "i": "i", "b": "b"}[t]
        return list(struct.unpack_from("<%d%s" % (n, fmt), raw, 0)), off
    if t in "SR":
        n = struct.unpack_from("<I", d, off)[0]
        off += 4
        raw = d[off:off + n]
        return (raw if t == "R" else raw.decode("utf-8", "replace")), off + n
    raise ValueError(f"未知属性类型 {t!r} @ {off}")


class Node:
    __slots__ = ("name", "props", "children")

    def __init__(self, name, props):
        self.name = name
        self.props = props
        self.children = []

    def first(self, name):
        for c in self.children:
            if c.name == name:
                return c
        return None


def _read_node(d, off, version):
    if version >= 7500:
        end, nprops, _plen = struct.unpack_from("<QQQ", d, off)
        off += 24
    else:
        end, nprops, _plen = struct.unpack_from("<III", d, off)
        off += 12
    nlen = d[off]
    off += 1
    if end == 0:
        return None, off
    node = Node(d[off:off + nlen].decode("utf-8", "replace"), [])
    off += nlen
    for _ in range(nprops):
        v, off = _read_prop(d, off)
        node.props.append(v)
    while off < end:
        child, off = _read_node(d, off, version)
        if child is None:
            break
        node.children.append(child)
    return node, end


def parse_fbx(path):
    d = open(path, "rb").read()
    if d[:len(MAGIC)] != MAGIC:
        raise SystemExit("不是二进制 FBX（ASCII FBX 请先用 Blender 另存为二进制）")
    version = struct.unpack_from("<I", d, len(MAGIC) + 2)[0]
    off = len(MAGIC) + 2 + 4
    root = Node("root", [])
    while off < len(d):
        node, off = _read_node(d, off, version)
        if node is None:
            break
        root.children.append(node)
    return version, root


def first_geometry(root):
    objs = root.first("Objects")
    if objs is None:
        raise SystemExit("FBX 里没有 Objects 节点")
    for c in objs.children:
        if c.name == "Geometry":
            return c
    raise SystemExit("FBX 里没有 Geometry（可能是纯骨骼 / 动画文件）")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("src")
    ap.add_argument("dst")
    ap.add_argument("--height", type=float, default=0.0, help="归一化身高（0 = 保持原尺寸）")
    ap.add_argument("--bend-arms", type=float, default=0.0, help="T 姿手臂整体下压角度")
    ap.add_argument("--yaw", type=float, default=0.0, help="绕 Y 轴旋转（校正正前轴到 +Z）")
    args = ap.parse_args()

    version, root = parse_fbx(args.src)
    g = first_geometry(root)
    verts = pvi = uv = uvindex = None
    for c in g.children:
        if c.name == "Vertices":
            verts = c.props[0]
        elif c.name == "PolygonVertexIndex":
            pvi = c.props[0]
        elif c.name == "LayerElementUV":
            for cc in c.children:
                if cc.name == "UV":
                    uv = cc.props[0]
                elif cc.name == "UVIndex":
                    uvindex = cc.props[0]
    if not verts or not pvi:
        raise SystemExit("Geometry 缺少 Vertices / PolygonVertexIndex")
    print(f"FBX 版本 {version}：{len(verts) // 3} 顶点 / {len(pvi)} 多边形顶点 / "
          f"UV {len(uv) // 2 if uv else 0}")

    # Z-up -> Y-up（右手正交旋转，不镜像）
    V = [(verts[i], verts[i + 2], -verts[i + 1]) for i in range(0, len(verts), 3)]

    # 三角化：FBX 负索引表示多边形末尾（取反），同时保留多边形顶点序号供 UV 取值
    tris = []
    poly = []
    for pos, idx in enumerate(pvi):
        if idx < 0:
            poly.append((pos, ~idx))
            for k in range(1, len(poly) - 1):
                tris.append((poly[0], poly[k], poly[k + 1]))
            poly = []
        else:
            poly.append((pos, idx))

    # T 姿手臂下压：绕肩关节整体刚性旋转，肩缝由精英的肩甲装饰件盖住
    if args.bend_arms > 0.0:
        ys = [p[1] for p in V]
        lo, hi = min(ys), max(ys)
        hgt = hi - lo
        shoulder_x = 0.16 * hgt
        shoulder_y = 0.755 * hgt
        moved = 0
        for i, (x, y, z) in enumerate(V):
            if abs(x) < shoulder_x or y < 0.55 * hgt:
                continue
            sign = 1.0 if x >= 0.0 else -1.0
            ang = math.radians(args.bend_arms) * sign
            px = sign * shoulder_x
            dx, dy = x - px, y - shoulder_y
            V[i] = (px + dx * math.cos(ang) + dy * math.sin(ang),
                    shoulder_y - dx * math.sin(ang) + dy * math.cos(ang), z)
            moved += 1
        print(f"手臂下压 {args.bend_arms}°，影响顶点 {moved}")

    if args.yaw:
        a = math.radians(args.yaw)
        ca, sa = math.cos(a), math.sin(a)
        V = [(x * ca + z * sa, y, -x * sa + z * ca) for (x, y, z) in V]

    # 归一化：脚底 y=0、x/z 居中、身高缩放到 --height
    xs = [p[0] for p in V]
    ys = [p[1] for p in V]
    zs = [p[2] for p in V]
    cx = (min(xs) + max(xs)) * 0.5
    cz = (min(zs) + max(zs)) * 0.5
    h = max(ys) - min(ys)
    s = (args.height / h) if args.height > 0 else 1.0
    V = [((x - cx) * s, (y - min(ys)) * s, (z - cz) * s) for (x, y, z) in V]

    # 按 (顶点, uv) 去重写 OBJ
    key_map = {}
    out_v, out_vt, faces = [], [], []
    for tri in tris:
        face = []
        for pos, cp in tri:
            u = v = 0.0
            if uv is not None:
                k = uvindex[pos] if uvindex is not None else pos
                u, v = uv[k * 2], uv[k * 2 + 1]
            key = (cp, round(u, 6), round(v, 6))
            idx = key_map.get(key)
            if idx is None:
                out_v.append(V[cp])
                out_vt.append((u, v))
                idx = len(out_v)
                key_map[key] = idx
            face.append(idx)
        faces.append(face)

    with open(args.dst, "w", encoding="utf-8") as f:
        f.write("# 由 tools/import_fbx.py 从 FBX 离线转换（几何 + UV，Y-up，脚底 y=0）\n")
        f.write("o guardian\n")
        for p in out_v:
            f.write(f"v {p[0]:.5f} {p[1]:.5f} {p[2]:.5f}\n")
        for t in out_vt:
            f.write(f"vt {t[0]:.6f} {t[1]:.6f}\n")
        for face in faces:
            f.write("f " + " ".join(f"{i}/{i}" for i in face) + "\n")

    size = [max(v[i] for v in out_v) - min(v[i] for v in out_v) for i in range(3)]
    print(f"写出 {args.dst}：{len(out_v)} 顶点 / {len(faces)} 三角；"
          f"宽 {size[0]:.3f} 高 {size[1]:.3f} 深 {size[2]:.3f}")


if __name__ == "__main__":
    main()
