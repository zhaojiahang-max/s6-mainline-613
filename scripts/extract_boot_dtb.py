#!/usr/bin/env python3
"""提取 boot.img 中的主 DTB，读出其 msm-id/board-id，并用 dtc 反编译关键节点。"""
import struct, os, subprocess

BASE = "/workspace/s6-mainline-6.13"
BOOT = f"{BASE}/reference/stock-android16-boot.img"
OUT = f"{BASE}/output/stock16-extract"
os.makedirs(OUT, exist_ok=True)

with open(BOOT, "rb") as f:
    data = f.read()

DTB_MAGIC = b"\xd0\x0d\xfe\xed"
# 主 DTB 从 0x1238000 开始
pos = data.find(DTB_MAGIC, 0x1237000)
print(f"first DTB @ {pos:#x}")
totalsize = struct.unpack_from(">I", data, pos + 4)[0]
print(f"totalsize = {totalsize} (0x{totalsize:x})")
main_dtb = data[pos:pos+totalsize]
main_path = f"{OUT}/boot-main.dtb"
with open(main_path, "wb") as f: f.write(main_dtb)
print(f"saved {main_path} ({len(main_dtb)} bytes)")

# dtc 反编译
dts_path = f"{OUT}/boot-main.dts"
with open(dts_path, "w") as f:
    subprocess.run(["dtc", "-I", "dtb", "-O", "dts", "-q", main_path], stdout=f, stderr=subprocess.PIPE)
print(f"decompiled -> {dts_path}")

# 提取根属性
def root_props(blob):
    off_dt_struct = struct.unpack_from(">I", blob, 8)[0]
    off_dt_strings = struct.unpack_from(">I", blob, 12)[0]
    p = off_dt_struct
    out = {}
    # 第一个节点即根
    tag = struct.unpack_from(">I", blob, p)[0]; p+=4
    assert tag == 1
    nlen = struct.unpack_from(">I", blob, p)[0]; p+=4+nlen
    p = (p+3)//4*4
    while True:
        tag = struct.unpack_from(">I", blob, p)[0]; p+=4
        if tag == 2: break
        if tag == 3:
            lenv, nameoff = struct.unpack_from(">II", blob, p); p+=8
            val = blob[p:p+lenv]; p=(p+lenv+3)//4*4
            pend = blob.find(b"\0", off_dt_strings+nameoff)
            pname = blob[off_dt_strings+nameoff:pend].decode(errors="replace")
            out[pname] = val
        else:
            break
    return out

rp = root_props(main_dtb)
for k in ("model","compatible","qcom,msm-id","qcom,board-id","qcom,pmic-id"):
    if k in rp:
        v = rp[k]
        if k in ("model","compatible"):
            print(f"  {k} = {v.rstrip(bytes([0])).decode(errors='replace')!r}")
        else:
            vals = struct.unpack(">"+"I"*(len(v)//4), v[:len(v)//4*4])
            print(f"  {k} = {[hex(x) for x in vals]}  (dec: {list(vals)})")
