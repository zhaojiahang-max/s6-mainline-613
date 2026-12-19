#!/bin/bash
# check-build-standard.sh — fast (<=5s) gate for the S6 6.13.7 kernel build standardization
# Usage: bash s6-mainline-613/scripts/check-build-standard.sh   -> exit 0 = pass
set -u
ROOT=/home/hi/s6-gitee
K=$ROOT/linux-6.13
S=$ROOT/s6-mainline-613/scripts/build-s6-613.sh
DEF=$K/arch/arm64/configs/sm7150-h130_defconfig
fail=0
chk() { if "$@"; then echo "PASS $*"; else echo "FAIL $*"; fail=1; fi; }

bash -n "$S" || { echo "FAIL bash -n build-s6-613.sh"; fail=1; }
[ -f "$DEF" ] || { echo "FAIL missing defconfig"; fail=1; }
cmp -s "$K/out/.config" "$DEF" || { echo "FAIL out/.config != sm7150-h130_defconfig"; fail=1; }
n=$(grep -cE '^CONFIG_(SND_SOC_WSA881X|TOUCHSCREEN_FTS|NTFS3_FS|DRM_PANEL_SHARP_H130_WQHD|ATH10K_SNOC|QCOM_PDC)=y' "$DEF" || true)
[ "$n" = 6 ] || { echo "FAIL key configs $n/6"; fail=1; }
for f in "$ROOT/docs/PRD.md" "$ROOT/docs/CONSTRAINTS.md" "$ROOT/docs/DEPLOYMENT.md" "$ROOT/docs/OPERATIONS.md" "$ROOT/docs/GATES.md"; do
  [ -f "$f" ] || { echo "FAIL missing $f"; fail=1; }
done
last=$ROOT/work/boot-s6-builtin-ufs-final.img
if [ -f "$last" ]; then
  sz=$(stat -c %s "$last"); [ "$sz" = 67108864 ] || { echo "FAIL final size $sz"; fail=1; }
else echo "FAIL missing final img"; fail=1; fi
if grep -rIlE '(ghp_[A-Za-z0-9]{20,}|github_pat_|sk-[A-Za-z0-9]{20,})' "$ROOT/docs" >/dev/null 2>&1; then echo "FAIL secret-like token in docs"; fail=1; fi
if [ $fail = 0 ]; then echo "CHECK_BUILD_STANDARD_OK"; exit 0; else echo "CHECK_BUILD_STANDARD_FAIL"; exit 1; fi
