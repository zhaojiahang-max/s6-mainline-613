#!/data/data/com.termux/files/usr/bin/bash
# ============================================================
# 步步高 S6 (P20H130 / SM7150) 主线移植 —— ROOT 专用硬件采集
# 输出目录: /sdcard/s6-capture/
#
# 运行方式（Termux 里，二选一）:
#   1) su                       # 进入 root shell
#      bash /sdcard/termux_root_capture.sh
#   2) su -c 'bash /sdcard/termux_root_capture.sh'
#
# 重点: 自动生成 00-SUMMARY.txt —— 一份精简摘要，
#       你只需把这一个文件发给我即可填设备树的所有 FIXME。
# ============================================================

set -u
OUT=/sdcard/s6-capture
mkdir -p "$OUT"

if [ "$(id -u)" != "0" ]; then
  echo "[X] 需要 root。请先执行 su，再运行本脚本。"
  echo "    推荐: su -c 'bash $0'"
  exit 1
fi
echo "[i] root 确认: $(id)"
echo "[i] 输出目录: $OUT"

DT=/proc/device-tree
[ -d "$DT" ] || DT=/sys/firmware/devicetree/base

# ---------- 1. 基本信息 ----------
echo "===== [1/9] 设备信息 ====="
{
  for p in ro.product.model ro.product.device ro.product.board ro.product.brand \
           ro.product.cpu.abi ro.build.version.release ro.build.version.sdk \
           ro.boot.serialno ro.boot.bootloader; do
    echo "$p=$(getprop "$p")"
  done
  echo "kernel=$(uname -a)"
} | tee "$OUT/00-device.txt"

# ---------- 2. 完整 dmesg ----------
echo "===== [2/9] 完整 dmesg ====="
dmesg > "$OUT/05-dmesg-full.txt" 2>/dev/null || true
sleep 1
if [ ! -s "$OUT/05-dmesg-full.txt" ]; then
  echo "  [!] dmesg 为空，尝试 /proc/kmsg ..."
  timeout 3 cat /proc/kmsg > "$OUT/05-dmesg-full.txt" 2>/dev/null || true
fi
grep -iE 'dsi|panel|mipi|display|lcd|backlight|fts|focal|touch|goodix|nt36|ilitek|wcn|ath|smb|charg|pm6150|pmi632|ramoops|pstore|cont_splash|reserved' \
  "$OUT/05-dmesg-full.txt" 2>/dev/null > "$OUT/06-dmesg-hw.txt" || true
echo "  dmesg 行数: $(wc -l < "$OUT/05-dmesg-full.txt" 2>/dev/null || echo 0)"

# ---------- 3. 内存布局 ----------
echo "===== [3/9] /proc/iomem ====="
cat /proc/iomem > "$OUT/01-iomem.txt" 2>/dev/null || true
cat /proc/meminfo | head -5 >> "$OUT/01-iomem.txt" 2>/dev/null || true

# ---------- 4. 设备树完整 dump（字符串 + hex）----------
echo "===== [4/9] 设备树完整 dump（这是最关键的成果）====="
if [ -d "$DT" ]; then
  (cd "$DT" && find . -type f 2>/dev/null | sort | while IFS= read -r f; do
     echo "=== $f ==="
     printf 'str: '; tr -d '\000' < "$f" 2>/dev/null; echo
     printf 'hex: '; od -An -tx1 -v "$f" 2>/dev/null | tr -d ' \n'; echo
   done) > "$OUT/02b-dt-full-dump.txt" 2>/dev/null || true
  echo "  dump 大小: $(ls -lh "$OUT/02b-dt-full-dump.txt" 2>/dev/null | awk '{print $5}')"
else
  echo "  [!] 设备树目录不存在: $DT"
fi

# ---------- 5. 分类路径清单 ----------
echo "===== [5/9] 屏/触控/PMIC 节点路径 ====="
{
  echo "--- display / panel / dsi ---"
  find "$DT" -type f 2>/dev/null | grep -iE 'dsi|panel|display|lcd|backlight|cont_splash|framebuffer' | head -150
  echo "--- touch / fts / focal / goodix ---"
  find "$DT" -type f 2>/dev/null | grep -iE 'touch|fts|focal|goodix|nt36|ilitek|synaptics' | head -150
  echo "--- pmic / regulator ---"
  find "$DT" -type f 2>/dev/null | grep -iE 'pm6150|pmi632|pmic|charger|battery|fuelgauge' | head -100
  echo "--- reserved-memory / ramoops ---"
  find "$DT" -type f 2>/dev/null | grep -iE 'reserved-memory|ramoops|pstore|memory' | head -100
} > "$OUT/03-dt-keypaths.txt" 2>&1

# ---------- 6. 输入设备 / 屏幕 sysfs ----------
echo "===== [6/9] 输入设备 + framebuffer ====="
cat /proc/bus/input/devices > "$OUT/08-input.txt" 2>/dev/null || true
{
  echo "--- fb nodes ---"; ls -l /dev/graphics/ /dev/fb* 2>/dev/null
  echo "--- fb0 ---"; cat /sys/class/graphics/fb0/name 2>/dev/null
  cat /sys/class/graphics/fb0/virtual_size 2>/dev/null
  cat /sys/class/graphics/fb0/stride 2>/dev/null
  echo "--- drm ---"; ls -R /sys/class/drm/ 2>/dev/null | head -80
} > "$OUT/07-framebuffer.txt" 2>&1

