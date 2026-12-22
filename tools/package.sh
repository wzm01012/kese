#!/usr/bin/env bash
# 打包可运行产物：dist/kese_v0-<时间戳>.tar.gz
# 解包后直接 ./kese_v0 即可运行（shaders/ 与 assets/ 必须与可执行文件同级）
set -euo pipefail
cd "$(dirname "$0")/.."

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"

STAMP="$(date +%Y%m%d_%H%M)"
VER="$(sed -n 's/^#define KESE_VERSION "\(.*\)"/\1/p' src/core/Version.h | head -1)"
[ -n "${VER}" ] || { echo "读不到 src/core/Version.h 的 KESE_VERSION"; exit 1; }
NAME="kese_v0-V${VER}-${STAMP}"
OUT="dist/${NAME}"
rm -rf "${OUT}"
mkdir -p "${OUT}"

cp build/kese_v0 "${OUT}/"
cp -r shaders "${OUT}/"
cp -r assets "${OUT}/"
cp README.md "${OUT}/"
mkdir -p "${OUT}/docs"
cp docs/V0_灰盒_建设说明.md docs/验收报告.md "${OUT}/docs/" 2>/dev/null || true

tar -C dist -czf "dist/${NAME}.tar.gz" "${NAME}"
echo "打包完成：dist/${NAME}.tar.gz"
