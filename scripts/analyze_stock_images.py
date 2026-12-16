#!/usr/bin/env python3
"""解析当前可开机的 stock boot.img / dtbo.img，找出真正在用的 DTB。"""
import struct, os, subprocess, sys

BASE = "/workspace/s6-mainline-6.13"
BOOT = f"{BASE}/reference/stock-android16-boot.img"
DTBO = f"{BASE}/reference/stock-android16-dtbo.img"
OUT = f"{BASE}/output/stock16-extract"
os.makedirs(OUT, exist_ok=True)

# ---------- 1. boot.img header (v0/v1/v2, little-endian) ----------
with open(BOOT, "rb") as f:
    hdr = f.read(4096)

magic = hdr[0:8]
kernel_size, kernel_addr = struct.unpack_from("<II", hdr, 8)
ramdisk_size, ramdisk_addr = struct.unpack_from("<II", hdr, 16)
second_size, second_addr = struct.unpack_from("<II", hdr, 24)
tags_addr, page_size = struct.unpack_from("<II", hdr, 32)
reserved0, reserved1 = struct.unpack_from("<II", hdr, 40)
name = hdr[48:64].rstrip(b"\0")
cmdline = hdr[64:576].rstrip(b"\0")

print("=== BOOT HEADER ===")
print(f"magic            = {magic}")
print(f"kernel_size      = {kernel_size} (0x{kernel_size:x})")
print(f"kernel_addr      = 0x{kernel_addr:08x}")
print(f"ramdisk_size     = {ramdisk_size} (0x{ramdisk_size:x})")
print(f"ramdisk_addr     = 0x{ramdisk_addr:08x}")
print(f"second_size      = {second_size}, second_addr=0x{second_addr:x}")
print(f"tags_addr        = 0x{tags_addr:x}")
print(f"page_size        = {page_size}")
print(f"reserved         = 0x{reserved0:x}, 0x{reserved1:x}")
print(f"name             = {name!r}")
print(f"cmdline          = {cmdline.decode(errors='replace')}")

def align(x, a):
    return (x + a - 1) // a * a

# header 占 1 页，之后 kernel，再 ramdisk，再 dtb
kernel_off = page_size
ramdisk_off = align(kernel_off + kernel_size, page_size)
dtb_off = align(ramdisk_off + ramdisk_size, page_size)
print(f"\nlayout: kernel@{kernel_off:#x} ramdisk@{ramdisk_off:#x} dtb?@{dtb_off:#x}")

with open(BOOT, "rb") as f:
    f.seek(kernel_off); kernel = f.read(kernel_size)
    f.seek(ramdisk_off); ramdisk = f.read(ramdisk_size)
    f.seek(dtb_off); tail = f.read(8 * 1024 * 1024)

with open(f"{OUT}/kernel", "wb") as f: f.write(kernel)
with open(f"{OUT}/ramdisk.gz", "wb") as f: f.write(ramdisk)

# 在 tail 中找 DTB magic (0xd00dfeed 大端)
DTB_MAGIC = b"\xd0\x0d\xfe\xed"
positions = []
start = 0
while True:
    i = tail.find(DTB_MAGIC, start)
    if i < 0: break
    positions.append(dtb_off + i)
    start = i + 4
print(f"DTB magic positions in boot tail: {[hex(p) for p in positions[:20]]}")

# kernel 里也可能内嵌 dtb
kpos = []
start = 0
while True:
    i = kernel.find(DTB_MAGIC, start)
    if i < 0: break
    kpos.append(kernel_off + i)
    start = i + 4
print(f"DTB magic positions in kernel: {[hex(p) for p in kpos[:20]]}")

# ---------- 2. dtbo.img (big-endian table) ----------
with open(DTBO, "rb") as f:
    dhead = f.read(4096)

dtbo_magic = struct.unpack_from(">I", dhead, 0)[0]
total_size, header_size, dt_entry_size, dt_count, dt_off, page_sz = struct.unpack_from(">6I", dhead, 4)
print("\n=== DTBO HEADER ===")
print(f"magic        = 0x{dtbo_magic:08x}")
print(f"total_size   = {total_size} (0x{total_size:x})")
print(f"header_size  = {header_size}")
print(f"dt_entry_size= {dt_entry_size}")
print(f"dt_count     = {dt_count}")
print(f"dt_off       = {dt_off}")
print(f"page_size    = {page_sz}")

