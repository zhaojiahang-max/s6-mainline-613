# 步步高 S6（P20H130）→ Linux 6.13 主线移植清单

> 基线：`sm7150-mainline/linux` **v6.13.7**（Linux 6.13.7，含完整 SM7150 支持）
> 参考设备：`sm7150-xiaomi-davinci.dts`、`sm7150-google-sunfish.dts`
> 下游对照：`hhsbjbsj/android_kernel_eebbk_sm7150`（4.14.190/4.14.357）

## 0. 为什么是 6.13 而不是 6.12

- Google ACK `android16-6.12-lts` **没有 SM7150**（只有 SM6125/pm6150/pmi632），OPPO 项目能直接用是因为它恰好是 SM6125。
- `sm7150-mainline/linux` **没有 6.12 分支**（v6.11 → v6.13 中间空缺）。
- v6.13.7 是最近稳定 tag，SM7150 主线支持最完整，且有现成设备树与 `sm7150.config`。

## 1. 组件状态总表

| 部件 | S6 下游硬件 | 6.13 主线状态 | 动作 |
|---|---|---|---|
| SoC / 时钟 / pinctrl | SM7150 (`sdmmagpie`, msm-id 366) | ✅ `sm7150.dtsi` 5132 行、`CONFIG_SM_GCC_7150` | 直接继承 |
| PMIC | PM6150 + PMI632 | ✅ `pm6150.dtsi`/`pm6150l.dtsi`/`pmi632.dtsi` | 直接继承，按 S6 使能具体块 |
| UFS 存储 | SKhynix UFS | ✅ `CONFIG_SCSI_UFS_QCOM` | 直接继承 |
| USB / Type-C | dwc3 + qusb2 + FSA4480 | ✅ | 直接继承 |
| WLAN | WCN3990 / ath10k_snoc | ✅ `CONFIG_ATH10K_SNOC=y` | 固件需从下游提取 |
| 蓝牙 | WCN3990 BT | ⚠️ 需 `bt_qca` / rmtfs 固件 | 需固件 |
| 简单帧缓冲 | cont_splash @ 0x9c000000 | ✅ `CONFIG_FB_SIMPLE` | 基址已从 boot.img DTB 确认 |
| DPU 显示 | **Dual Sharp WQHD video**（2×800×2176=1600×2176@60）| ⚠️ panel 已识别（cmdline），主线无此驱动 | **需写 panel 驱动+双 DSI 拼接**，详见 `reference/PANEL-IDENTIFIED.md` |
| 触控 | FocalTech FTS @ i2c7 0x38 (IRQ9/RST8, ID 0x82) | ❌ 主线无 FTS 驱动 | 需移植；或试主线 Goodix GT9889（同 GPIO，davinci 已用）|
| 霍尔传感器 | MXM1120 + IST8801 | ❌ 主线无驱动 | 需移植或禁用 |
| 音频 | TFA9894/TFA9874（NH220  siblings）| ⚠️ SM7150 主线音频 WIP | 需确认 S6 codec |
| 相机 | OV8856 等 | ⚠️ CAMSS WIP（v6.13 camss 分支） | 后期 |
| 电池/充电 | PMI632 / 8020mAh | ⚠️ 主线 QG 部分支持 | 需调试 fuel gauge |
| 视频硬解 | Venus | ❌ -110 未修 | 后期 |
| BBK 私有驱动 | RAMEXT/BSWAPD/VIP_THREAD 等 | 不适用 | 主线全部不要 |

## 分阶段路线

### Stage 0 — 采集真机信息（必须先做）
1. 提取 S6 的 `boot.img`，从原厂 dtb 反编译（`dtc -I dtb -O dts`），拿到：
   - `qcom,msm-id`、`qcom,board-id`（对照下游 `sdmmagpiep-idp-overlay-h130.dts`）
   - `cont_splash_region` / `ramoops` 的物理地址与大小
   - 屏幕节点：panel compatible、DSI lane 数、timings、背光
2. ADB 抓：`dmesg | grep -iE 'dsi|panel|fts|focal|nt36|wcn|smb|pm6150'` 和 `cat /proc/iomem`
3. 确认 Bootloader 能否 `fastboot boot`（学习机可能锁死）

### Stage 1 — 首轮编译（本框架已完成大半）
- 用 v6.13.7 + `sm7150.config` + `sm7150-h130.config` 编译
- 启用新增的 `sm7150-eebbk-h130.dtb`
- 目标：`Image.gz` + `sm7150-eebbk-h130.dtb` 绿灯

