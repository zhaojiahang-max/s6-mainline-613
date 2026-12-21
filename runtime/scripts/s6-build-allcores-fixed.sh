#!/bin/bash
set -euo pipefail
ROOT=/home/hi/s6-gitee
TASK=/mnt/c/Users/hi/Documents/Codex/2026-12-19/new-chat
OUT="$TASK/outputs/s6-bringup"
NAME=allcores-fixed1
REJECTED="$OUT/rejected-allcores-config-$(date +%Y%m%d-%H%M%S)"
mkdir -p "$REJECTED"
cd "$ROOT/linux-6.13"
cp out/.config "$REJECTED/wrong-platform.config"
cp out/arch/arm64/boot/Image.gz "$REJECTED/wrong-platform-Image.gz"
cp "$OUT/android16-graphics/android-kernel-6.13.7-allcores-build.log" "$REJECTED/previous-build-summary.txt"
printf '%s\n' 'REJECTED: ARM64 build lost CONFIG_ARCH_QCOM, MSM DRM, Qualcomm UFS and other S6 options. Do not flash.' > "$REJECTED/DO-NOT-FLASH.txt"
export ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu-
echo "BUILD_START=$(date -Is) JOBS=$(nproc) ARCH=$ARCH CROSS_COMPILE=$CROSS_COMPILE"
sha256sum arch/arm64/configs/sm7150-h130_defconfig
make O=out sm7150-h130_defconfig
for option in ARM64 ARCH_QCOM DRM_MSM SCSI_UFS_QCOM PINCTRL_SM7150 QCOM_Q6V5_ADSP EROFS_FS NTFS3_FS DMABUF_HEAPS ANDROID_BINDER_IPC; do
    grep -qx "CONFIG_${option}=y" out/.config || { echo "Missing required option $option"; exit 1; }
done
grep -qx '# CONFIG_LOGO is not set' out/.config
cp out/.config "$OUT/$NAME.config"
make O=out -j"$(nproc)" dtbs
cp out/arch/arm64/boot/dts/qcom/sm7150-eebbk-h130.dtb arch/arm64/kernel/s6_builtin.dtb
touch arch/arm64/kernel/s6_builtin_dtb.S
make O=out -j"$(nproc)" Image.gz
# Reuse the already verified #177 ramdisk/header/ABL DTB; replace only its kernel.
python3 "$TASK/work/s6-pack-allcores-fixed.py"
echo "BUILD_COMPLETE=$(date -Is)"
