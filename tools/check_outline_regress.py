#!/usr/bin/env python3
"""描边回归判据检查（阈值全部由参数计算，不使用魔法数）。

判据：
  1. 连续黑带：近黑像素沿某方向连续成段、且该段长度 >= 25% 画面对应边长时，视为「带」；
     带的厚度（垂直于带方向的连续行/列数）<= max(4·W_eff, 2·(W_eff + FXAA_footprint)·H/1080)
     - W_eff：描边宽度（当前分辨率下的像素，默认 1.5）
     - FXAA_footprint：FXAA 模糊足迹（像素，默认 1.5）
     - H/1080：分辨率项。双线合并带的厚度随分辨率增长（几何投影），故合并项按 H 缩放
     - 1080p / W0=1.5 时阈值 = 6 px，可容纳贴地时两条描边合并出的 4–5 px
  2. 成片填充：分块内「最大连通近黑域」占比 >= 50%（不用块内总占比，避免密集细线误报）
     - 分块边长 = max(32, 32×H/1080) px：不低于 32 px（标定窗口），高分辨率按比例放大以保持同样画面占比
  3. 全局近黑比例：整屏变黑的兜底指标（不是缺陷探测器），按分辨率分档：
       720p <= 5%，1080p <= 4%，1440p <= 4%
     - 档位取「实测最高值 + 约 1pp」；不用 1/H 公式（该公式预测 1440p 2.28%，
       实测 2.87%，已被数据证伪）
     - 旧 30 px 掠射黑带缺陷本身只占约 2.8%，在 3% 兜底内，是靠连续黑带判据抓住的

用法：
  python3 tools/check_outline_regress.py [--w0 1.5] [--fxaa 1.5] [--block 32]
                                          [--block-ratio 0.5] [--global-ratio 覆盖值]
                                          <图片1> [图片2 ...]
"""
import argparse
import re
import sys
from collections import deque

from PIL import Image

DARK_LUMA = 10   # 近黑判定：亮度 < 10（约等于 RGB 之和 < 30）


def load_mask(path):
    im = Image.open(path).convert('RGB')
    luma = im.convert('L')
    mask = luma.point(lambda v: 0 if v < DARK_LUMA else 1)
    return mask, im.size


def band_thickness(mask, w, h, min_run):
    """返回「带」的最大厚度（px）：带 = 长度 >= min_run 的近黑段，厚度 = 连续行/列数"""
    data = mask.tobytes()
    marked = []
    for y in range(h):
        row = data[y * w:(y + 1) * w]
        longest = 0
        for m in re.finditer(b'\x00+', row):
            n = m.end() - m.start()
            if n > longest:
                longest = n
        if longest >= min_run:
            marked.append(y)
    return _max_consecutive(marked)


def _max_consecutive(indices):
    best = 0
    cur = 0
    prev = -2
    for v in indices:
        cur = cur + 1 if v == prev + 1 else 1
        best = max(best, cur)
        prev = v
    return best


def max_connected_ratio(mask, w, h, block, need_ratio):
    """分块：只对总占比已达标的块算最大连通域占比（4 邻接）"""
    data = mask.tobytes()
    best = 0.0
    for by in range(0, h - block + 1, block):
        rows = [data[(by + i) * w: (by + i) * w + w] for i in range(block)]
        for bx in range(0, w - block + 1, block):
            dark = sum(rows[i][bx:bx + block].count(0) for i in range(block))
            if dark / float(block * block) < need_ratio:
                continue
            seen = [[False] * block for _ in range(block)]
            for y0 in range(block):
                for x0 in range(block):
                    if seen[y0][x0] or rows[y0][bx + x0] != 0:
                        continue
                    q = deque([(y0, x0)])
                    seen[y0][x0] = True
                    area = 0
                    while q:
                        cy, cx = q.popleft()
                        area += 1
                        for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                            ny, nx = cy + dy, cx + dx
                            if 0 <= ny < block and 0 <= nx < block and not seen[ny][nx] \
                                    and rows[ny][bx + nx] == 0:
                                seen[ny][nx] = True
                                q.append((ny, nx))
                    ratio = area / float(block * block)
                    if ratio > best:
                        best = ratio
    return best


