#!/usr/bin/env bash
# 一键构建并运行（默认进入 60 秒 demo）
set -euo pipefail
cd "$(dirname "$0")/.."

if [ ! -x build/kese_v0 ]; then
    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build -j"$(nproc)"
fi

cd build
exec ./kese_v0 "$@"
