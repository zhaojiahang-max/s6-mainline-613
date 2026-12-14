#!/usr/bin/env python3
"""
为步步高 S6 (P20H130) 打包 Android boot.img (v0 布局)。

不依赖 mkbootimg —— 直接按原厂 boot.img 的参数构造,确保能被 BL 识别。

用法:
  python3 pack_bootimg.py \
      --kernel /path/to/Image.gz \
      --dtb /path/to/sm7150-eebbk-h130.dtb \
      --ramdisk /path/to/ramdisk.cpio.gz \
      --out /path/to/boot-s6.img

参数来源:原厂 boot.img 头部解析(见 reference/BOOT-IMG-ANALYSIS.md):
  page_size=4096, kernel_addr=0x8000, ramdisk_addr=0x1000000, tags_addr=0x100
  cmdline 沿用原厂(含 selinux=permissive / usbconfig=adb / earlycon)。
"""
import argparse
import struct

MAGIC = b"ANDROID!"
PAGE_SIZE = 4096
KERNEL_ADDR = 0x8000
RAMDISK_ADDR = 0x1000000
SECOND_ADDR = 0x0
TAGS_ADDR = 0x100
NAME = b"s6-mainline-6.13"
CMDLINE = (
    b"console=ttyMSM0,921600n8 androidboot.hardware=qcom "
    b"androidboot.console=ttyMSM0 androidboot.memcg=1 "
    b"lpm_levels.sleep_disabled=1 video=vfb:640x400,bpp=32,memsize=3072000 "
    b"msm_rtb.filter=0x237 service_locator.enable=1 swiotlb=1 "
    b"androidboot.usbcontroller=a600000.dwc3 earlycon=msm_geni_serial,0x880000 "
    b"loop.max_part=7 buildvariant=user androidboot.selinux=permissive enforcing=0 "
    b"androidboot.usbconfig=adb androidboot.debuggable=1 androidboot.adb.secure=0"
)


def align(x: int, page: int = PAGE_SIZE) -> int:
    return (x + page - 1) // page * page


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--kernel", required=True)
    ap.add_argument("--dtb", required=False,
                    help="可选:设备树 blob,放到 ramdisk 之后(与原厂 boot.img 布局一致)")
    ap.add_argument("--ramdisk", required=True)
    ap.add_argument("--dt", required=False, help="可选:独立 DT 分区镜像,追加到末尾")
    ap.add_argument("--base-boot", required=False,
                    help="强烈建议:原厂 boot.img 或内含其 header 的文件。复制原厂 4KB header "
                         "(header_version=2/os_version/cmdline),只改 kernel/ramdisk 大小。")
    ap.add_argument("--out", required=True)
    ap.add_argument("--pad-to", type=int, default=0,
                    help="可选:把镜像尾部补零到指定总大小(原厂 boot 分区为 67108864=64MB)")
    args = ap.parse_args()

    # 重要:高通 ABL 从 ramdisk 之后的区域按 msm-id/board-id 挑选 DTB。
    # 因此 kernel 必须是纯 Image.gz(不含 DTB),DTB 单独放在 ramdisk 之后。
    kernel = open(args.kernel, "rb").read()
    ramdisk = open(args.ramdisk, "rb").read()

    kernel_off = PAGE_SIZE
    ramdisk_off = align(kernel_off + len(kernel))
    dt_off = align(ramdisk_off + len(ramdisk))

    if args.base_boot:
        # 原厂 header 是 header v2 布局:
        #   offset 40 = header_version(2), offset 44 = os_version,
        #   offset 48 = name[16], offset 64 = cmdline[1536]
        # 直接复制整块 4KB,只改 kernel_size / ramdisk_size,避免字段偏移错误。
        base = open(args.base_boot, "rb").read(PAGE_SIZE)
        if base[:8] != MAGIC:
            raise SystemExit("错误: --base-boot 不是有效的 ANDROID! boot 镜像")
        header = bytearray(base)
        struct.pack_into("<I", header, 8, len(kernel))     # kernel_size
        struct.pack_into("<I", header, 16, len(ramdisk))   # ramdisk_size
        hv = struct.unpack_from("<I", header, 40)[0]
        print("[OK] 使用原厂 header 模板: header_version=%d os_version=0x%x cmdline 原样保留"
              % (hv, struct.unpack_from("<I", header, 44)[0]))
    else:
        # 兼容旧行为(v0 布局)——注意此布局在 header v2 的 ABL 上会导致进 fastboot。
        header = bytearray(PAGE_SIZE)
        header[0:8] = MAGIC
        struct.pack_into(
            "<8I", header, 8,
            len(kernel), KERNEL_ADDR,
            len(ramdisk), RAMDISK_ADDR,
            0, SECOND_ADDR,
            TAGS_ADDR, PAGE_SIZE,
        )
        struct.pack_into("<I", header, 40, 2)              # header_version=2
        struct.pack_into("<I", header, 44, 0x16000140)     # os_version(原厂)
        header[64:64 + len(CMDLINE)] = CMDLINE             # cmdline 在 offset 64
        print("[WARN] 未指定 --base-boot,使用内置 v2 header;建议改用原厂模板。")

    blob = bytearray()
    blob += header
    blob += b"\0" * (kernel_off - len(blob))
    blob += kernel
    blob += b"\0" * (ramdisk_off - len(blob))
    blob += ramdisk
    if args.dtb:
        # DTB 紧跟 ramdisk(页对齐),与原厂 10 个 DTB 的存放方式一致。
        blob += b"\0" * (dt_off - len(blob))
        blob += open(args.dtb, "rb").read()
    if args.dt:
        dt2_off = align(len(blob))
        blob += b"\0" * (dt2_off - len(blob))
        blob += open(args.dt, "rb").read()

    if args.pad_to:
        if len(blob) > args.pad_to:
            raise SystemExit("错误: 镜像 %d 已超过 --pad-to %d" % (len(blob), args.pad_to))
        blob += b"\0" * (args.pad_to - len(blob))

    open(args.out, "wb").write(blob)
    print("[OK] boot.img ->", args.out)
    print("  size=%d  kernel=%d @0x%x  ramdisk=%d @0x%x" %
          (len(blob), len(kernel), KERNEL_ADDR, len(ramdisk), RAMDISK_ADDR))
    if args.pad_to:
        print("  padded to %d bytes (%.1f MB)" % (len(blob), len(blob) / 1024 / 1024))


if __name__ == "__main__":
    main()
