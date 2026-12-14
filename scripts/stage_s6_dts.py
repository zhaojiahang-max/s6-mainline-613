#!/usr/bin/env python3
"""
把 S6 的 DTS、config 和 Sharp panel 驱动挂载到 sm7150-mainline v6.13.7。
用法:
    python3 stage_s6_dts.py --kernel-dir /path/to/linux --overlay-dir /path/to/s6-mainline-6.13

全部操作幂等，可重复执行:
  1. 复制 DTS，并登记到 arm64 DTS Makefile
  2. 复制 sm7150-h130.config 到 arch/arm64/configs/
  3. 复制 Sharp panel 驱动，并登记到 DRM panel Kconfig/Makefile
"""
import argparse
import shutil
from pathlib import Path

DTS_NAME = "sm7150-eebbk-h130.dts"
CFG_NAME = "sm7150-h130.config"
PANEL_DRIVER_NAME = "panel-sharp-h130-wqhd.c"
PANEL_KCONFIG_NAME = "Kconfig.sharp-h130"
MAKEFILE_LINE = "dtb-$(CONFIG_ARCH_QCOM)\t+= sm7150-eebbk-h130.dtb"
PANEL_MAKEFILE_LINE = (
    "obj-$(CONFIG_DRM_PANEL_SHARP_H130_WQHD) += panel-sharp-h130-wqhd.o"
)
PANEL_KCONFIG_ANCHOR = "config DRM_PANEL_SHARP_LQ101R1SX01"
PANEL_MAKEFILE_ANCHOR = (
    "obj-$(CONFIG_DRM_PANEL_SHARP_LQ101R1SX01) += panel-sharp-lq101r1sx01.o"
)


def insert_before_once(path: Path, anchor: str, addition: str, label: str) -> None:
    """Insert text before a unique upstream anchor, or skip if already present."""
    text = path.read_text(encoding="utf-8")
    if addition.strip() in text:
        print(f"[OK] {label} 已存在，跳过")
        return
    if text.count(anchor) != 1:
        raise SystemExit(f"[错误] {path} 中锚点不唯一或不存在: {anchor}")

    addition = addition.rstrip("\n") + "\n"
    text = text.replace(anchor, addition + anchor, 1)
    path.write_text(text, encoding="utf-8")
    print(f"[OK] 已登记 {label}: {path}")


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--kernel-dir", required=True, help="sm7150-mainline 内核根目录")
    ap.add_argument("--overlay-dir", required=True, help="本 overlay 工作区根目录")
    args = ap.parse_args()

    kernel = Path(args.kernel_dir).resolve()
    overlay = Path(args.overlay_dir).resolve()

    dts_dst_dir = kernel / "arch" / "arm64" / "boot" / "dts" / "qcom"
    cfg_dst_dir = kernel / "arch" / "arm64" / "configs"
    dts_dst_dir.mkdir(parents=True, exist_ok=True)
    cfg_dst_dir.mkdir(parents=True, exist_ok=True)

    # 1. 复制 DTS
    src_dts = overlay / "kernel" / "dts" / DTS_NAME
    if not src_dts.is_file():
        raise SystemExit(f"[错误] 找不到 DTS: {src_dts}")
    shutil.copy2(src_dts, dts_dst_dir / DTS_NAME)
    print(f"[OK] DTS -> {dts_dst_dir / DTS_NAME}")

    # 2. 追加 Makefile（幂等）
    mk = dts_dst_dir / "Makefile"
    text = mk.read_text(encoding="utf-8")
    if "sm7150-eebbk-h130.dtb" in text:
        print("[OK] Makefile 已含 h130 条目，跳过")
    else:
        # 找到第一个 dtb-$(CONFIG_ARCH_QCOM) 行，插在其后，保持分组整洁
        lines = text.splitlines(keepends=True)
        insert_at = None
        for i, line in enumerate(lines):
            if line.startswith("dtb-$(CONFIG_ARCH_QCOM)"):
                insert_at = i + 1
                break
        if insert_at is None:
            raise SystemExit("[错误] Makefile 中未找到 dtb-$(CONFIG_ARCH_QCOM) 块")
        lines.insert(insert_at, MAKEFILE_LINE + "\n")
        mk.write_text("".join(lines), encoding="utf-8")
        print(f"[OK] Makefile 已追加 h130 条目: {mk}")

    # 3. 复制 config 片段
    src_cfg = overlay / "kernel" / "configs" / CFG_NAME
    if not src_cfg.is_file():
        raise SystemExit(f"[错误] 找不到 config: {src_cfg}")
    shutil.copy2(src_cfg, cfg_dst_dir / CFG_NAME)
    print(f"[OK] config -> {cfg_dst_dir / CFG_NAME}")

    # 4. 复制 Sharp panel 驱动并接入 Kbuild
    panel_dst_dir = kernel / "drivers" / "gpu" / "drm" / "panel"
    panel_src_dir = overlay / "kernel" / "drivers" / "gpu" / "drm" / "panel"
    src_driver = panel_src_dir / PANEL_DRIVER_NAME
    src_kconfig = panel_src_dir / PANEL_KCONFIG_NAME
    if not src_driver.is_file() or not src_kconfig.is_file():
        raise SystemExit(f"[错误] Sharp panel 驱动文件不完整: {panel_src_dir}")

    shutil.copy2(src_driver, panel_dst_dir / PANEL_DRIVER_NAME)
    print(f"[OK] panel driver -> {panel_dst_dir / PANEL_DRIVER_NAME}")

    kconfig_text = src_kconfig.read_text(encoding="utf-8")
    insert_before_once(
        panel_dst_dir / "Kconfig",
        PANEL_KCONFIG_ANCHOR,
        kconfig_text,
        "Sharp H130 Kconfig",
    )
    insert_before_once(
        panel_dst_dir / "Makefile",
        PANEL_MAKEFILE_ANCHOR,
        PANEL_MAKEFILE_LINE,
        "Sharp H130 Makefile",
    )

    print("\n全部就绪。下一步:")
    print("  make O=out ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- defconfig sm7150.config sm7150-h130.config")
    print("  make O=out ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- -j$(nproc) Image.gz dtbs")


if __name__ == "__main__":
    main()