def global_limit_for(height):
    """全局近黑兜底阈值：按实测分档，不按像素密度推公式"""
    if height <= 720:
        return 0.05
    return 0.04


def analyze(path, w0, fxaa, block, block_ratio, global_override=None):
    mask, (w, h) = load_mask(path)
    data = mask.tobytes()

    res_scale = h / 1080.0
    band_limit = max(4.0 * w0, 2.0 * (w0 + fxaa) * res_scale)
    block_px = max(block, int(round(block * res_scale)))
    th = band_thickness(mask, w, h, int(w * 0.25))
    tv = band_thickness(mask.transpose(Image.TRANSPOSE), h, w, int(h * 0.25))
    block_best = max_connected_ratio(mask, w, h, block_px, block_ratio)
    global_ratio = data.count(0) / float(w * h)
    global_limit = global_override if global_override is not None else global_limit_for(h)

    ok = (th <= band_limit and tv <= band_limit) and (block_best < block_ratio) \
        and (global_ratio <= global_limit)
    return {'name': path.split('/')[-1], 'size': f'{w}x{h}', 'th': th, 'tv': tv,
            'block': 100.0 * block_best, 'global': 100.0 * global_ratio,
            'ok': ok, 'limit': band_limit, 'block_px': block_px,
            'global_limit': 100.0 * global_limit}


def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument('--w0', type=float, default=1.5, help='描边宽度 W0（像素）')
    ap.add_argument('--fxaa', type=float, default=1.5, help='FXAA 足迹（像素）')
    ap.add_argument('--block', type=int, default=32, help='分块边长')
    ap.add_argument('--block-ratio', type=float, default=0.50, help='块内最大连通黑域占比上限')
    ap.add_argument('--global-ratio', type=float, default=None,
                    help='覆盖全局近黑兜底阈值（默认按分辨率分档：720p 5%，其余 4%）')
    ap.add_argument('images', nargs='+')
    args = ap.parse_args(argv[1:])

    if args.global_ratio is not None:
        print(f"参数：W0={args.w0:g}px  FXAA足迹={args.fxaa:g}px  分块基准={args.block}px@1080p  "
              f"块内连通上限={args.block_ratio:.0%}  全局兜底={args.global_ratio:.0%}（命令行覆盖）")
    else:
        print(f"参数：W0={args.w0:g}px  FXAA足迹={args.fxaa:g}px  分块基准={args.block}px@1080p  "
              f"块内连通上限={args.block_ratio:.0%}  全局兜底=分档（720p 5% / 1080p·1440p 4%）")
    print("推导：黑带厚度上限 = max(4×W0, 2×(W0+FXAA足迹)×H/1080)；"
          "分块边长 = max(32, 32×H/1080)\n")

    print(f"{'图片':<32}{'尺寸':<12}{'带阈值':>7}{'横带厚':>7}{'竖带厚':>7}{'块':>4}"
          f"{'块内连通':>9}{'全局近黑':>9}{'兜底':>7}  判定")
    failed = 0
    for path in args.images:
        r = analyze(path, args.w0, args.fxaa, args.block, args.block_ratio, args.global_ratio)
        verdict = '通过' if r['ok'] else '失败'
        failed += 0 if r['ok'] else 1
        print(f"{r['name']:<32}{r['size']:<12}{r['limit']:>7.1f}{r['th']:>7}{r['tv']:>7}"
              f"{r['block_px']:>4}{r['block']:>8.1f}%{r['global']:>8.2f}%"
              f"{r['global_limit']:>6.0f}%  {verdict}")
    print(f"\n合计 {len(args.images)} 张，失败 {failed} 张")
    return 0 if failed == 0 else 1


if __name__ == '__main__':
    sys.exit(main(sys.argv))
