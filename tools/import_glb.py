#!/usr/bin/env python3
"""把 glTF 2.0 二进制模型（.glb）转成游戏可用的 OBJ + PNG 贴图。

为什么需要这个脚本：现有资源管线只吃 OBJ（src/gfx/ModelLoader.cpp）+ 单张 PNG 贴图
（src/game/AssetLibrary.cpp），而 Poly Pizza / Quaternius 等 CC0 站点提供的是 glTF。
本脚本离线完成「节点变换 → 蒙皮 → 烘焙姿势 → 导出 OBJ/PNG」，运行时不引入 glTF 解析。

用法：
    python3 tools/import_glb.py in.glb out.obj --tex out.png --anim Idle --yaw 180

参数：
    --anim NAME   把指定动画的第 0 帧烘焙进顶点（定住姿势，避免绑定姿势的 T-pose）
    --yaw DEG     绕 Y 轴旋转模型，用来把「模型正前轴」校正到本工程约定的 +Z
    --tex PATH    贴图输出路径（从 GLB 的 images[0] 原样取出，不重新压缩）
    --scale F     额外缩放（默认 1，保持原始比例，身高由运行时按敌人定义缩放）
    --height F    归一化到指定身高（脚底 y=0、x/z 居中），敌人按「身高 × 体型」缩放时用
    --no-uv-flip  不翻转 V（少数 FBX 转出的 GLB 已是 OpenGL 约定，翻了会采到空白像素）

依赖：numpy（只用于离线转换，游戏运行时不依赖）。
"""

import argparse
import json
import struct
import sys

import numpy as np

COMPONENT_DTYPE = {
    5120: np.int8,
    5121: np.uint8,
    5122: np.int16,
    5123: np.uint16,
    5125: np.uint32,
    5126: np.float32,
}

TYPE_DIMS = {
    "SCALAR": 1,
    "VEC2": 2,
    "VEC3": 3,
    "VEC4": 4,
    "MAT4": 16,
}


def load_glb(path):
    data = open(path, "rb").read()
    magic, version, _length = struct.unpack_from("<III", data, 0)
    if magic != 0x46546C67:
        raise SystemExit("不是 GLB 文件：" + path)
    if version != 2:
        raise SystemExit("只支持 glTF 2.0，当前版本 %d" % version)
    off = 12
    js = None
    binary = b""
    while off + 8 <= len(data):
        chunk_len, chunk_type = struct.unpack_from("<II", data, off)
        off += 8
        chunk = data[off:off + chunk_len]
        off += chunk_len
        if chunk_type == 0x4E4F534A:
            js = json.loads(chunk.decode("utf-8"))
        elif chunk_type == 0x004E4942:
            binary = chunk
    if js is None:
        raise SystemExit("GLB 缺少 JSON 块")
    return js, binary


def read_accessor(js, binary, index):
    acc = js["accessors"][index]
    dims = TYPE_DIMS[acc["type"]]
    dtype = np.dtype(COMPONENT_DTYPE[acc["componentType"]])
    count = acc["count"]
    if "bufferView" not in acc:
        return np.zeros((count, dims), dtype=dtype)
    bv = js["bufferViews"][acc["bufferView"]]
    start = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
    stride = bv.get("byteStride", 0) or (dtype.itemsize * dims)
    need = stride * (count - 1) + dtype.itemsize * dims
    raw = binary[start:start + need]
    if len(raw) < need:
        raise SystemExit("访问器 %d 数据越界" % index)
    arr = np.frombuffer(raw, dtype=np.uint8).reshape(count, stride)[:, :dtype.itemsize * dims]
    out = arr.copy().view(dtype).reshape(count, dims)
    return out.astype(np.float32) if dtype == np.float32 else out


