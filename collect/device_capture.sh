#!/system/bin/sh
# ============================================================
# 在步步高 S6 设备上运行（通过 adb shell 或本地终端）
# 采集主线移植所需硬件信息，输出到 /sdcard/s6-capture/
# 用法: sh device_capture.sh
# ============================================================
set -e
OUT=/sdcard/s6-capture
mkdir -p "$OUT"

echo "===== [1/8] 基本信息 ====="
{
  echo "model=$(getprop ro.product.model)"
  echo "device=$(getprop ro.product.device)"
  echo "board=$(getprop ro.product.board)"
  echo "brand=$(getprop ro.product.brand)"
  echo "android=$(getprop ro.build.version.release)"
  echo "sdk=$(getprop ro.build.version.sdk)"
  echo "kernel=$(uname -a)"
  echo "abi=$(getprop ro.product.cpu.abi)"
} > "$OUT/00-device.txt"
cat "$OUT/00-device.txt"

echo "===== [2/8] 内存布局 / iomem ====="
cat /proc/iomem > "$OUT/01-iomem.txt" 2>/dev/null || true
cat /proc/meminfo | head -5 > "$OUT/01-meminfo.txt" 2>/dev/null || true

echo "===== [3/8] 设备树（关键！）====="
# 下游设备树对主线移植最重要；尽量把整个 dt 目录拉出来
if [ -d /sys/firmware/devicetree/base ]; then
  # 逐个关键属性
  for f in compatible model qcom,msm-id qcom,board-id; do
    [ -f "/sys/firmware/devicetree/base/$f" ] && \
      echo "$f=$(tr -d '\0' < /sys/firmware/devicetree/base/$f)" >> "$OUT/02-dt-root.txt"
  done
  # 屏幕/显示相关节点
  find /sys/firmware/devicetree/base -type f 2>/dev/null | grep -iE 'dsi|panel|display|lcd|backlight|cont_splash|framebuffer|simple-frame' \
    > "$OUT/03-dt-display-paths.txt" || true
  # 触控相关
  find /sys/firmware/devicetree/base -type f 2>/dev/null | grep -iE 'touch|fts|focal|goodix|nt36|ilitek|synaptic' \
    > "$OUT/04-dt-touch-paths.txt" || true
fi

echo "===== [4/8] dmesg（抓取面板/触控/MSM 关键行）====="
dmesg > "$OUT/05-dmesg-full.txt" 2>/dev/null || true
dmesg 2>/dev/null | grep -iE 'dsi|panel|mipi|display|lcd|backlight|fts|focal|touch|goodix|nt36|wcn|ath|smb|charg|pm6150|pmi632|ramoops|pstore|cont_splash' \
  > "$OUT/06-dmesg-hw.txt" || true

echo "===== [5/8] 帧缓冲 / 屏幕 ====="
{
  echo "--- fb ---"
  ls -l /dev/graphics/ /dev/fb* 2>/dev/null
  echo "--- fb0 info ---"
  cat /sys/class/graphics/fb0/name 2>/dev/null
  cat /sys/class/graphics/fb0/virtual_size 2>/dev/null
  echo "--- drm ---"
  ls -l /sys/class/drm/ 2>/dev/null
} > "$OUT/07-framebuffer.txt" 2>&1 || true

echo "===== [6/8] 触控 / 输入设备 ====="
{
  echo "--- input devices ---"
  cat /proc/bus/input/devices 2>/dev/null
} > "$OUT/08-input.txt" 2>&1 || true

echo "===== [7/8] 分区表 ====="
{
  ls -l /dev/block/bootdevice/by-name/ 2>/dev/null
  echo "--- /proc/partitions ---"
  cat /proc/partitions 2>/dev/null
  echo "--- fstab ---"
  cat /vendor/etc/fstab.qcom 2>/dev/null || cat /fstab.qcom 2>/dev/null
} > "$OUT/09-partitions.txt" 2>&1 || true

echo "===== [8/8] 串口/console 与 wlan 固件 ====="
{
  getprop | grep -iE 'console|serial|wlan|wifi' 2>/dev/null
  echo "--- firmware ---"
  ls -l /vendor/firmware/ 2>/dev/null | grep -iE 'wcn|wlan|ath|bt' 
} > "$OUT/10-misc.txt" 2>&1 || true

echo ""
echo "===== 完成，文件在 $OUT ====="
ls -lh "$OUT"
echo ""
echo "下一步在电脑上执行:"
echo "  adb pull /sdcard/s6-capture ./s6-capture"