**源码级编译验证（2026-12-12 已通过）：**
- `panel-sharp-h130-wqhd.o`：用 v6.13.7 Kbuild 编译 **成功，0 error / 0 warning**，产物在 `output/`（ARM aarch64 ELF，41KB）。证明驱动 API 完全匹配 6.13.7。
- `sm7150-eebbk-h130.dtb`：`cpp + dtc -@` 编译 **成功，0 warning**，产物 110KB 在 `output/`；反编译确认双 DSI、panel、GPIO、framebuffer 节点齐全。
- 编译配置已修正：h130 片段需补齐 `CONFIG_DRM_MIPI_DSI=y` / `CONFIG_DRM_MSM=y` 显示栈依赖；且必须 `make defconfig` 后再叠加两个 fragment（上游 `sm7150.config` 是片段、非完整 defconfig）。
- ⚠️ 仍未做**真机启动**；上面是编译级验证。

**完整内核 + boot.img 构建（2026-12-12 已成功）：**
- 完整内核 `Image.gz` 编译链接成功：3950 个目标、**0 error**，`Linux version 6.13.7-h130-mainline+`（GCC 13.3.0），14.2MB。面板驱动以 `=y` 静态编入（`drivers/gpu/drm/panel/built-in.a`）。
- boot.img 打包成功：`output/boot-s6.img`（**64MB**，与原厂 boot 分区等大），`ANDROID!` v0 布局，参数与原厂 boot.img 完全一致（page 4096 / kernel_addr 0x8000 / ramdisk_addr 0x1000000 / tags 0x100），cmdline 继承原厂（含 `selinux=permissive`、`usbconfig=adb`、`earlycon=msm_geni_serial,0x880000`）。
- 关于大小：原厂 64MB 中真实有效数据只到 ~20MB（18MB kernel + 708KB ramdisk + 10 个 DTB），其余 44.9MB 是纯零填充（把镜像撑满 boot 分区）。新镜像已用 `pack_bootimg.py --pad-to 67108864` 补齐到 64MB，布局与原厂一致；bootloader 只按头部解析，不依赖文件总大小。
- ramdisk 复用原厂（从 boot.img 提取，gzip 708KB）——用户态与内核版本无关，首轮可进 Android init；但 fstab / ko 需后续按 6.13 调整。
- 打包脚本：`scripts/pack_bootimg.py`（纯 Python，不依赖 mkbootimg）；一键流程已接入 `scripts/build.sh` 第 7 步。
- **刷入方式（临时、不覆盖原厂）**：`fastboot boot output/boot-s6.img`。
- ⚠️ 首次启动预期问题：原厂 ramdisk 的 fstab/ko 可能不匹配 6.13；DTB 为手工起草，部分外设节点仍是主线默认值；panel 初始化命令包未补全，屏幕可能黑。先看串口 `earlycon` / `dmesg` 输出。

**首轮 `fastboot boot` 直接回 fastboot 的修复（2026-12-12）：**
1. **msm-id 错误（直接原因）**：S6 是 SDMMAGPIEP / 骁龙 730G，msm-id = **366 = `QCOM_ID_SM7150P`**；初稿误用 `QCOM_ID_SM7150`(=365，普通 7150)。ABL 按 msm-id 匹配 DTB，365 匹配不上 → 直接回 fastboot。已改为 `QCOM_ID_SM7150P`，DTB 内现为 `<0x16e 0>`，与原厂 DTB#8 完全一致。
2. **DTB 位置错误**：高通 ABL 从 ramdisk **之后**的区域按 msm-id/board-id 挑 DTB；早期脚本把 DTB 拼在 kernel 末尾，ramdisk 之后无有效 DTB。已修正 `pack_bootimg.py`：kernel 保持纯 Image.gz，DTB 单独放在 ramdisk 之后（偏移 0xe3a000，魔数 d00dfeed）。
3. **boot header 布局错误（真正的根本原因，2026-12-12 二次修复）**：原厂 boot.img 是 **header v2**，offset 40=`header_version(2)`、offset 44=`os_version(0x16000140)`、offset 48=name[16]、offset 64=cmdline[1536]；而旧 `pack_bootimg.py` 用 v0 布局把 name 写在 offset 40、cmdline 写在 offset 56，导致 ABL 把 `"s6-m"`=0x6d2d3673 读成 header_version，字段非法 → 直接拒绝引导。修复：`pack_bootimg.py` 新增 `--base-boot`，用原厂 4KB header（`output/boot-header-original.bin`）当模板，只改 kernel_size/ramdisk_size，其余字段全部原样保留。已逐字段校验：kernel_addr / ramdisk_addr / second / tags / page / header_version=2 / os_version / cmdline 与原厂完全一致。
4. **DTB 根标识字段缺失（实测确认的真正原因）**：对照实验证明原厂内核 + 原厂 DTB 能启动、换成我的 DTB 就进 fb，问题锁定在 DTB。逐属性对比原厂 DTB#8 发现我的根节点缺 `qcom,msm-name="SDMMAGPIEP"`、`qcom,pmic-name="PM6150"`，且 `compatible` 首位不是 `qcom,sdmmagpiep`。高通 ABL 按这些字段做板级匹配，缺失即拒绝。已修正：model 改为 `Qualcomm Technologies, Inc. SDMMAGPIEP SoC`，compatible 首位改为 `qcom,sdmmagpiep`，补齐 `qcom,msm-name` / `qcom,pmic-name`。重新编译 DTB 并确认与原厂 DTB#8 根标识逐字段一致。
- 若修复后仍回 fastboot：抓串口 `earlycon`（cmdline 里 `earlycon=msm_geni_serial,0x880000`）确认内核是否开始解压。

