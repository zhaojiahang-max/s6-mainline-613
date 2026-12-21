#!/bin/bash
set -euo pipefail
ROOT=/home/hi/s6-gitee
TASK=/mnt/c/Users/hi/Documents/Codex/2026-12-19/new-chat
OUT="$TASK/outputs/s6-bringup/android16-permanent/kernel-support"
export ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu-
cd "$ROOT/linux-6.13"
echo "ANDROID_BOOT_KERNEL_BUILD_START $(date -Is) JOBS=$(nproc)"
cmp out/.config arch/arm64/configs/sm7150-h130_defconfig
for name in ARM64 ARCH_QCOM DRM_MSM SCSI_UFS_QCOM PINCTRL_SM7150 QCOM_Q6V5_ADSP EROFS_FS NTFS3_FS DMABUF_HEAPS ANDROID_BINDER_IPC DM_VERITY DM_VERITY_FEC; do
    grep -qx "CONFIG_${name}=y" out/.config
done
grep -qx '# CONFIG_LOGO is not set' out/.config
make O=out -j"$(nproc)" dtbs
DTB=out/arch/arm64/boot/dts/qcom/sm7150-eebbk-h130.dtb
[ "$(fdtget "$DTB" /firmware/android boot_devices)" = soc@0/1d84000.ufshc ]
cp "$DTB" arch/arm64/kernel/s6_builtin.dtb
touch arch/arm64/kernel/s6_builtin_dtb.S
make O=out -j"$(nproc)" Image.gz
bash "$ROOT/s6-mainline-613/scripts/check-build-standard.sh"
cp out/arch/arm64/boot/Image.gz "$OUT/android-boot-support1-Image.gz"
cp "$DTB" "$OUT/android-boot-support1.dtb"
bash scripts/extract-ikconfig out/arch/arm64/boot/Image.gz > "$OUT/embedded.config"
cmp "$OUT/embedded.config" out/.config
cp out/include/generated/utsrelease.h "$OUT/utsrelease.h"
cp out/include/generated/utsversion.h "$OUT/utsversion.h"
sha256sum "$OUT/android-boot-support1-Image.gz" "$OUT/android-boot-support1.dtb" "$OUT/android-boot-support1.config"
echo "ANDROID_BOOT_KERNEL_BUILD_OK $(date -Is)"
