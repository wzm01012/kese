#!/usr/bin/env bash
# 打 Windows 发行包（V1.4.6）：包名自动带版本，与 src/core/Version.h 一致
# 用法：tools/package_win.sh <kese_v0.exe 路径> [输出目录，默认 dist/windows]
set -euo pipefail
cd "$(dirname "$0")/.."

EXE="${1:?用法: tools/package_win.sh <kese_v0.exe 路径> [输出目录]}"
OUTDIR="${2:-dist/windows}"
VER="$(sed -n 's/^#define KESE_VERSION "\(.*\)"/\1/p' src/core/Version.h | head -1)"
[ -n "${VER}" ] || { echo "读不到 src/core/Version.h 的 KESE_VERSION"; exit 1; }

NAME="kese_v0-V${VER}-win64"
STAGE="/tmp/pkg/${NAME}"
rm -rf "${STAGE}" "${OUTDIR}/${NAME}.zip"
mkdir -p "${STAGE}/docs" "${OUTDIR}"
cp "${EXE}" "${STAGE}/kese_v0.exe"
cp -r shaders assets "${STAGE}/"
cp README.md "${STAGE}/"
cp docs/验收报告.md docs/WEAPONS.md docs/V0_灰盒_建设说明.md "${STAGE}/docs/" 2>/dev/null || true

python3 - "${STAGE}" "${OUTDIR}/${NAME}.zip" <<'PY'
import shutil, sys
stage, out = sys.argv[1], sys.argv[2]
base = stage.rsplit('/', 1)[-1]
shutil.make_archive(out[:-4], 'zip', stage.rsplit('/', 1)[0], base)
PY
echo "打包完成：${OUTDIR}/${NAME}.zip"