**重大突破（2026-12-13，来自真机 ramoops 日志 `console-ramoops-0`）：**
- 对照实验结论：`test-mykernel-stockdtb.img`（我的 6.13 内核 + 原厂 DTB#8）能启动到内核后段——日志显示 `Linux version 6.13.7-h130-mainline+`、8 核全部 booted、GICv3 正常。**证明 boot header / msm-id / 内核本身全部正确，ABL 早已通过。**
- "卡一"的真正根因是 **timer 缺失**：原厂 DTB 的 armv8-timer 中断用旧式 CPU-mask 写法 `0xf08`，6.13 GICv3 不接受，导致 `arch_timer: No interrupt available, giving up` → `timer_probe: no matching timers found` → 无 clocksource，内核所有时间戳停在 `[0.000000]` 彻底 hang。
- 我的 DTB 的 timer 用主线标准写法 `<GIC_PPI 1..3,0 IRQ_TYPE_LEVEL_LOW>`（编译后 `<1 1 8>...`，davinci 验证过），无此问题。下一步：刷 `boot-s6-minimal.img`（我的 DTB + 标准 timer）抓新的 ramoops 日志，确认内核能否越过 timer 继续启动。
- 非致命警告（可忽略）：`cmd-db failed to acquire memory region -22`、音频 phandle 警告、`amba_device_add() failed (-16) for cti@6867000`。
- cmdline 关键项：`androidboot.dtb_idx=0`、`disable_uart`、`msm_drm.dsi_display0=dsi_dual_sharp_wqhd_video_display`。 raises 需注意 UART 被 `disable_uart` 关闭，真机抓日志主要靠 ramoops。

**两个 boot.img 的用途（都在 `output/`）：**
- `boot-s6.img`：原厂 ramdisk（708KB），目标是可进 Android init。
- `boot-s6-minimal.img`：**新构建**，最小 initramfs（272KB，静态 `/init` 会打印 `[H130-INITRAMFS] minimal init alive!` 后挂 sysfs/proc 并常驻）。用于排查：若这个能起来看到标记，说明 6.13 内核本身 OK、问题在原厂 ramdisk；若仍直接回 fb，问题在 ABL/DTB 阶段（抓 earlycon）。
- 最小 initramfs 源码：`output/init.c`（交叉编译 `-static` 生成 `/init`）。两者均为 64MB、DTB msm-id=366、DTB 在 ramdisk 之后。

### Stage 2 — 点亮 ADB Shell
- 用 simple-framebuffer 顶住显示
- `fastboot boot Image.gz+dtb`，拿 `ttyMSM0` 串口 / ADB shell
- 校验 RAM 布局、存储（UFS）、USB

### Stage 3 — 显示 / 触控
- 按真机面板 IC 选或写 panel 驱动（`CONFIG_DRM_PANEL_*`）
- 移植 FocalTech FTS 触控，或换兼容主线驱动

### Stage 4 — 音频 / WiFi / 充电 / 霍尔
- WCN3990 ath10k_snoc、TFA9894 类功放、PMI632 充电、MXM1120/IST8801 霍尔

### Stage 5 — KernelSU / SUSFS
- 类似 OPPO 项目的 GKI LKM 方案（v6.13 官方 KSU）

## 术语对照（下游 → 主线）

| 下游 4.14 | 主线 6.13 |
|---|---|
| `sdmmagpie` / `sm6150` | `sm7150` |
| `qcom,msm-id = <366 0>` | `qcom,msm-id = <QCOM_ID_SM7150 0>` |
| qcacld-3.0 WLAN | ath10k_snoc + WCN3990 固件 |
|  vendor DLKM 音频 | 主线 SOF / q6asm + WCD937x |
| FocalTech FTS 触控 | 需移植（主线无） |
| cont_splash_region | simple-framebuffer node |

## 关键提醒

- 不要 `fastboot flash` 覆盖原厂 boot；先用 `fastboot boot` 临时启动，保留原厂 recover 路径。
- 屏幕参数、RAM 地址、触控型号必须来自真机，不能照抄 davinci。
- 学习机 Bootloader 若锁死，先解决解锁，否则一切止步。
