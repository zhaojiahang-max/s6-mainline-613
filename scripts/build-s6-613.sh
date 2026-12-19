#!/bin/bash
# Build the S6 (EEBBK P20H130, SM7150P) Linux 6.13.7 mainline kernel image.
# Usage: bash s6-mainline-613/scripts/build-s6-613.sh [name]   (default: final)
#
# - config: full snapshot arch/arm64/configs/sm7150-h130_defconfig (all S6 deltas)
# - builtin DTB: sm7150-eebbk-h130.dtb copied to arch/arm64/kernel/s6_builtin.dtb
#   (embedded by s6_builtin_dtb.S; setup.c s6_override_fdt() swaps ABL's FDT)
# - boot img: 64MB, stock header v2 (output/boot-header-original.bin), stock DTB
#   for ABL (work/stock-bbk-s6.dtb), debug initramfs (serial /init commands)
set -e
ROOT=/home/hi/s6-gitee
K=$ROOT/linux-6.13
W=$ROOT/work
NAME=${1:-final}
export ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu-
cd $K
make O=out sm7150-h130_defconfig
make O=out -j12 dtbs
cp out/arch/arm64/boot/dts/qcom/sm7150-eebbk-h130.dtb $W/sm7150-eebbk-h130.orig.dtb
cp out/arch/arm64/boot/dts/qcom/sm7150-eebbk-h130.dtb arch/arm64/kernel/s6_builtin.dtb
touch arch/arm64/kernel/s6_builtin_dtb.S
make O=out -j12 Image.gz
cd $W
aarch64-linux-gnu-gcc -static -O2 -o dbgroot/init s6dbg_init.c
aarch64-linux-gnu-gcc -static -O2 -o dbgroot/pcmtest pcmtest.c
(cd dbgroot && find . -print0 | cpio --null -o -H newc 2>/dev/null | gzip -9) > s6dbg-initramfs.cpio.gz
cd $ROOT
python3 s6-mainline-613/scripts/pack_bootimg.py --kernel linux-6.13/out/arch/arm64/boot/Image.gz --dtb work/stock-bbk-s6.dtb --ramdisk work/s6dbg-initramfs.cpio.gz --base-boot output/boot-header-original.bin --pad-to 67108864 --out work/boot-s6-builtin-ufs-$NAME.img
sha256sum work/boot-s6-builtin-ufs-$NAME.img
cp work/boot-s6-builtin-ufs-$NAME.img /mnt/d/workspaces/s6-backup/test-s6-builtin-ufs-$NAME.img
echo BUILD_OK $NAME

