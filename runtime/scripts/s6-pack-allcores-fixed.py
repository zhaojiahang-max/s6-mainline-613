from pathlib import Path
from datetime import datetime
import gzip
import hashlib
import json
import re
import struct
import subprocess

root = Path('/home/hi/s6-gitee')
task = Path('/mnt/c/Users/hi/Documents/Codex/2026-12-19/new-chat')
out = task/'outputs/s6-bringup'
base = out/'clock-orphan1.img'
base_data = base.read_bytes()
assert hashlib.sha256(base_data).hexdigest() == 'bc153617be28c6a63947755656814af10108c85369093f99330f9f4cdb57c111'
assert len(base_data) == 67108864 and base_data[:8] == b'ANDROID!'
assert struct.unpack_from('<I', base_data, 40)[0] == 2
page = struct.unpack_from('<I', base_data, 36)[0]
assert page == 4096
align = lambda n: (n+page-1)//page*page
old_kernel_size = struct.unpack_from('<I', base_data, 8)[0]
ramdisk_size = struct.unpack_from('<I', base_data, 16)[0]
old_ramdisk_offset = align(page+old_kernel_size)
ramdisk = base_data[old_ramdisk_offset:old_ramdisk_offset+ramdisk_size]
assert gzip.decompress(ramdisk).startswith(b'070701')
stock = (root/'work/stock-bbk-s6.dtb').read_bytes()
old_dtb_offset = align(old_ramdisk_offset+ramdisk_size)
assert base_data[old_dtb_offset:old_dtb_offset+len(stock)] == stock
saved_ramdisk = out/'allcores-fixed1-177-ramdisk.cpio.gz'
saved_ramdisk.write_bytes(ramdisk)
kernel_path = root/'linux-6.13/out/arch/arm64/boot/Image.gz'
kernel = kernel_path.read_bytes()
raw = gzip.decompress(kernel)
assert raw[56:60] == b'ARM\x64'
dtb = (root/'linux-6.13/out/arch/arm64/boot/dts/qcom/sm7150-eebbk-h130.dtb').read_bytes()
assert dtb in raw, 'Embedded S6 DTB differs from freshly built DTB'
config = subprocess.check_output(['bash', str(root/'linux-6.13/scripts/extract-ikconfig'), str(kernel_path)])
assert config == (root/'linux-6.13/out/.config').read_bytes()
image = out/'allcores-fixed1.img'
subprocess.run(['python3', str(root/'s6-mainline-613/scripts/pack_bootimg.py'),
                '--kernel', str(kernel_path), '--ramdisk', str(saved_ramdisk),
                '--dtb', str(root/'work/stock-bbk-s6.dtb'), '--base-boot', str(base),
                '--pad-to', '67108864', '--out', str(image)], check=True)
packed = image.read_bytes()
assert packed[:8] == b'ANDROID!' and len(packed) == 67108864
assert packed[64:1632] == base_data[64:1632]
new_ramdisk_offset = align(page+len(kernel))
assert packed[page:page+len(kernel)] == kernel
assert packed[new_ramdisk_offset:new_ramdisk_offset+ramdisk_size] == ramdisk
assert packed[align(new_ramdisk_offset+ramdisk_size):][:len(stock)] == stock
release = (root/'linux-6.13/out/include/generated/utsrelease.h').read_text().strip()
version = (root/'linux-6.13/out/include/generated/utsversion.h').read_text().strip()
report = dict(created=datetime.now().astimezone().isoformat(), release=release, version=version,
              jobs=12, boot_sha256=hashlib.sha256(packed).hexdigest(),
              kernel_sha256=hashlib.sha256(kernel).hexdigest(), dtb_sha256=hashlib.sha256(dtb).hexdigest(),
              config_sha256=hashlib.sha256(config).hexdigest(),
              base_boot_sha256=hashlib.sha256(base_data).hexdigest(),
              ramdisk_sha256=hashlib.sha256(ramdisk).hexdigest(),
              unchanged='verified #177 ramdisk, boot command line and ABL DTB',
              android_desktop='not implemented by this boot image',
              required_config='ARM64 QCOM MSM_DRM UFS PINCTRL ADSP EROFS NTFS3 DMABUF_HEAPS BINDER; LOGO disabled')
(out/'allcores-fixed1-manifest.json').write_text(json.dumps(report, indent=2)+'\n')
(out/'allcores-fixed1-Image.gz').write_bytes(kernel)
(out/'allcores-fixed1.dtb').write_bytes(dtb)
print(json.dumps(report, indent=2))
