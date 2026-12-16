#!/usr/bin/env python3
"""扫描 boot.img 尾部内嵌的全部 DTB，按 msm-id/board-id 找出主板 DTB。"""
import struct, os

BASE = "/workspace/s6-mainline-6.13"
BOOT = f"{BASE}/reference/stock-android16-boot.img"
OUT = f"{BASE}/output/stock16-extract"
os.makedirs(OUT, exist_ok=True)

with open(BOOT, "rb") as f:
    data = f.read()

DTB_MAGIC = b"\xd0\x0d\xfe\xed"

def align(x,a=4): return (x+a-1)//a*a

def root_props(blob):
    totalsize = struct.unpack_from(">I", blob, 4)[0]
    off_dt_struct = struct.unpack_from(">I", blob, 8)[0]
    off_dt_strings = struct.unpack_from(">I", blob, 12)[0]
    p = off_dt_struct
    out = {}
    tag = struct.unpack_from(">I", blob, p)[0]; p+=4
    if tag != 1: return out, totalsize
    nlen = struct.unpack_from(">I", blob, p)[0]; p+=align(nlen)
    while p < totalsize:
        tag = struct.unpack_from(">I", blob, p)[0]; p+=4
        if tag == 2: break
        if tag == 3:
            lenv, nameoff = struct.unpack_from(">II", blob, p); p+=8
            val = blob[p:p+lenv]; p+=align(lenv)
            pend = blob.find(b"\0", off_dt_strings+nameoff)
            pname = blob[off_dt_strings+nameoff:pend].decode(errors="replace")
            out[pname] = val
        elif tag == 1:
            nlen = struct.unpack_from(">I", blob, p)[0]; p+=align(nlen)
        elif tag == 9:
            break
        else:
            break
    return out, totalsize

def decode_id(val):
    if not val: return None
    return [hex(x) for x in struct.unpack(">"+"I"*(len(val)//4), val[:len(val)//4*4])]

# 找所有 magic 起点
pos = 0
starts = []
while True:
    i = data.find(DTB_MAGIC, pos)
    if i < 0: break
    starts.append(i)
    pos = i + 4

seen = set()
for n, s in enumerate(starts):
    if s in seen: continue
    rp, tsize = root_props(data[s:])
    # 跳过明显是 FDT 内部误判的（totalsize 不合理）
    if tsize < 1000 or tsize > 2_000_000:
        continue
    model = rp.get("model", b"").rstrip(b"\0").decode(errors="replace")
    compat = rp.get("compatible", b"").rstrip(b"\0").decode(errors="replace").replace("\0", " | ")
    msm = decode_id(rp.get("qcom,msm-id"))
    board = decode_id(rp.get("qcom,board-id"))
    seen.add(s)
    mark = "  <<< 主板候选" if msm and "0x16e" in msm and board and "0x22" in board else ""
    print(f"[{n}] @{s:#x} size={tsize} model={model!r}")
    print(f"     compatible={compat}")
    print(f"     msm-id={msm} board-id={board}{mark}")
    blob = data[s:s+tsize]
    with open(f"{OUT}/boot-dtb-{n}.dtb", "wb") as f: f.write(blob)
