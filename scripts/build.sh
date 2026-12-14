#!/usr/bin/env bash
# S6 (P20H130) Linux 6.13.7 主线内核一键编译脚本
# 在 ubuntu-22.04/24.04 上运行；默认用 GNU aarch64 交叉编译器。
# 用法: bash build.sh /path/to/output
set -euo pipefail

KERNEL_REPO="https://github.com/sm7150-mainline/linux.git"
KERNEL_REF="v6.13.7"
WORKDIR="${1:-$(pwd)/build}"
OVERLAY="$(cd "$(dirname "$0")/.." && pwd)"

echo "===== 0. 工作目录: $WORKDIR ====="
mkdir -p "$WORKDIR"
cd "$WORKDIR"

echo "===== 1. 获取 sm7150-mainline v6.13.7 ====="
if [ ! -d linux/.git ]; then
    git clone --depth=1 --branch "$KERNEL_REF" "$KERNEL_REPO" linux
fi
KDIR="$WORKDIR/linux"
echo "内核版本: $(make -s -C "$KDIR" kernelversion)"

echo "===== 2. 挂载 S6 DTS / config ====="
python3 "$OVERLAY/scripts/stage_s6_dts.py" --kernel-dir "$KDIR" --overlay-dir "$OVERLAY"

echo "===== 3. 安装工具链依赖（如缺）====="
if ! command -v aarch64-linux-gnu-gcc >/dev/null 2>&1; then
    sudo apt-get update -qq
    sudo apt-get install -y -qq gcc-aarch64-linux-gnu device-tree-compiler bc bison flex libssl-dev
fi

echo "===== 4. 生成配置 ====="
cd "$KDIR"
make O=out ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- \
    defconfig sm7150.config sm7150-h130.config

echo "===== 5. 编译 Image.gz + DTB ====="
make O=out ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- -j"$(nproc)" \
    Image.gz dtbs 2>&1 | tee "$WORKDIR/build.log"

echo "===== 6. 产物 ====="
IMG="out/arch/arm64/boot/Image.gz"
DTB="out/arch/arm64/boot/dts/qcom/sm7150-eebbk-h130.dtb"
ls -lh "$IMG" "$DTB"

echo "===== 7. 打包 boot.img ====="
# 复用原厂 ramdisk (用户态与内核版本无关);首次可先用它进 Android init。
RAMDISK="$OVERLAY/output/ramdisk-original.cpio.gz"
if [ ! -f "$RAMDISK" ]; then
    echo "缺少 ramdisk,跳过打包。可先从原厂 boot.img 提取 (见 pack_bootimg.py 注释)。"
else
    BOOTIMG="$OVERLAY/output/boot-s6.img"
    BASE_HDR="$OVERLAY/output/boot-header-original.bin"   # 原厂 4KB header (header v2)
    python3 "$OVERLAY/scripts/pack_bootimg.py" \
        --kernel "$KDIR/$IMG" --dtb "$KDIR/$DTB" \
        --ramdisk "$RAMDISK" --base-boot "$BASE_HDR" \
        --out "$BOOTIMG" \
        --pad-to 67108864   # 对齐原厂 boot 分区 64MB(尾部补零)
    echo "已生成 boot.img: $BOOTIMG"
    echo "刷入方式(临时,不覆盖原厂): fastboot boot $BOOTIMG"
fi