# ---------- 7. 分区 / 固件 / 内核配置 ----------
echo "===== [7/9] 分区 / 固件 / 内核配置 ====="
{
  echo "--- by-name ---"; ls -l /dev/block/bootdevice/by-name/ 2>/dev/null
  echo "--- /proc/partitions ---"; cat /proc/partitions 2>/dev/null
  echo "--- fstab ---"; cat /vendor/etc/fstab.qcom 2>/dev/null || cat /fstab.qcom 2>/dev/null
} > "$OUT/09-partitions.txt" 2>&1
ls -l /vendor/firmware/ 2>/dev/null | grep -iE 'wcn|wlan|ath|bt' > "$OUT/10-firmware.txt" || true
if [ -f /proc/config.gz ]; then
  gzip -dc /proc/config.gz > "$OUT/11-kernel-config.txt" 2>/dev/null || true
elif [ -f /boot/config-"$(uname -r)" ]; then
  cp /boot/config-"$(uname -r)" "$OUT/11-kernel-config.txt" 2>/dev/null || true
fi

# ---------- 8. 自动摘要（只发这一个文件给我即可）----------
echo "===== [8/9] 生成精简摘要 00-SUMMARY.txt ====="
{
echo "############################################"
echo "# 步步高 S6 硬件采集摘要（Root）"
echo "# 时间: $(date)"
echo "############################################"
echo
echo "===== A. 设备根 ====="
echo "model        = $(tr -d '\000' < "$DT/model" 2>/dev/null)"
echo "compatible   = $(tr -d '\000' < "$DT/compatible" 2>/dev/null)"
echo "qcom,msm-id  hex: $(od -An -tx4 -v "$DT/qcom,msm-id" 2>/dev/null | tr -d ' \n')"
echo "qcom,board-id hex: $(od -An -tx4 -v "$DT/qcom,board-id" 2>/dev/null | tr -d ' \n')"
echo
echo "===== B. 屏幕面板（填 panel 驱动 / 时序）====="
echo "-- 含 panel/dsi/lcd 的节点及其属性 --"
find "$DT" -type f 2>/dev/null | grep -iE 'panel|dsi|lcd|display' | while read f; do
  echo "[$f] str=$(tr -d '\000' < "$f" 2>/dev/null | head -c 200)"
done | head -80
echo "-- dmesg 中的屏/触控 IC 型号 --"
grep -iE 'panel|dsi|mipi|lcd|boe|sharp|ili|nt355|nt365|fts|focal|goodix|touch ic|display' \
  "$OUT/05-dmesg-full.txt" 2>/dev/null | head -60
echo
echo "===== C. 触控 ====="
grep -iE 'fts|focal|touch|goodix|nt36|ilitek' "$OUT/06-dmesg-hw.txt" 2>/dev/null | head -40
echo "-- input 设备名 --"
grep -E '^N:|Name=' "$OUT/08-input.txt" 2>/dev/null | head -20
echo
echo "===== D. 内存 / ramoops / framebuffer 物理地址（填 reserved-memory）====="
echo "-- iomem 中 display/framebuffer/ramoops/pstore 相关行 --"
grep -iE 'framebuffer|cont_splash|display|ramoops|pstore|mdss|gpu|splash' "$OUT/01-iomem.txt" 2>/dev/null | head -60
echo "-- iomem 全文前 40 行 --"
head -40 "$OUT/01-iomem.txt" 2>/dev/null
echo "-- dmesg 中 ramoops/pstore 地址 --"
grep -iE 'ramoops|pstore|reserved memory|cont_splash|fb mem|framebuffer.*0x' \
  "$OUT/05-dmesg-full.txt" 2>/dev/null | head -40
echo
echo "===== E. PMIC / 充电 / 电池 ====="
grep -iE 'pm6150|pmi632|smb5|charg|battery|fuelgauge|qcom,pmic' \
  "$OUT/06-dmesg-hw.txt" 2>/dev/null | head -40
echo
echo "===== F. 内核版本 / 配置 ====="
echo "$(uname -a)"
grep -E '^CONFIG_(ARCH_QCOM|ARCH_SM7150|MSM|OF|BUILDTYPE|LOCALVERSION|MODVERSIONS)=' \
  "$OUT/11-kernel-config.txt" 2>/dev/null | head -20
echo
echo "===== G. 分区表（确认 boot/dtbo 位置）====="
cat "$OUT/09-partitions.txt" 2>/dev/null | head -60
echo
echo "===== H. 固件（WiFi/BT）====="
cat "$OUT/10-firmware.txt" 2>/dev/null | head -30
echo
echo "########## 摘要结束。完整数据在同目录其他 txt 文件 ##########"
} > "$OUT/00-SUMMARY.txt" 2>&1

echo "===== [9/9] 完成 ====="
ls -lh "$OUT"
echo
echo "★ 下一步: 把 $OUT/00-SUMMARY.txt 发给我（其他文件先不用）。"
echo "  如果摘要里 B/C/D 段信息不全，再把 02b-dt-full-dump.txt 或 06-dmesg-hw.txt 发我。"
echo
echo "传回电脑（可选）:"
echo "  cd /sdcard && tar -czf s6-capture.tar.gz s6-capture"
echo "  然后 adb pull /sdcard/s6-capture.tar.gz 或用文件管理器拷贝"
