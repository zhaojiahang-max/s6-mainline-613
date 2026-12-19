# S6 (EEBBK P20H130) Linux 6.13.7 mainline — STATUS (2026-12-21)

Current image: **final = e1314232df3acd707ebf3f9647930bf1d10c27780b60a6719d6d481d7a5f2520**
(work/boot-s6-builtin-ufs-final.img → /mnt/d/workspaces/s6-backup/test-s6-builtin-ufs-final.img)
Build: bash s6-mainline-613/scripts/build-s6-613.sh <name> ; check: check-build-standard.sh
Full history: README.md (append-only, last = newest). Delivery docs: docs/.

## Working (verified)
- Boot: builtin DTB (arch/arm64/kernel/s6_builtin.dtb + setup.c s6_override_fdt) to pass ABL; 64MB boot img (stock header v2 + stock DTB).
- Serial: USB ACM COM4 (init /init debug shell: work/s6dbg_init.c, commands d k p s w z t m n b q r x V C P Q T E J K L U W X Y Z ...).
- UFS/SD: /dev/sda..sdf; misc = sda3 → init r writes BCB → auto TWRP (flash loop r→adb→dd→reboot).
- NTFS3 (backported from 6.16).
- Touch: FocalTech FTS (downstream driver port, i2c7 0x38, 10 fingers).
- Backlight: pwm ch4.
- ADSP remoteproc up; q6asm/q6afe/q6adm/q6routing; sound card #0 EEBBK S6 (sm8250-sndcard + wcd937x + swr1/swr2).
- GPU: a630 firmware + runtime resume; ath10k_snoc probes.
- Display DPU/DSI driver runs (vsync ok, underrun 0, LM CRC follows fb); screen is still light-grey, no picture.
- 6.13.7-h130-mainline, 8 cores; config: arch/arm64/configs/sm7150-h130_defconfig (8656-line snapshot).

## Open

