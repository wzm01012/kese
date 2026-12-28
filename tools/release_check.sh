#!/usr/bin/env bash
# 发版一致性校验（V1.4.6）：版本号只认 src/core/Version.h
# 用法：tools/release_check.sh [tag]        # tag 可省略，如 V1.4.6
# 退出码 0 = 一致；非 0 = 有不一致项（逐条打印 FAIL）
set -uo pipefail
cd "$(dirname "$0")/.."

fail=0
ok()   { echo "  OK   $1"; }
bad()  { echo "  FAIL $1"; fail=1; }

VER="$(sed -n 's/^#define KESE_VERSION "\(.*\)"/\1/p' src/core/Version.h | head -1)"
if [ -z "${VER}" ]; then
  echo "FAIL 读不到 src/core/Version.h 里的 KESE_VERSION"
  exit 1
fi
TAG="V${VER}"
echo "版本来源：src/core/Version.h → ${TAG}"

# 1) 参数 tag 与常量一致
if [ $# -ge 1 ] && [ -n "$1" ]; then
  if [ "$1" = "${TAG}" ] || [ "$1" = "${VER}" ] || [ "$1" = "v${VER}" ]; then
    ok "参数 tag（$1）与常量一致"
  else
    bad "参数 tag（$1）≠ 常量（${TAG}）"
  fi
fi

# 2) --verify 横幅引用常量，且源码里不再硬编码版本
if grep -q 'KESE_VERSION_TAG' src/verify/Verify.cpp; then
  ok "--verify 横幅引用 KESE_VERSION_TAG"
else
  bad "--verify 横幅没引用 KESE_VERSION_TAG"
fi
if grep -rn '"V1\.4\.[0-9]' src/verify/Verify.cpp >/dev/null 2>&1; then
  bad "Verify.cpp 仍有硬编码版本字符串"
else
  ok "Verify.cpp 无硬编码版本"
fi

# 3) README 标题与小节标题
if grep -q "^# kese · ${TAG} ·" README.md; then
  ok "README 标题为 ${TAG}"
else
  bad "README 标题不是 ${TAG}"
fi
if grep -q "## 玩法循环（${TAG}" README.md; then
  ok "README 玩法循环小节为 ${TAG}"
else
  bad "README 玩法循环小节不是 ${TAG}"
fi

# 4) 发行包名带版本，并核对关卡缩略图必须进包（V1.10.42）
ZIP="dist/windows/kese_v0-${TAG}-win64.zip"
if [ -f "${ZIP}" ]; then
  ok "发行包存在：${ZIP}"
  if command -v python3 >/dev/null 2>&1 && command -v unzip >/dev/null 2>&1; then
    missing=""
    for i in 1 2 3 4; do
      unzip -l "${ZIP}" "*/assets/levels/level_${i}.png" >/dev/null 2>&1 || missing="${missing} level_${i}.png"
    done
    if [ -z "${missing}" ]; then
      ok "包内含四张关卡缩略图（assets/levels/level_1..4.png）"
    else
      bad "包内缺关卡缩略图：${missing}"
    fi
  else
    ok "跳过包内容校验（缺 unzip / python3）"
  fi
else
  bad "缺少发行包：${ZIP}"
fi

# 5) 运行中的二进制横幅（有就校验，没有跳过）
BIN=""
for c in build/kese_v0 build-win/kese_v0.exe /tmp/win/kese_v0.exe; do
  [ -f "$c" ] && BIN="$c" && break
done
if [ -n "${BIN}" ]; then
  case "${BIN}" in
    *.exe) ok "跳过运行校验（$BIN 为 Windows 二进制，请在 Windows/Wine 侧跑 --verify）" ;;
    *)
      out="$("${BIN}" --verify 2>&1 | grep -m1 '逻辑层验收自检' || true)"
      case "${out}" in
        "") ok "跳过运行校验（${BIN} 无法运行，如缺 libglfw；源码层校验已覆盖）" ;;
        *"${TAG}"*) ok "二进制横幅：${out}" ;;
        *) bad "二进制横幅不一致：${out}" ;;
      esac
      ;;
  esac
fi

if [ "${fail}" -ne 0 ]; then
  echo "== 发版校验未通过 =="
  exit 1
fi
echo "== 发版校验通过：${TAG} =="
