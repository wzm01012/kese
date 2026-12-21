#!/usr/bin/env python3
"""从 src/ 下的源码提取全部字符，生成 src/ui/UiGlyphs.h（供 ImGui 精确烘焙字形）。"""
import pathlib

root = pathlib.Path(__file__).resolve().parent.parent
chars = set()
for pattern in ("src/**/*.cpp", "src/**/*.h", "shaders/*.glsl", "shaders/*.vert", "shaders/*.frag"):
    for path in root.glob(pattern):
        chars |= set(path.read_text(encoding="utf-8"))
chars |= set(" ·—×→↑←↓◆●○□■△▲°")
chars = "".join(sorted(c for c in chars if ord(c) >= 0x20 and c not in "\n\r\t\\\""))
header = '''#pragma once
// 本文件由 tools/gen_glyph_ranges.py 生成，勿手改。
// 内容：UI 实际用到的全部字符，供 ImGui 精确烘焙字形（避免烘焙整套 CJK）。
static const char* kUiGlyphUtf8 = reinterpret_cast<const char*>(u8"%s");
''' % chars
(root / "src/ui/UiGlyphs.h").write_text(header, encoding="utf-8")
print("生成 src/ui/UiGlyphs.h，字符数", len(chars))