def node_local(node):
    if "matrix" in node:
        return np.array(node["matrix"], dtype=np.float64).reshape(4, 4).T
    t = np.array(node.get("translation", [0.0, 0.0, 0.0]), dtype=np.float64)
    r = np.array(node.get("rotation", [0.0, 0.0, 0.0, 1.0]), dtype=np.float64)  # x,y,z,w
    s = np.array(node.get("scale", [1.0, 1.0, 1.0]), dtype=np.float64)
    x, y, z, w = r
    rot = np.array([
        [1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
        [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
        [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)],
    ])
    m = np.eye(4)
    m[:3, :3] = rot * s[None, :]
    m[:3, 3] = t
    return m


def sample_time(js, binary, anim_index, t):
    """取指定动画在时间 t 的通道采样（只取第一个关键帧，t=0 即起始姿势）。"""
    anim = js["animations"][anim_index]
    overrides = {}
    for ch in anim["channels"]:
        target = ch["target"]
        if "node" not in target:
            continue
        sampler = anim["samplers"][ch["sampler"]]
        times = read_accessor(js, binary, sampler["input"]).reshape(-1)
        values = read_accessor(js, binary, sampler["output"])
        idx = int(np.searchsorted(times, t, side="right") - 1)
        idx = max(0, min(idx, len(times) - 1))
        overrides[(target["node"], target["path"])] = values[idx]
    return overrides


def world_matrices(js, overrides):
    nodes = js["nodes"]
    parents = [-1] * len(nodes)
    for i, node in enumerate(nodes):
        for child in node.get("children", []):
            parents[child] = i

    def local(i):
        node = dict(nodes[i])
        tr = overrides.get((i, "translation"))
        ro = overrides.get((i, "rotation"))
        sc = overrides.get((i, "scale"))
        if tr is not None:
            node["translation"] = list(map(float, tr))
        if ro is not None:
            node["rotation"] = list(map(float, ro))
        if sc is not None:
            node["scale"] = list(map(float, sc))
        return node_local(node)

    cache = {}

    def world(i):
        if i in cache:
            return cache[i]
        m = local(i)
        if parents[i] >= 0:
            m = world(parents[i]) @ m
        cache[i] = m
        return m

    for i in range(len(nodes)):
        world(i)
    return cache


def skin_joint_matrices(js, binary, skin_index, worlds):
    skin = js["skins"][skin_index]
    ibm = read_accessor(js, binary, skin["inverseBindMatrices"]).reshape(-1, 4, 4)
    ibm = np.transpose(ibm, (0, 2, 1))  # glTF 列主序 → 行主序
    mats = np.stack([worlds[j] @ ibm[k] for k, j in enumerate(skin["joints"])])
    return mats


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("glb")
    ap.add_argument("obj")
    ap.add_argument("--tex", default="")
    ap.add_argument("--anim", default="")
    ap.add_argument("--yaw", type=float, default=0.0)
    ap.add_argument("--scale", type=float, default=1.0)
    ap.add_argument("--height", type=float, default=0.0)
    ap.add_argument("--no-uv-flip", action="store_true")
    args = ap.parse_args()

    js, binary = load_glb(args.glb)
    overrides = {}
    if args.anim:
        names = [a.get("name", "") for a in js.get("animations", [])]
        if args.anim not in names:
            raise SystemExit("动画不存在：%s（可选：%s）" % (args.anim, ", ".join(names)))
        overrides = sample_time(js, binary, names.index(args.anim), 0.0)
        print("烘焙动画：%s（第 0 帧）" % args.anim)
    worlds = world_matrices(js, overrides)

    # 贴图：原样导出 images[0]
    if args.tex and js.get("images"):
        img = js["images"][0]
        bv = js["bufferViews"][img["bufferView"]]
        start = bv.get("byteOffset", 0)
        blob = binary[start:start + bv["byteLength"]]
        ext = ".png" if blob[:8] == b"\x89PNG\r\n\x1a\n" else ".jpg"
        if not args.tex.lower().endswith(ext):
            print("警告：贴图实际是 %s 格式，建议输出后缀 %s" % (ext, ext))
        open(args.tex, "wb").write(blob)
        print("贴图：%s（%d 字节，来自 images[0] %s）" % (args.tex, len(blob), img.get("name", "")))

    yaw = np.radians(args.yaw)
    rot_y = np.array([[np.cos(yaw), 0.0, np.sin(yaw), 0.0],
                      [0.0, 1.0, 0.0, 0.0],
                      [-np.sin(yaw), 0.0, np.cos(yaw), 0.0],
                      [0.0, 0.0, 0.0, 1.0]])
    base = rot_y * args.scale

    positions = []
    normals = []
    uvs = []
    faces = []
    tri_total = 0

    for node_index, mesh_index, skin_def in [(n, nd["mesh"], nd.get("skin")) for n, nd in enumerate(js["nodes"]) if "mesh" in nd]:
        node_world = worlds[node_index]
        mesh = js["meshes"][mesh_index]
        skin_mats = skin_joint_matrices(js, binary, skin_def, worlds) if skin_def is not None else None
        for prim in mesh["primitives"]:
            if prim.get("mode", 4) != 4:
                continue
            attr = prim["attributes"]
            pos = read_accessor(js, binary, attr["POSITION"]).astype(np.float64)
            nrm = read_accessor(js, binary, attr["NORMAL"]).astype(np.float64) if "NORMAL" in attr else None
            uv = read_accessor(js, binary, attr["TEXCOORD_0"]).astype(np.float64) if "TEXCOORD_0" in attr else None

            if skin_mats is not None:
                joints = read_accessor(js, binary, attr["JOINTS_0"]).astype(np.int32)
                weights = read_accessor(js, binary, attr["WEIGHTS_0"]).astype(np.float64)
                wsum = weights.sum(axis=1, keepdims=True)
                wsum[wsum < 1e-8] = 1.0
                weights = weights / wsum
                out_pos = np.zeros_like(pos)
                out_nrm = np.zeros_like(pos)
                pos_h = np.concatenate([pos, np.ones((len(pos), 1))], axis=1)
                for k in range(weights.shape[1]):
                    jm = skin_mats[joints[:, k]]           # (N,4,4)
                    w = weights[:, k][:, None]
                    out_pos += w * np.einsum("nij,nj->ni", jm[:, :3, :], pos_h)
                    nm = np.linalg.inv(jm[:, :3, :3]).transpose(0, 2, 1)
                    if nrm is not None:
                        out_nrm += w * np.einsum("nij,nj->ni", nm, nrm)
                pos = out_pos
                nrm = out_nrm if nrm is not None else None
            else:
                pos = np.einsum("ij,nj->ni", node_world, np.concatenate([pos, np.ones((len(pos), 1))], axis=1))[:, :3]
                if nrm is not None:
                    nm = np.linalg.inv(node_world[:3, :3]).T
                    nrm = np.einsum("ij,nj->ni", nm, nrm)

            # 统一到本工程约定：Y 向上，正前 +Z
            pos = np.einsum("ij,nj->ni", base[:3, :3], pos)
            if nrm is not None:
                nrm = np.einsum("ij,nj->ni", base[:3, :3], nrm)
                ln = np.linalg.norm(nrm, axis=1, keepdims=True)
                ln[ln < 1e-8] = 1.0
                nrm = nrm / ln

            idx = read_accessor(js, binary, prim["indices"]).reshape(-1).astype(np.int64) if "indices" in prim \
                else np.arange(len(pos))
            vbase = len(positions)
            positions.extend(pos.tolist())
            if nrm is not None:
                normals.extend(nrm.tolist())
            if uv is not None:
                # glTF 的 UV 原点在左上，OBJ/GL 在左下 → 默认翻转 V；
                # 个别 FBX 转出的 GLB 已经是左下原点（如 Quaternius Giant），用 --no-uv-flip 保持原样
                v_axis = uv[:, 1:2] if args.no_uv_flip else 1.0 - uv[:, 1:2]
                uvs.extend(np.concatenate([uv[:, :1], v_axis], axis=1).tolist())
            for t in range(0, len(idx) - 2, 3):
                faces.append((vbase + int(idx[t]), vbase + int(idx[t + 1]), vbase + int(idx[t + 2])))
            tri_total += len(idx) // 3
            print("  节点 %d 网格 %s 图元：顶点 %d，三角 %d" % (node_index, mesh.get("name", "?"), len(pos), len(idx) // 3))

    if not positions:
        raise SystemExit("没有可导出的三角面")

    arr_pos = np.array(positions)
    print("包围盒：min=%s max=%s" % (np.round(arr_pos.min(axis=0), 3), np.round(arr_pos.max(axis=0), 3)))

    # V1.10.19：归一化到指定身高（脚底 y=0、x/z 居中）。敌人运行时按「敌人定义身高 × 体型」
    # 缩放，模型本身先归一到身高 1.0 才能保证 4.60 m 的设定值准确。
    if args.height > 0.0:
        src_min = arr_pos.min(axis=0)
        src_max = arr_pos.max(axis=0)
        src_h = float(src_max[1] - src_min[1])
        if src_h <= 1.0e-6:
            raise SystemExit("模型高度为 0，无法归一化")
        k = args.height / src_h
        cx = float(src_min[0] + src_max[0]) * 0.5
        cz = float(src_min[2] + src_max[2]) * 0.5
        shift = np.array([cx, float(src_min[1]), cz])
        for i in range(len(positions)):
            p = (np.array(positions[i]) - shift) * k
            positions[i] = [float(p[0]), float(p[1]), float(p[2])]
        arr_pos = np.array(positions)
        print("归一化：身高 %.3f → %.3f（缩放 %.4f），脚底 y=0，x/z 居中" % (src_h, args.height, k))
        print("包围盒：min=%s max=%s" % (np.round(arr_pos.min(axis=0), 3), np.round(arr_pos.max(axis=0), 3)))

    has_n = len(normals) == len(positions)
    has_uv = len(uvs) == len(positions)
    with open(args.obj, "w", encoding="utf-8") as f:
        f.write("# 由 tools/import_glb.py 从 glTF 转换（静止姿势烘焙，非绑定姿势）\n")
        f.write("# 坐标：Y 向上，正前 +Z；UV 已按 OBJ 约定翻转 V\n")
        for p in positions:
            f.write("v %.4f %.4f %.4f\n" % (p[0], p[1], p[2]))
        if has_uv:
            for t in uvs:
                f.write("vt %.5f %.5f\n" % (t[0], t[1]))
        if has_n:
            for n in normals:
                f.write("vn %.4f %.4f %.4f\n" % (n[0], n[1], n[2]))
        for a, b, c in faces:
            if has_n and has_uv:
                f.write("f %d/%d/%d %d/%d/%d %d/%d/%d\n" % (a + 1, a + 1, a + 1, b + 1, b + 1, b + 1, c + 1, c + 1, c + 1))
            elif has_uv:
                f.write("f %d/%d %d/%d %d/%d\n" % (a + 1, a + 1, b + 1, b + 1, c + 1, c + 1))
            else:
                f.write("f %d %d %d\n" % (a + 1, b + 1, c + 1))
    print("完成：%s（顶点 %d，三角 %d）" % (args.obj, len(positions), tri_total))


if __name__ == "__main__":
    main()
