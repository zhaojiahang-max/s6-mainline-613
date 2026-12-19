# 架构 — S6 6.13.7 构建链路

```
arch/arm64/configs/sm7150-h130_defconfig   (唯一配置源 = out/.config 快照)
        │ make O=out sm7150-h130_defconfig
        ▼
linux-6.13/out/.config
        │ make O=out dtbs
        ▼
out/arch/arm64/boot/dts/qcom/sm7150-eebbk-h130.dtb
        ├─► work/sm7150-eebbk-h130.orig.dtb
        └─► linux-6.13/arch/arm64/kernel/s6_builtin.dtb   (内嵌进内核, setup.c s6_override_fdt)
        │ make O=out Image.gz
        ▼
out/arch/arm64/boot/Image.gz
        │
work/s6dbg_init.c + pcmtest.c → aarch64-linux-gnu-gcc -static → dbgroot/ → cpio gzip → s6dbg-initramfs.cpio.gz
        │
        ▼ pack_bootimg.py --kernel Image.gz --dtb stock-bbk-s6.dtb --ramdisk … --base-boot boot-header-original.bin --pad-to 67108864
work/boot-s6-builtin-ufs-<name>.img  → sha256 → /mnt/d/workspaces/s6-backup/test-s6-builtin-ufs-<name>.img
```

- 入口：`s6-mainline-613/scripts/build-s6-613.sh <name>`（默认 final）。
- 快速门槛：`s6-mainline-613/scripts/check-build-standard.sh`（≤5s，rc 0 = PASS）。
- 为什么 still 用 stock-bbk-s6.dtb 给 ABL：ABL 只认它自己的 DTB；真正用到的 sm7150-eebbk-h130.dtb 内嵌在内核里（s6_override_fdt 换掉）。
- 没有改内核行为；只把流程固化。
