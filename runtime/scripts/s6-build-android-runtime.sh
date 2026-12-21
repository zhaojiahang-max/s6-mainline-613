#!/bin/bash
set -euo pipefail
ROOT=/home/hi/s6-gitee
TASK=/mnt/c/Users/hi/Documents/Codex/2026-12-19/new-chat
OUT="$TASK/outputs/s6-bringup/android16-permanent/kernel-runtime"
export ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu-
cd "$ROOT/linux-6.13"
cmp out/.config arch/arm64/configs/sm7150-h130_defconfig
make O=out -j"$(nproc)" dtbs
DTB=out/arch/arm64/boot/dts/qcom/sm7150-eebbk-h130.dtb
[ "$(fdtget "$DTB" /firmware/android boot_devices)" = soc@0/1d84000.ufshc ]
cp "$DTB" arch/arm64/kernel/s6_builtin.dtb
touch arch/arm64/kernel/s6_builtin_dtb.S
make O=out -j"$(nproc)" Image.gz
bash "$ROOT/s6-mainline-613/scripts/check-build-standard.sh"
cp out/arch/arm64/boot/Image.gz "$OUT/android-runtime1-Image.gz"
cp "$DTB" "$OUT/android-runtime1.dtb"
bash scripts/extract-ikconfig out/arch/arm64/boot/Image.gz > "$OUT/embedded.config"
cmp "$OUT/embedded.config" out/.config
cmp out/.config arch/arm64/configs/sm7150-h130_defconfig
cp out/include/generated/utsrelease.h "$OUT/utsrelease.h"
cp out/include/generated/utsversion.h "$OUT/utsversion.h"
sha256sum "$OUT/android-runtime1-Image.gz" "$OUT/android-runtime1.dtb" "$OUT/android-runtime1.config"
echo "ANDROID_RUNTIME_KERNEL_BUILD_OK $(date -Is) JOBS=$(nproc)"
