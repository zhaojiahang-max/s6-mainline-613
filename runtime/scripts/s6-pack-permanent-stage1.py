from pathlib import Path
from datetime import datetime
import gzip
import hashlib
import json
import struct
import subprocess

root=Path('/home/hi/s6-gitee')
task=Path('/mnt/c/Users/hi/Documents/Codex/2026-12-19/new-chat')
out=task/'outputs/s6-bringup/android16-permanent'
base=task/'outputs/s6-bringup/allcores-fixed1.img'
base_data=base.read_bytes()
assert hashlib.sha256(base_data).hexdigest()=='e8c3a9f9f64aa37e187d19b5dd177e121c6bb9b5cc6f52da4c44c6850fd950fb'
kernel=out/'kernel-runtime/android-runtime1-Image.gz'
ramdisk=out/'ramdisk-stage1.cpio.gz'
assert 'ANDROID_RUNTIME_KERNEL_BUILD_OK' in (out/'kernel-runtime/build.log').read_text()
config=(out/'kernel-runtime/embedded.config').read_bytes()
assert config==(out/'kernel-runtime/android-runtime1.config').read_bytes()
for key in ['ANDROID_BINDERFS','FUSE_FS','IPV6','INPUT_UINPUT','FS_VERITY','DM_VERITY','DM_VERITY_FEC','ARCH_QCOM','DRM_MSM','TOUCHSCREEN_FTS','NTFS3_FS','EROFS_FS','ATH10K_SNOC','QCOM_Q6V5_ADSP']:
    assert f'CONFIG_{key}=y\n'.encode() in config,key
assert b'# CONFIG_LOGO is not set\n' in config
dtb=(out/'kernel-runtime/android-runtime1.dtb').read_bytes()
assert dtb in gzip.decompress(kernel.read_bytes())
cmdline=' '.join([
    'androidboot.boot_devices=soc/1d84000.ufshc',
    # Android 16's DeviceHandler uses the raw block device name when the
    # kernel does not provide PARTNAME.  The mainline UFS layout exposes the
    # Android partitions as sdaN, so make the by-name aliases deterministic
    # during first-stage coldboot instead of relying on the bootstrap links
    # that are removed when init rebuilds /dev.
    'androidboot.partition_map=sda6,super;sda11,metadata;sda14,userdata;sda3,misc',
    'androidboot.hardware=s6mainline',
    'androidboot.fstab_suffix=s6mainline',
    'androidboot.init_rc=/odm/etc/init/hw/init.s6mainline.rc',
    'androidboot.selinux=permissive',
    'enforcing=0',
    'console=tty0','consoleblank=300','loglevel=7','loop.max_part=64',
    'firmware_class.path=/odm/firmware',
]).encode()
assert len(cmdline)<512
header=bytearray(base_data[:4096])
header[64:576]=cmdline.ljust(512,b'\0')
header[608:1632]=b'\0'*1024
template=out/'stage1-header-template.bin'
template.write_bytes(header)
image=out/'android16-stage1.img'
subprocess.run(['python3',str(root/'s6-mainline-613/scripts/pack_bootimg.py'),'--kernel',str(kernel),'--ramdisk',str(ramdisk),'--dtb',str(root/'work/stock-bbk-s6.dtb'),'--base-boot',str(template),'--pad-to','67108864','--out',str(image)],check=True)
packed=image.read_bytes()
assert len(packed)==67108864
assert packed[64:576].split(b'\0',1)[0]==cmdline
assert struct.unpack_from('<I',packed,40)[0]==2
assert packed[4096:4096+kernel.stat().st_size]==kernel.read_bytes()
manifest={'created':datetime.now().astimezone().isoformat(),'kernel_version':(out/'kernel-runtime/utsversion.h').read_text().strip(),'boot_sha256':hashlib.sha256(packed).hexdigest(),'boot_bytes':len(packed),'kernel_sha256':hashlib.sha256(kernel.read_bytes()).hexdigest(),'ramdisk_sha256':hashlib.sha256(ramdisk.read_bytes()).hexdigest(),'dtb_sha256':hashlib.sha256(dtb).hexdigest(),'cmdline':cmdline.decode(),'deployed':False,'scope':'Persistent real Android init and storage startup; graphics integration pending','backup_required':'userdata manifest.complete and all 8 partition backup hashes','desktop_latest':'keep verified #182 until runtime verification succeeds'}
(out/'android16-stage1-manifest.json').write_text(json.dumps(manifest,indent=2)+'\n')
print(json.dumps(manifest,indent=2))
