#!/usr/bin/env python3
"""把 Quaternius「Ultimate Gun Pack」（CC0）的原始 OBJ 转成游戏用的武器资产。

只做几何朝向适配，不改模型造型：
- 枪械源模型：枪口朝本地 +X、+Y 朝上 → 绕 Y 轴 +90°，把枪口转到 -Z
  （与仓库既有约定一致：武器本地 -Z 是枪口，WeaponAssetDef.yawDeg = 180）。
- 近战刀：源模型刀刃朝 +X → 绕 Z 轴 +90°，把刀刃长轴转到 +Y
  （Viewmodel 的近战分支按「长轴 = 本地 +Y」挥砍）。

不做缩放 / 居中：运行时 AssetLibrary::normalizeModel 会统一归一化（包围盒居中 + 最长轴 = 1）。

用法：
    python3 tools/prep_weapon_models.py <解包后的 OBJ 目录> <输出目录>
例：
    python3 tools/prep_weapon_models.py \\
        "/tmp/Ultimate Gun Pack - July 2019/OBJ" assets/weapons
"""
import os
import sys

# (输出文件, 源文件（相对源目录）, 变换, 说明)
MANIFEST = [
    ("rifle_ar1.obj", "AssaultRifle_1.obj", "yaw", "战术步枪：突击步枪"),
    ("pistol_p4.obj", "Pistol_4.obj", "yaw", "手枪：制式手枪"),
    ("shotgun_s3.obj", "Shotgun_3.obj", "yaw", "霰弹枪：泵动霰弹枪"),
    ("laser_sr2.obj", "SniperRifle_2.obj", "yaw", "激光枪：长管带镜狙击枪"),
    ("tesla_bp2.obj", "Bullpup_2.obj", "yaw", "电磁枪：无托结构"),
    ("grenade_so.obj", "Shotgun_SawedOff.obj", "yaw", "榴弹发射器：短管折开式"),
    ("blade_bayonet.obj", "Accessories/Bayonet_2.obj", "blade", "振动刀：刺刀"),
]

HEADER = """# 来源：Quaternius「Ultimate Gun Pack」（CC0 1.0）
# 条目页：https://opengameart.org/content/low-poly-guns-pack
# 由 tools/prep_weapon_models.py 从 {src} 转换：{desc}，{xform}
# 仅调整朝向（不改造型 / 不缩放），许可与署名见 assets/LICENSES.md
"""


def rotate(p, mode):
    x, y, z = p
    if mode == "yaw":      # 绕 Y +90°：+X（枪口）→ -Z
        return (z, y, -x)
    if mode == "blade":    # 绕 Z +90°：+X（刀尖）→ +Y
        return (-y, x, z)
    return (x, y, z)


def convert(src_path, dst_path, mode, desc):
    verts = []
    faces = []
    for line in open(src_path, "r", encoding="utf-8", errors="ignore"):
        if line.startswith("v "):
            parts = line.split()
            verts.append(rotate((float(parts[1]), float(parts[2]), float(parts[3])), mode))
        elif line.startswith("f "):
            idx = []
            for tok in line.split()[1:]:
                raw = int(tok.split("/")[0])
                idx.append(raw if raw > 0 else len(verts) + raw + 1)   # 统一写正索引
            if len(idx) >= 3:
                faces.append(idx)

    os.makedirs(os.path.dirname(dst_path), exist_ok=True)
    with open(dst_path, "w", encoding="utf-8") as f:
        xform = "绕 Y +90°（枪口 +X → -Z）" if mode == "yaw" else "绕 Z +90°（刀尖 +X → +Y）"
        f.write(HEADER.format(src=os.path.basename(src_path), desc=desc, xform=xform))
        for p in verts:
            f.write("v %.6f %.6f %.6f\n" % p)
        for idx in faces:
            f.write("f " + " ".join(str(i) for i in idx) + "\n")
    return len(verts), len(faces)


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        return 2
    src_dir, out_dir = sys.argv[1], sys.argv[2]
    total_v = total_f = 0
    for out_name, src_rel, mode, desc in MANIFEST:
        src = os.path.join(src_dir, src_rel)
        if not os.path.isfile(src):
            print("缺失源文件：%s" % src)
            return 1
        v, fc = convert(src, os.path.join(out_dir, out_name), mode, desc)
        total_v += v
        total_f += fc
        print("%-20s ← %-26s %5d 顶点 / %5d 面" % (out_name, src_rel, v, fc))
    print("完成：%d 个模型，共 %d 顶点 / %d 面" % (len(MANIFEST), total_v, total_f))
    return 0


if __name__ == "__main__":
    sys.exit(main())
