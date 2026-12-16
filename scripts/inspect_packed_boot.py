#!/usr/bin/env python3
import struct
BASE="/workspace/s6-mainline-6.13"
def root_and_nodes(blob, label):
    if blob[:4]!=b"\xd0\x0d\xfe\xed": return
    total=struct.unpack_from(">I",blob,4)[0]
    so=struct.unpack_from(">I",blob,8)[0]; sto=struct.unpack_from(">I",blob,12)[0]
    p=so; depth=0; path=[]; found={}
    while p<total:
        tag=struct.unpack_from(">I",blob,p)[0]; p+=4
        if tag==1:
            nl=struct.unpack_from(">I",blob,p)[0]; p+=4
            name=blob[p:p+nl].rstrip(b"\0").decode(errors="replace"); p=(p+nl+3)//4*4
            path.append(name)
            if any(k in name for k in ("timer","pdc","b220000")):
                found["/".join(path)]=[]
        elif tag==2:
            if path: path.pop()
        elif tag==3:
            ln,no=struct.unpack_from(">II",blob,p); p+=8
            val=blob[p:p+ln]; p=(p+ln+3)//4*4
            e=blob.find(b"\0",sto+no); pn=blob[sto+no:e].decode(errors="replace")
            for k in list(found):
                if path and k.endswith("/".join(path)) or (path and "/".join(path) in k):
                    if pn in ("compatible","interrupts","qcom,pdc-ranges","reg","#interrupt-cells","clock-frequency","interrupt-parent"):
                        if pn in ("compatible",):
                            found[k].append(f"{pn}={val.rstrip(bytes([0])).decode(errors='replace')!r}")
                        else:
                            vs=[hex(x) for x in struct.unpack(">"+"I"*(len(val)//4),val[:len(val)//4*4])]
                            found[k].append(f"{pn}={vs}")
    print(f"=== {label} (size={total}) ===")
    for k,v in found.items():
        if v: print(f"  {k}: "+"; ".join(v))

for path,label in [
    (f"{BASE}/output/boot-pdcfull-full.img","boot-pdcfull-full.img DTB区"),
    (f"{BASE}/output/ref-idp-pdcfull.dtb","ref-idp-pdcfull.dtb (补丁源)"),
]:
    data=open(path,"rb").read()
    # 找所有 DTB magic
    pos=0; magics=[]
    while True:
        i=data.find(b"\xd0\x0d\xfe\xed",pos)
        if i<0: break
        magics.append(i); pos=i+4
    print(f"\n##### {label}: 共 {len(magics)} 个 DTB magic @ {[hex(x) for x in magics[:12]]}")
    if magics:
        root_and_nodes(data[magics[0]:], label+" 第1个")