def fdt_props(blob, want):
    """极简 FDT 属性提取，返回 {路径: {属性:值}}。"""
    if blob[:4] != DTB_MAGIC:
        return {}
    totalsize = struct.unpack_from(">I", blob, 4)[0]
    off_dt_struct = struct.unpack_from(">I", blob, 8)[0]
    off_dt_strings = struct.unpack_from(">I", blob, 12)[0]
    results = {}
    p = off_dt_struct
    path = []
    while p < totalsize:
        tag = struct.unpack_from(">I", blob, p)[0]; p += 4
        if tag == 0x1:  # BEGIN_NODE
            nlen = struct.unpack_from(">I", blob, p)[0]; p += 4
            name = blob[p:p+nlen].rstrip(b"\0").decode(errors="replace"); p += align(nlen,4)
            path.append(name if name else "/")
            p = align(p,4)
        elif tag == 0x2:  # END_NODE
            path.pop(); p = align(p,4)
        elif tag == 0x3:  # PROP: tag, len, nameoff, data(padded)
            lenv, nameoff = struct.unpack_from(">II", blob, p); p += 8
            val = blob[p:p+lenv]; p += align(lenv,4)
            pend = blob.find(b"\0", off_dt_strings + nameoff)
            pname = blob[off_dt_strings+nameoff:pend].decode(errors="replace")
            full = "/" + "/".join(x for x in path if x != "/")
            if pname in want:
                results.setdefault(full, {})[pname] = val
        elif tag == 0x4:  # NOP
            pass
        elif tag == 0x9:  # END
            break
        else:
            break
    return results

WANT = {"compatible", "model", "qcom,msm-id", "qcom,board-id", "qcom,pmic-id",
        "interrupt-parent", "interrupts", "qcom,pdc-ranges", "reg", "clock-frequency"}

def parse_dtb(blob, label):
    props = fdt_props(blob, WANT)
    line = [f"--- {label} ---"]
    for node, kv in props.items():
        if node == "/" or "timer" in node.lower() or "pdc" in node.lower() or "memory" in node.lower():
            parts = []
            for k, v in kv.items():
                if k in ("compatible", "model") or k.startswith("qcom,"):
                    try: s = v.rstrip(b"\0").decode()
                    except: s = v.hex()
                    parts.append(f"{k}={s!r}")
                elif k == "interrupts":
                    vals = struct.unpack(">" + "I"*(len(v)//4), v[:len(v)//4*4])
                    parts.append(f"interrupts={[hex(x) for x in vals]}")
                elif k == "qcom,pdc-ranges":
                    vals = struct.unpack(">" + "I"*(len(v)//4), v[:len(v)//4*4])
                    parts.append(f"qcom,pdc-ranges={[hex(x) for x in vals]}")
                else:
                    parts.append(f"{k}(len={len(v)})")
            if parts:
                line.append(f"  {node}: " + "; ".join(parts))
    return "\n".join(line)

print("\n=== DTBO ENTRIES ===")
with open(DTBO, "rb") as f:
    for idx in range(dt_count):
        eoff = dt_off + idx * dt_entry_size
        f.seek(eoff); ent = f.read(dt_entry_size)
        dt_size, dt_data_off = struct.unpack_from(">II", ent, 0)
        # 尝试 id 字段（不同版本布局不同，打印原始）
        raw = ent.hex()
        f.seek(dt_data_off); blob = f.read(dt_size)
        fn = f"{OUT}/dtbo_{idx}.dtb"
        with open(fn, "wb") as g: g.write(blob)
        print(f"\n[entry {idx}] size={dt_size} off={dt_data_off:#x} magic={blob[:4].hex()} raw={raw[:48]}")
        print(parse_dtb(blob, f"dtbo_{idx}"))

# ---------- 3. 对比已有 reference-working.dtb ----------
ref = f"{BASE}/reference/reference-working.dtb"
if os.path.exists(ref):
    with open(ref, "rb") as f: blob = f.read()
    print("\n" + parse_dtb(blob, "reference-working.dtb"))