### 1) Display: uniform bright grey, no picture
- DSI_CTRL=0x1f3 (video mode enabled, 4 lanes, clk on); panel DCS read power mode=0x9c (normal); vsync 4761, underrun 0; CRC follows fb.
- Tried (all no effect): single DSI, lane swap (1230), refgen, ACTLR/iommu, idle_pc, bw, split cfg, single-CTL active-ctl backport (underrun→0), CTL_INTF_MASTER, QoS mask 619, lane0123, underflow_clr green (screen didn't change → not the underflow colour), HS_TIMER_CTRL=0x3fd08, RDBK_DATA_CTRL=0x40000, DSI TPG checkerboard (still grey!), continuous clock, non-burst video.
- Effective change: dispcc pclk0/pclk1 CLK_OPS_PARENT_ENABLE (upstream sm7150 dispcc fix) → screen became brighter (first visible change).
- DSI regs vs Android working state still differ: LANE_SWAP_CTRL (tried), DLN0_PHY_ERR=0x88888, TIMEOUT_STATUS=1, ERR_INT_MASK0, RDBK_DATA_CTRL.
- PHY timing ≈ Android panel-phy-timings decoded; PLL vco 1471MHz.
- dmesg has early probe DSI PLL lock failed (probe-time), then bound ok.
- Window: DSI LP commands OK (DCS read) but HS video/TPG doesn't get through.

### 2) Audio: sound card #0 EEBBK S6 exists (good boot)
- wcd937x HPHL/HPHR/AUX/EAR paths DAPM all ON, hw advances, but user hears no sound (built-in speaker not on wcd937x).
- source dts (eebbk-qcom/sdmmagpiep-idp-overlay-h130) says built-in speaker is WSA (wsa-max-devs=2, wsa881x x4).
- Added: wsa-macro@62f00000, swr0@62f10000 (irq GIC_SPI 295!), wsa881x speaker@0,3/@0,4 (sdw10217211000), wsa-dai-link, audio-routing SpkrLeft/Right IN←WSA_SPK1/2 OUT, CONFIG_SND_SOC_WSA881X=y.
- swr0 registers, wsa881x enumerates as sdw:1:0:0217:2110:00:3/4; but register reads -5 (CMD_ERROR 0x80), SLV_STATUS=0, no NEW_SLAVE_ATTACHED → slave doesn't attach.
- Checked: pinctrl gpio49/50 = wsa_clk/wsa_data ok; gpio51/52 = powerdown (ACTIVE_LOW, high at probe) ok; clocks WSA_CORE or TX_CORE both tried; fixed swr0 irq to 295 (sdmmagpie overlay); ENUMERATOR_CFG=1; MASTER_ID=1.
- Tried: delayed re-init (5s) → link not connected; unbind/rebind → fail.

### 3) Intermittent boot race: no sound card
- ~half of boots: no /proc/asound/cards; dmesg 'AFE failed to vote (3)' (hw_block_id 3 = LPASS_CORE_HW_MACRO_BLOCK / LPASS_HW_MACRO_VOTE, the lpi pinctrl 'core' clk) times out repeatedly; va_macro probe -110 → deferred.
- Added: lpi-pinctrl + va_macro ETIMEDOUT → EPROBE_DEFER (clean2+); still gives up after ~20.5s.
- Retried by bind at 72s → still fails (state permanent); reboot may recover.
- Re-adding drm.debug=0x2 didn't help (test1) → not boot speed.
- good boot timeline ~230ms later than bad (adsp up 1.23s vs 1.00s).
- Unresolved.

### 4) Misc
- WiFi: ath10k_snoc probe ok, no wlan0 → WLFW (MPSS) firmware missing.
- BT / battery-charging / hall / camera: not done.

## Recent images (s6-backup)
final e1314232 (current), d0e1c5ae, clean3 7d87bbd9, clean2 fad6049e, clean1 4fbf5c34, lpi64 0ea3b113, lpi65 a48f5cdc, lpi66 0efebbad, lpi67 03911a0e, lpi68 d13e8eaa, nb1 c7832261, test1 01bd3892 ...
Rollback: dd any old img to /dev/block/by-name/boot (docs/DEPLOYMENT.md).

## Debug facts
- serial commands: docs/OPERATIONS.md / work/s6dbg_init.c.
- tools: D:\workspaces\s6-com-send.ps1 (COM4), adb.exe, s6-com-full.ps1.
- init r → TWRP usually; if stuck: user long-press power ~10s.
- if flashed sha mismatch (interrupted) → re-dd.

## Since this was written (rounds 182-189)
- final f0578752 → lane rev1 test (data-lanes 3210, no change) → rebuilt 88b377b2 → LK-dump lk1 34539a1b → final e1314232 (current).
- Additional tried: data-lanes <3 2 1 0> (no change); capture bootloader DSI PHY state at probe: pre-init regs are reset defaults → LK already reset the PHY before handoff (no working reference).
- Confirmed: dsi0/dsi1 DSI_CTRL both 0x1f3; dsi0 LANE_STATUS == Android (0x1f00), dsi1 ours 0x1f10 vs Android 0x1f1f (Android's dsi1 lanes all stopstate); no other reg difference between dsi0/dsi1 except LANE_STATUS.
- supply-entries 0x4c6 = dsi_panel_pwr_supply_no_labibb (vddio only) → our panel power setup correct.
- Android sharp panel timing == our mode (800x2176 per link, htotal 827, vtotal 2471); on-command order matches.
- U-Boot: device has no uboot partition (ABL/XBL only); mainline U-Boot sm7150 bringup (Aug 2025) has no display/DSI driver.
- Bootloader simple-framebuffer node exists (0x9c000000) but simplefb probe fails -12.

### 2026-12-21 10:4x 用户给的 U-Boot (D:\workspaces\6.13\s6_uboot.img, 622592 bytes) 试了:
- 是 Android bootimg (kernel=0x8000, 无 ramdisk) 包着 gzip 的 'Linux kernel ARM64 boot executable Image' = **U-Boot Tauchgang 2026.01-rc3-gf8c04469e828** (strings里有 eebbk,h130、qcom,sm7150 的 DT 字串).
- 刷到 boot → 起来后 COM4 消失 (USB ACM 没了) → 设备进 fastboot: `fastboot devices` -> acef70da fastboot.
- getvar all: product sm6150, variant 'SM7 UFS', kernel:uefi, unlocked:yes, max-download-size 805306368.
- `fastboot boot final.img` → FAILED (remote: unknown command); `fastboot flash boot ...` → unknown command; oem ... → unknown command. (U-Boot fastboot 只支持 getvar/reboot 之类.)
- `fastboot reboot recovery` 可以 (OKAY, 'Rebooting into recovery') → 回 TWRP → dd final (93d6451f) 回 boot → Linux COM4 OK.
- U-Boot 串: 只有 simplefb/simple-panel/samsung exynos dsi, **没有 Qualcomm MDSS/DSI 驱动** → 不能拿它点屏/对照.
- 设备 final 93d6451f (readback 已回滚, kernel #132).


## 2026-12-21 晚: LineageOS 23.2 / U-Boot / pmOS 阶段 (rounds 188-204)
- **设备现在跑的是 LineageOS 23.2** (GSI `23.2-20260524-VANILLA-EXT4-GSI`, Android 16, 内核 4.14.357-perf+ by ayin@Github-Action, KSU)。mainline 镜像在 s6-backup/test-s6-builtin-ufs-final.img = **aaab1ca6** (cmd1 revert 后的 final).
- LOS 里 adb root 可看: /sys/kernel/debug/dsi_dual_sharp_wqhd_video_display/{dsi-ctrl-0,dsi-ctrl-1}/reg_dump+state_info; state_info: BYTE_CLK=91958265, PIXEL_CLK=122611020 (我们 mainline: 91958250/122611000 ✓); /proc/config.gz 已抓 (D:\workspaces\los_config.gz).
- 试着用 kernel module (losreg.ko) 读 LOS 的 DSI PHY 寄存器: 修了 vermagic/PLT/ftrace/struct-module 布局等; insmod 成功 (lsmod 有), 但 **module init 从未被调用** (module param los_p 证明为 0). 修改过 android-4.14/include/linux/module.h (加 using_gplonly_symbols / BPF_EVENTS fields / __los_pad) 和 .config (禁 LOCKDEP, DEBUG_SPINLOCK... 等)。**注意**: .config/module.h 已被改过, 与 mainline 6.13 的构建无关 (6.13 用 linux-6.13 树, 不受影响).
- **U-Boot**: D:\workspaces\6.13\s6_uboot.img = sm7150-mainline/u-boot `tauchgang` HEAD f8c04469e828 (就是 pmOS 通用的那个 U-Boot fork). 刷到 boot 后可起, 无 USB ACM (COM4 消失), 进 **fastboot** (getvar/reboot/reboot recovery 可用; flash/boot/oem = unknown command). `fastboot reboot recovery` → TWRP → dd 回 final. U-Boot 里没有 Qualcomm MDSS/DSI 驱动 (只有 simplefb).
- **pmOS 通用 sm7150**: pmaports MR !6286 "Add a generic qcom-sm7150 device package", 用 sm7150-mainline/u-boot + systemd-boot; board/qualcomm/qcom-phone.env: bootcmd=bootefi bootmgr, 菜单项有 serial console gadget / fastboot / UMS / dump clocks. sm7150-mainline/linux 所有 branch 和 u-boot 的 dts 里 **没有 bbk/eebbk/s6 dts** (bbk-s6.dts 不存在).
- D:\workspaces\6.13\system.img = LOS 23.2 GSI (generic_arm64) — 没有 S6 专属文件.
