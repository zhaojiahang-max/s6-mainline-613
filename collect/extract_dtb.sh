#!/usr/bin/env bash
# ============================================================
# 在电脑上运行：从 boot.img / dtbo.img 提取并反编译设备树
# 依赖: sudo apt install abootimg device-tree-compiler unzip
# 用法: bash extract_dtb.sh /path/to/boot.img [输出目录]
# ============================================================
set -euo pipefail

BOOTIMG="${1:?用法: bash extract_dtb.sh <boot.img> [输出目录]}"
OUT="${2:-./dtb-out}"
mkdir -p "$OUT"

echo "===== 0. 安装依赖 ====="
if ! command -v dtc >/dev/null 2>&1; then
  sudo apt-get update -qq && sudo apt-get install -y -qq device-tree-compiler unzip
fi

echo "===== 1. 解包 boot.img ====="
# 优先用 unpack_bootimg（AOSP 官方，支持 Android 11 boot header v3/v4）
if command -v unpack_bootimg >/dev/null 2>&1; then
  unpack_bootimg --boot_img "$BOOTIMG" --out "$OUT/unpacked" > "$OUT/boot-info.txt" 2>&1
elif command -v abootimg >/dev/null 2>&1; then
  mkdir -p "$OUT/unpacked"
  (cd "$OUT/unpacked" && abootimg -x "$BOOTIMG" > "$OUT/boot-info.txt" 2>&1)
  abootimg -u "$BOOTIMG" > /dev/null 2>&1 || true
else
  echo "安装 abootimg..."
  sudo apt-get install -y -qq abootimg
  mkdir -p "$OUT/unpacked"
  (cd "$OUT/unpacked" && abootimg -x "$BOOTIMG" > "$OUT/boot-info.txt" 2>&1)
fi
echo "--- boot 信息 ---"
cat "$OUT/boot-info.txt" 2>/dev/null | head -20 || true

echo "===== 2. 提取 DTB ====="
# 检查 boot.img 里是否内嵌 dtb
DTB_BIN=""
for cand in "$OUT/unpacked/dtb" "$OUT/unpacked/dt.img" "$OUT/unpacked/second"; do
  [ -s "$cand" ] && DTB_BIN="$cand" && break
done

if [ -n "$DTB_BIN" ]; then
  echo "找到内嵌 DTB: $DTB_BIN ($(stat -c%s "$DTB_BIN") 字节)"
  cp "$DTB_BIN" "$OUT/h130.dtb"
else
  echo "boot.img 内无内嵌 dtb，尝试同目录 dtbo.img / 从设备拉取..."
  # 若有 dtbo.img 则从制造脚本反编译
  for dtbo in "$(dirname "$BOOTIMG")"/dtbo.img "$(dirname "$BOOTIMG")"/dtb.img; do
    if [ -f "$dtbo" ]; then
      echo "处理 $dtbo"
      if command -v mkdtimg >/dev/null 2>&1; then
        mkdtimg dump "$dtbo" -o "$OUT/dtbo" || true
        ls "$OUT/dtbo" 2>/dev/null | head
      fi
    fi
  done
fi

echo "===== 3. 反编译 DTB → DTS ====="
if [ -f "$OUT/h130.dtb" ]; then
  dtc -I dtb -O dts -o "$OUT/h130-downstream.dts" "$OUT/h130.dtb" 2>"$OUT/dtc-warnings.txt"
  echo "✅ 反编译完成: $OUT/h130-downstream.dts"
  echo "--- 关键硬件行（摘录）---"
  grep -iE 'qcom,msm-id|qcom,board-id|compatible|cont_splash|ramoops|panel|dsi|fts|focal|goodix' \
    "$OUT/h130-downstream.dts" | head -40 || true
else
  echo "⚠️ 未找到 DTB。请提供 dtbo.img 或确认 boot.img 是否含 dtb。"
fi

echo ""
echo "===== 输出文件 ====="
ls -lh "$OUT"
