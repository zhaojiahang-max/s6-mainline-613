#!/data/data/com.termux/files/usr/bin/bash
# ============================================================
# 在 Termux 中运行（步步高 S6），采集主线移植所需硬件信息
# 输出到 /sdcard/s6-capture/
#
# 用法（在 Termux 里）:
#   bash termux_capture.sh
#
# 说明:
#   - 无 root: 抓 00/05/07/08/10 等基础项，其余会提示需要 root
#   - 有 root: 先 su，再运行，可抓到设备树/iomem/分区表等全部
# ============================================================

OUT=/sdcard/s6-capture
mkdir -p "$OUT"
echo "输出目录: $OUT"

# 检测 root
if command -v su >/dev/null 2>&1 && su -c 'id' 2>/dev/null | grep -q 'uid=0'; then
  ROOT=1
  echo "[i] 检测到 root，将抓取全部信息"
else
  ROOT=0
  echo "[!] 无 root。将抓取能抓的部分；设备树/iomem/分区表需 root 才能抓。"
  echo "    如需完整采集，请在已 root 环境运行，或用电脑端 extract_dtb.sh 离线提取。"
fi

echo ""
echo "===== [1/8] 基本信息 ====="
{
  for p in \
    ro.product.model ro.product.device ro.product.board ro.product.brand \
    ro.product.cpu.abi ro.build.version.release ro.build.version.sdk \
    ro.boot.serialno ro.boot.bootloader; do
    echo "$p=$(getprop $p)"
  done
  echo "kernel=$(uname -a)"
} | tee "$OUT/00-device.txt"

echo "===== [2/8] dmesg ====="
if dmesg > "$OUT/05-dmesg-full.txt" 2>/dev/null && [ -s "$OUT/05-dmesg-full.txt" ]; then
  echo "  dmesg 完整抓到"
else
  echo "  [!] dmesg 受限（Android 11 默认禁止非 root 读取），尝试 /proc/kmsg 失败则跳过"
fi
# 不管完整与否，尽力抓硬件相关行（部分机型 dmesg 可读）
grep -iE 'dsi|panel|mipi|display|lcd|backlight|fts|focal|touch|goodix|nt36|wcn|ath|smb|charg|pm6150|pmi632|ramoops|pstore|cont_splash' \
  "$OUT/05-dmesg-full.txt" 2>/dev/null > "$OUT/06-dmesg-hw.txt" || true

echo "===== [3/8] 输入设备 ====="
cat /proc/bus/input/devices > "$OUT/08-input.txt" 2>/dev/null || true

echo "===== [4/8] 屏幕信息 ====="
{
  echo "--- framebuffer nodes ---"
  ls -l /dev/graphics/ /dev/fb* 2>/dev/null
  echo "--- fb0 sysfs ---"
  cat /sys/class/graphics/fb0/name 2>/dev/null
  cat /sys/class/graphics/fb0/virtual_size 2>/dev/null
  echo "--- drm ---"
  ls -l /sys/class/drm/ 2>/dev/null
} > "$OUT/07-framebuffer.txt" 2>&1

if [ "$ROOT" -eq 1 ]; then
  echo "===== [5/8] 内存布局 / iomem（root）====="
  cat /proc/iomem > "$OUT/01-iomem.txt" 2>/dev/null || true

  echo "===== [6/8] 设备树（root）====="
  DT=/sys/firmware/devicetree/base
  if [ -d "$DT" ]; then
    for f in compatible model qcom,msm-id qcom,board-id; do
      [ -f "$DT/$f" ] && echo "$f=$(tr -d '\0' < $DT/$f)" >> "$OUT/02-dt-root.txt"
    done
    find "$DT" -type f 2>/dev/null | grep -iE 'dsi|panel|display|lcd|backlight|cont_splash|framebuffer' > "$OUT/03-dt-display-paths.txt" || true
    find "$DT" -type f 2>/dev/null | grep -iE 'touch|fts|focal|goodix|nt36|ilitek' > "$OUT/04-dt-touch-paths.txt" || true
    # 直接打包整个设备树属性内容（对主线移植极有用）
    (cd "$DT" && find . -type f 2>/dev/null | while read f; do
       echo "=== $f ==="; tr -d '\0' < "$f" 2>/dev/null; echo; done) > "$OUT/02b-dt-full-dump.txt" || true
  fi

  echo "===== [7/8] 分区表 / fstab（root）====="
  {
    ls -l /dev/block/bootdevice/by-name/ 2>/dev/null
    echo "--- partitions ---"
    cat /proc/partitions 2>/dev/null
    echo "--- fstab ---"
    cat /vendor/etc/fstab.qcom 2>/dev/null || cat /fstab.qcom 2>/dev/null
  } > "$OUT/09-partitions.txt" 2>&1

  echo "===== [8/8] 固件列表（root）====="
  ls -l /vendor/firmware/ 2>/dev/null | grep -iE 'wcn|wlan|ath|bt' > "$OUT/10-firmware.txt" || true
else
  echo ""
  echo "[!] 以下项目因无 root 未采集: 01-iomem, 02/03/04-设备树, 02b-dt-full-dump, 09-分区表, 10-固件"
  echo "    替代方案: 在电脑上用 collect/extract_dtb.sh 从 boot.img 离线提取原厂 DTB。"
fi

echo ""
echo "===== 完成。文件列表 ====="
ls -lh "$OUT"
echo ""
echo "传回电脑:"
echo "  cd /sdcard/s6-capture && tar -czf /sdcard/s6-capture.tar.gz ."
echo "  然后 adb pull /sdcard/s6-capture.tar.gz   （或直接用文件管理器拷贝）"
