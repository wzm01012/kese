#!/usr/bin/env python3
"""把 Noto Sans CJK SC 子集化为 assets/fonts/ui_cjk.otf（只保留 src/ 里实际用到的字符）。

用法：python3 tools/gen_ui_font.py
依赖：fonttools（pip install fonttools）；系统字体 NotoSansCJK-Regular.ttc。
改了 UI 文案后需要同时跑 tools/gen_glyph_ranges.py 和本脚本，否则新字会显示成 '?'。
"""
import pathlib

from fontTools import subset
from fontTools.ttLib import TTCollection

FONT_CANDIDATES = [
    "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
    "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.otf",
    "/usr/share/fonts/truetype/noto/NotoSansCJK-Regular.ttc",
]

root = pathlib.Path(__file__).resolve().parent.parent
chars = set()
for pattern in ("src/**/*.cpp", "src/**/*.h", "shaders/*.glsl", "shaders/*.vert", "shaders/*.frag"):
    for path in root.glob(pattern):
        chars |= set(path.read_text(encoding="utf-8"))
chars |= set(" ·—×→↑←↓◆●○□■△▲°")
chars = {c for c in chars if ord(c) >= 0x20}

src = next((p for p in FONT_CANDIDATES if pathlib.Path(p).exists()), None)
if src is None:
    raise SystemExit("找不到 Noto Sans CJK 字体，请先安装 fonts-noto-cjk")

if src.endswith(".ttc"):
    coll = TTCollection(src)
    font = None
    for face in coll.fonts:
        names = {r.toUnicode() for r in face["name"].names if r.nameID in (1, 4, 6)}
        if any("SC" in n for n in names):
            font = face
            break
    if font is None:
        raise SystemExit("TTC 中没有找到 SC 字面")
else:
    from fontTools.ttLib import TTFont

    font = TTFont(src)

opts = subset.Options()
opts.layout_features = ["*"]
opts.name_IDs = ["*"]
opts.notdef_outline = True
opts.recalc_bounds = True
sub = subset.Subsetter(options=opts)
sub.populate(unicodes=[ord(c) for c in chars])
sub.subset(font)

out = root / "assets/fonts/ui_cjk.otf"
font.save(str(out))
print(f"生成 {out}（{len(chars)} 个字符，{out.stat().st_size} 字节）")
