# 步步高 S6（EEBBK P20H130）→ Linux 6.13 主线移植

把步步高 S6 学习平板的原厂 4.14 内核迁移到主线 **Linux 6.13.7**（`sm7150-mainline`），目标是让主线内核在这台骁龙 730G 设备上真正跑起来。

> **当前状态（2026-12-21）**：Linux 6.13.7 #182 已在 S6 启动并可通过 SSH 访问，显示与双扬声器已有现场确认。仓库同时保存后续 Android 启动准备源码；Android 桌面尚未启动，摄像头/升降、PD/旁路供电和完整驱动稳定性仍待完成。
>
> 最新完整内核见 [GitHub 内核仓](https://github.com/zhaojiahang-max/s6-linux-kernel-6.13)，Gitee 五个分片保存同一源码。`kernel/` 中的 DTS、defconfig、panel 源码已从完整树同步。`runtime/` 保存最新调试 init、Android first-stage 和构建/打包脚本快照。详见 [源码快照说明](docs/SOURCE-SNAPSHOT-20261221.md) 与 [STATUS](STATUS.md)。

以下保留历史移植记录，镜像和阶段结论以最新状态说明为准。

> **历史状态（2026-12-16）**：内核已含 PDC + SELinux 双补丁并完成编译。已完整解包当前安卓16原厂 boot.img(64MB)/dtbo.img(24MB)，确认其主板 DTB 与参考 DTB 同源（msm-id=366 / board-id=0x22 / sdmmagpiep-idp）。定位到两个关键根因：① pdcfull 只改 PDC 节点 cell 数、未同步全树 3-cell 中断导致退步；② **80KB 主线 DTB 卡 fb 的真因是 board-id=<0 0> 不匹配本机 ABL（要求 0x22）**。已据此修正主线 DTS 根身份并生成 `boot-mainline-idp.img`，**等待真机验证是否越过 fb**。详见 `reference/DMESG-ANALYSIS.md` 第七节。

## 目标设备

| 项目 | 值 |
|---|---|
| 设备 | 步步高 S6 学习平板，型号 P20H130 |
| SoC | 高通骁龙 730G，SM7150P / SDMMAGPIEP（`qcom,msm-id=366`）|
| 原厂内核 | Linux 4.14.190（后续 4.14.357）|
| 屏幕 | 12.7"，1600×2176，双路 DSI bonded，Sharp WQHD 245222kHz |
| 触控 | FocalTech FTS，i2c7 地址 0x38 |
| 霍尔 | MXM1120 + IST8801（i2c9）|
| PMIC | PM6150 + PM6150L + PMI632 |
| WLAN | WCN3990（主线 ath10k_snoc）|
| 内存 | 0x80000000–0x27b9fffff，约 7.93 GiB |

## 为什么是 6.13

- `sm7150-mainline/linux` 提供 **v6.13.7 稳定 tag** 和完整的 SM7150 主线支持（`sm7150.dtsi` 5000+ 行、13 款设备树）。
- 6.12 恰好是 SM7150 主线支持的空档：Google ACK `android16-6.12-lts` 没有 SM7150；主线社区也从 6.11 直接跳到 6.13。
- 因此 **6.13 是 SM7150 可用主线里最低且最稳的版本**，比回移 6.12 省大量工作。

## 当前进展

| 阶段 | 状态 |
|---|---|
| 硬件真值采集（boot.img / dtbo.img / dmesg / DRM state）| ✅ 完成 |
| 主线 DTS 初稿（双 DSI、panel、backlight、触控、霍尔、ramoops）| ✅ 完成 |
| Sharp panel 6.13 驱动框架 | ✅ 完成 |
| 内核源码级编译 + boot.img 打包（64MB、header v2）| ✅ 完成 |
| 定位 timer 卡死根因：PDC `qcom,pdc-sdmmagpie` 主线无驱动匹配 | ✅ 完成 |
| 内核侧 PDC compatible 补丁 | ✅ 已打并重编 |
| SELinux 配置（三项开关 + LSM + 依赖）| ✅ 已开并重编 |
| 真机验证 boot 镜像、继续推进 ramdisk/init/display | 🔄 进行中 |

### 关键发现：timer 卡死的真正根因

ramoops 日志显示内核起来后卡在 `arch_timer: No interrupt available` / `timer_probe: no matching timers found`。逐节点反编译原厂 DTB 后确认：

- DTB 根节点 `interrupt-parent = <0x01>` 指向 **PDC 控制器** `interrupt-controller@b220000`（`qcom,pdc-sdmmagpie`）；
- 主线 `drivers/irqchip/qcom-pdc.c` 只匹配 `qcom,pdc`，不认下游的 `qcom,pdc-sdmmagpie` → PDC 不 probe → 无 irq domain → timer 的 4 个 PPI 全部解析失败；
- 旧日志的 `irq: no irq domain found for interrupt-controller@b220000` 正是铁证。

修复（内核侧，见 `patches/`）：
```c
IRQCHIP_MATCH("qcom,pdc-sdmmagpie", qcom_pdc_init)
```
这解释了为什么用户提供的"能开机的参考 DTB"和原厂 DTB 的 timer 节点完全相同——差别在内核而非 DTB。

### 排错过程中的其他坑（详见 `reference/DMESG-ANALYSIS.md`）

- **`CONFIG_LSM` 不能整体替换**，要在原列表末尾追加 `selinux`；
- **SELinux 硬依赖 `SECURITY_NETWORK`**，只加 `AUDIT`/`NET` 会被 Kconfig 静默丢弃；
- **`make` 读的是内核树内的 config 副本**，改片段后必须先 `cp` 同步到 `arch/arm64/configs/`；
- 主线 `sm7150.dtsi` 的 memory 节点是空壳（size=0），ABL 不给自定义 DTB 回填——需要在 DTS 里写死真实内存；
- 原厂 boot.img 的 header v2 是 `dtb_size`/`dtb_addr=0`，这台机的 DTB 由 ABL 从 dtbo 按 index 选取 + overlay 组合。

## 目录结构

| 路径 | 用途 |
|---|---|
| `PORTING-CHECKLIST.md` | 分阶段移植清单、现成/需移植/需新写对照、术语映射 |
| `kernel/dts/sm7150-eebbk-h130.dts` | S6 的 6.13 主线设备树（含 FIXME 标注）|
| `kernel/configs/sm7150-h130.config` | S6 内核配置片段（含 SELinux、PDC 相关）|
| `patches/` | 内核源码补丁（qcom-pdc sdmmagpie compatible）|
| `scripts/stage_s6_dts.py` | 把 DTS/config/驱动挂载到内核树（幂等）|
| `scripts/build.sh` | 一键编译脚本 |
| `scripts/pack_bootimg.py` | 纯 Python boot.img 打包（原厂 header v2 模板、64MB padding）|
| `output/` | 构建产物：`Image.gz`、ramdisk、4 个 boot 镜像、诊断镜像 |
| `reference/` | 分析文档：BOOT/DTBO/DMESG/PANEL 分析与排错记录 |
| `collect/` | 真机资料抓取脚本（在线 adb / 离线 boot.img / Termux root）|

## 构建产物（output/）

| 文件 | 说明 |
|---|---|
| `Image.gz` | 最终内核，14319145B，含 **PDC + SELinux 双补丁** |
| `boot-ref-orig.img` | **首选测试**：参考 DTB（IDP, board-id=0x22）+ 新内核 + 最小 ramdisk |
| `boot-ref-timerfix.img` | 双保险：参考 DTB + timer 直连 GIC |
| `boot-ref-orig-full.img` | 参考 DTB + 原厂 ramdisk |
| `boot-s6-minimal.img` | 原厂基底 DTB + timerfix + 新内核（对照）|
| `ramdisk-*.cpio.gz` | 最小 / 原厂 ramdisk |

> 按约定仓库内不含任何 `.dtb` 二进制；DTB 需从 `kernel/dts/` 源码编译，或在 boot 镜像内查看。

## 快速开始

完整内核树见姊妹仓库 [`s6-linux-kernel-6.13`](https://github.com/zhaojiahang-max/s6-linux-kernel-6.13)。

### 本地编译

```bash
# 1. 挂载本工作区的 DTS/config/驱动到内核树
python3 scripts/stage_s6_dts.py --kernel-dir /path/to/linux --overlay-dir .

# 2. 同步 config 片段(注意 make 读的是内核树内的副本)
cp kernel/configs/sm7150-h130.config /path/to/linux/arch/arm64/configs/

# 3. 打 PDC 补丁
cd /path/to/linux && patch -p1 < /path/to/patches/0001-irqchip-qcom-pdc-add-sdmmagpie-compat.patch

# 4. 生成配置并编译(顺序不可倒)
make O=out ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- defconfig sm7150.config sm7150-h130.config
make O=out ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- -j$(nproc) Image.gz
```

### 打包与临时启动

```bash
python3 scripts/pack_bootimg.py \
  --kernel output/Image.gz \
  --dtb output/ref-idp-orig.dtb \
  --ramdisk output/ramdisk-minimal.cpio.gz \
  --base-boot output/boot-header-original.bin \
  --pad-to 67108864 --out output/boot-ref-orig.img

# 只 fastboot boot, 不要直接 flash, 保留原厂系统可恢复
fastboot boot output/boot-ref-orig.img
```

启动后抓日志验证（重点看 timer 是否通）：
```
adb shell su -c 'cat /sys/fs/pstore/console-ramoops-0'
```
期待看到：`No interrupt available` 消失、`clocksource: arch_sys_counter` 正常注册、内核推进到 ramdisk/init。建议 cmdline 带 `selinux=0` 或 `enforcing=0`（BOOTPARAM/DEVELOP 已开），避免缺 sepolicy 时卡死。

## Stage 0 真机信息采集（collect/）

**在线（设备能开 USB 调试时）：**
```bash
adb push collect/device_capture.sh /data/local/tmp/
adb shell "sh /data/local/tmp/device_capture.sh"
adb pull /sdcard/s6-capture ./s6-capture
```
产出：`00-device.txt`、`01-iomem.txt`、`02-dt-root.txt`、`03/04-dt-*-paths.txt`、`06-dmesg-hw.txt`、`09-partitions.txt`。

**离线（有 boot.img 时）：**
```bash
bash collect/extract_dtb.sh /path/to/boot.img ./dtb-out
```
产出：`h130-downstream.dts`（完整下游设备树）。

**Termux + 已 root（本设备已解锁并 root）：**
```bash
termux-setup-storage && su
bash /sdcard/termux_root_capture.sh
# 只需回传 /sdcard/s6-capture/00-SUMMARY.txt
```
有 root 时 `/proc/device-tree` 就是原厂 DTB 的展开版，无需 boot.img。通用版 `collect/termux_capture.sh` 会自动检测 root 状态。

## 已从原厂资料确认的硬件数据

详见 `reference/BOOT-IMG-ANALYSIS.md`、`DTBO-ANALYSIS.md`、`PANEL-IDENTIFIED.md`、`DMESG-ANALYSIS.md`：

- `qcom,msm-id = <366 0x0>`（SM7150P）、`qcom,pmic-name = PM6150`；
- framebuffer / cont_splash 基址 `0x9c000000`，ramoops `0xa2100000` size `0x80000`；
- 触控 FTS @ i2c7 地址 0x38，IRQ GPIO9，RESET GPIO8（PM6150L GPIO9 为 panel reset，勿混）；
- 霍尔 MXM1120 + IST8801 @ i2c9；
- 屏：cmdline `msm_drm.dsi_display0=dsi_dual_sharp_wqhd_video_display`（`dtbo_idx=2`），双路 Sharp WQHD 2×(800×2176)，帧缓冲 1600×2176@60Hz。

## 相关仓库

| 平台 | 仓库 | 内容 |
|---|---|---|
| GitHub | `zhaojiahang-max/s6-mainline-613` | 本仓库：移植工作区与产物 |
| GitHub | `zhaojiahang-max/s6-linux-kernel-6.13` | 完整主线 6.13.7 内核树 |
| Gitee | `mujunzhao/s6-mainline-613` | 移植工作区 |
| Gitee | `mujunzhao/s6-linux-*` | 内核树 5 个分片 |
| Gitee | `mujunzhao/s6-workspace-archive` | 完整工作区压缩包分卷 |

## 参考来源

- 主线内核：https://github.com/sm7150-mainline/linux (v6.13.7)
- SM7150 Wiki：https://wiki.postmarketos.org/wiki/Qualcomm_Snapdragon_730/730G/732G_(SM7150)
- 下游 4.14 源码：https://github.com/hhsbjbsj/android_kernel_eebbk_sm7150
- 架构范式（OPPO 6.12 项目）：https://github.com/hhsbjbsj/android_kernel_oppo_sm6125-resukisu-final

项目为个人主线内核移植研究，设备树参考上游 `sm7150-mainline/linux`（GPLv2），Sharp panel 驱动基于 `panel-simple` 框架编写。

## 2026-12-19 最新进展（6.13 收尾）
- 回补 v6.19 的 dpu active-ctl 系列（DPU>=5.0 单 CTL 管两个 intf）后，每帧 underrun 归零：vsync 连续 60fps、underrun 0（`ufs-1ctl-noidle`, d042094d）。
- 之前做的：UFS / USB ACM / pstore / NTFS3(v6.16 backport) / PM6150 电源 / 双 DSI / GPU 固件 / WiFi(ath10k_snoc probe 通过，WLFW 需 MPSS)。
- 屏幕仍亮灰屏，不能显示画面（下一步查 split display / LM 输出）。
- 详细日志见工作区 README（/home/hi/s6-gitee/README.md）。


## 2026-12-20 Wi-Fi/ADSP diagnostic continuation

Current device: baseline-resume1-dark.img, Linux 6.13.7-h130-mainline build #160, SHA256 b24cc354985411ece9e7ffccd08dc0bb8b5256303932a119be87cfd619da70e2; full boot readback matches. APR/AFE experiments are reverted; checkpoint kernel-files and init source match #152. Generated Image.gz and initramfs now belong to #160. Original delivery final.img remains unchanged.

Backlight target/actual=0, touch suspended=1 irq_disabled=1 follower=1; ADSP and wireless shared-firmware domain running. Wi-Fi associated at 192.168.1.10, DHCP and DNS pass; gateway ping 3/5, external IP 5/5. Wireless stability is NOT solved. Earlier on unchanged #152 four 1 MiB uploads succeeded at 0.688–0.911 Mbit/s with TCP retransmissions. Verified TCP headers show no zero receive window, but are not over-the-air capture.

Still no soundcards: q6afe waits for ADSP readiness. #154/#155 and new #156–#159 diagnostics did not fix registration. A verified 272/272-event GLINK trace shows version/channel handshake and remote APR intents, followed by host 20-byte queries with no APR response/rx_done in the capture window. EBUSY later is a symptom, not an established root cause. Mapper module, old-board and panel-power comparisons are finite samples; no causal fix is claimed. No PCM was opened, no mixer was changed and no audio was played.

Tracing and temporary transfers/HTTP server cleaned up. New report: outputs/s6-bringup/20261220-WiFi波动与ADSP启动对照.md. Snapshot: outputs/s6-diagnostic-adsp-wifi-20261220. User assistance for full shutdown/manual power-on, close-router/other-AP/confirmed 5 GHz and real touch recovery remains pending. Camera/lift, Bluetooth, battery/charging, external NTFS sustained I/O, full suspend and long-term stability remain unfinished. S6 has no cellular baseband. Whole-device goal remains ACTIVE. No independent AI gate or remote push claimed.


### 2026-12-20 ADSP queue snapshot and cleanup

Read-only descriptor snapshots additionally show ADSP TX tail=608, head=6120 (5512 bytes pending), RX empty, unchanged from uptime ~590 to ~738 s; wireless-domain queues are empty. The first pending packet is a QRTR/QMI GET_DOMAIN_LIST response (msg 0x21), not an APR packet. Factory ADSP service-domain metadata and mailbox offset match the inspected mainline definitions. No root cause or fix is claimed. External snapshot modules were unloaded and a normal warm reboot performed; current boot ID e014f467-90ac-4ea4-9464-94cee07ddaca, no loaded modules, tainted=512 due existing boot WARN (not zero, external-module taint cleared).

Wi-Fi reconnected at 192.168.1.11: gateway/external IP 5/5 each and DNS rc=0; previous 3/5 gateway result remains relevant. Screen dark, no audio playback.

### 2026-12-20 Bluetooth initialization/scanning and ADSP proxy-resource comparison

# Bluetooth diagnostic progress — December 20, 2026

Whole-device goal remains ACTIVE. Current installed image: bluetooth2-dark.img, Linux 6.13.7-h130-mainline #162, 64 MiB, SHA256 de1cd7c74e5361028a32ccea2786b9a8295cbe1aa08b665932b6d4c72fa9c5cd; full boot readback matches. #161 failed at a missing UART alias; #162 fixes it. #160 and #152 remain available for rollback. Original delivery final.img is untouched.

WCN3990 UART3, stock-mapped rails and standard firmware initialize hci0. With a temporary local address, LE scans observe 39 nonzero distinct addresses and BR/EDR inquiry one; a second warm boot repeats LE discovery. Short simultaneous LE scan/gateway ping observes 36 addresses and 10/10 responses. This is diagnostic progress, not stable Bluetooth completion: no factory address source/auto initialization, no pairing/profile/wake test; startup -84 and zero-address reports remain unexplained. Controller is powered off at handoff.

Wi-Fi remains unstable: first #162 gateway/external pings 1/5 and 2/5; later gateway 10/10; after warm reboot 3/5 and 4/5, DNS successful, current IP 192.168.1.13. Initial association timeout and later reason=15 disconnect are retained. No AP comparison or sustained-stability fix is claimed.

ADSP LCX/LMX/XO runtime holding on #160 did not restore communication. After a normal ADSP restart while held, TX tail/head 864/3392 remained stuck; earliest pending packet now APR TX_DATA (20 bytes), so the earlier QMI response is not an established sole trigger. Module resources auto-released/unloaded. Mailbox return values remain unmeasured. Current ADSP/wireless domains run but no soundcards. No PCM/mixer/audio test was performed.

Current boot dbaadd27-726f-4384-9815-a89f48fbba78: backlight=0, touch suspended=1 irq_disabled=1 follower=1, no loaded modules, tainted=512 from boot WARNs, external-module taint cleared. Tracer=nop, tracing_on/events=0, no instances. Persist unmounted; Wi-Fi config file absent; no live diagnostic scanners/servers. A dead timeout zombie under debug PID1 remains a process-reaping limitation.

Battery/charging was investigated only: factory profiles are 8020 mAh/4.4 V, thermistor 10 kOhm beta3440, distinct from 100/47/150 kOhm ID resistors. QG/ADC/SDAM remain modules, QG disabled; no battery/charger success claim. Existing IOMMU/DSI/clock WARNs, real touch recovery, camera/lift, external NTFS sustained I/O, cold boot, full suspend and long-term validation remain open. S6 has no cellular baseband.

Report: outputs/s6-bringup/20261220-蓝牙初始化扫描与ADSP电源对照.md. Increment: outputs/s6-diagnostic-bluetooth-adsp-20261220. Self-review recorded; independent AI gate not completed. Pending user-assisted checks remain pending; no repeated requests or inferred approval.

Earlier status follows as history.

---


### 2026-12-20 APR RX readiness ordering and four warm boots

# APR receive readiness fixes soundcard startup — December 20, 2026

Whole-device goal remains ACTIVE. Current image: apr-rxready2-dark.img, Linux 6.13.7-h130-mainline #165, 64 MiB, SHA256 9f3cc36ed7fba0487216b800519eff77b132236ce9a9dd8d2673e33294d9c36f; full boot readback matches. Four unique whole-device boots register S6 card0. Final patch initializes APR callback state, announces RX readiness, then probes child services; RPMSG avoids duplicate announcement. #163 parent async failed and is reverted. #162 remains a rollback image.

Existing tracepoints show successful ADSP mailbox register writes despite stalled queues in #162/#163. #164 early RX preparation restores APR replies/rx_done, and #165 queue samples show ADSP TX4592/4592 RX7856/7856. No pointer/firmware/mailbox-bit changes or readiness-timeout bypass. No PCM/mixer/audio playback was performed. Audio stability is not proven.

Separate unresolved failure: ADSP-only stop/restart after card registration on #164 triggered DSP fatal plus WCD/codec -16; APR recovered but the soundcard did not rebuild. Do not repeat that operation as a generic diagnostic; current capture script refuses it when card is present. Full-device warm boot restores registration. Cold boot and long-term audio/error recovery remain unverified.

Current boot 11524349-6eb0-4aba-8f65-065a739f00f0: backlight=0, logo disabled, touch suspended=1 irq_disabled=1 follower=1; ADSP/wireless domains running, S6 card0 registered. No loaded external modules, tainted=512 from existing WARNs, external taint cleared. Tracing/events disabled, no instances. Wi-Fi connected at 192.168.1.15 with DNS success but gateway/external pings 2/5 each; earlier candidate DHCP_NO_GATEWAY retained. Bluetooth scan regression observed 25 nonzero distinct addresses; after final reboot controller DOWN RAW pending runtime address. No credentials embedded.

IOMMU/DSI/clock WARNs, Bluetooth -84/address/connection, battery/charging, camera/lift, real touch recovery, external NTFS sustained I/O, full suspend/cold boot/long-term validation and debug PID1 zombie reaping remain open. S6 has no cellular baseband. Report: outputs/s6-bringup/20261220-APR接收准备顺序与声卡启动恢复.md. Snapshot: outputs/s6-checkpoint-apr-rxready-20261220. Self-review only; independent AI gate not completed. Original final.img unchanged; no remote push.

Earlier status follows as history.

---



# WCD937x lifecycle cleanup — December 20, 2026

Whole-device goal remains ACTIVE. Current Linux 6.13.7-h130-mainline #166 image wcd-lifecycle1-dark.img, 64 MiB, SHA256 7a02221d964c5f96384f0f8be4da20e049bec6fc1ef5b5751b0cc359f94c0c11. Boot full readback matched; boot ID 0518ebbb-430b-46d1-9f53-4998f4aedd1e. Rollback #165 apr-rxready2-dark.img remains available (9f3cc36ed7fba0487216b800519eff77b132236ce9a9dd8d2673e33294d9c36f).

Only new kernel change: WCD937x watchdog managed IRQs now use devm_free_irq on codec removal; failed requests and later probe failures unwind acquired IRQs and clsh_info. APR RX readiness fix retained. Build gate passed; checkpatch 0 errors/0 checks, one missing commit-description metadata warning. Existing init format-truncation build warnings remain.

Single #166 whole-device boot registered S6 card0. Three card driver unbind/rebind rounds released and rebuilt IRQ actions/card successfully. Five idle codec runtime PM on/auto cycles reached active/suspended, slaves resumed; controls restored to auto. No PCM opened, mixer changed, or audio played. These results do NOT establish ADSP-only recovery, full audio stability, cold boot, or whole-system suspend. Previous #164 ADSP-only fatal/-16 failure stays unresolved; no new ADSP stop/start was attempted. Self-review only, independent AI gate not executed, no done transition.

Final state: S6 card0 registered, both PCM status files closed, ADSP/wireless domains running, backlight target/actual=0, logo disabled, touch suspended=1 irq_disabled=1 follower=1, codec/slaves suspended auto, no loaded external modules, tainted=512 from existing startup WARNs. Tracefs reads in final snapshot failed because that path was not mounted; this is not an observed tracing-state result.

Wi-Fi reconnect first timed out in SCANNING; DHCP returned 0 but no lease/gateway. Later logs show completed key exchanges interleaved with handshake timeout, beacon loss and disconnects. Final snapshot in 4WAY_HANDSHAKE, no IP/default route, DHCP_NO_GATEWAY; Wi-Fi is NOT restored/stable. Bluetooth DOWN RAW, no new address/profile validation. Credentials excluded. S6 has no cellular baseband.

Open: ADSP single-domain teardown/recovery; Wi-Fi; Bluetooth address/connections; display/clock/IOMMU WARNs; battery/charging; camera/lift; real multitouch resume; external NTFS sustained I/O; cold boot/system suspend/long-term stability; PID1 orphan reaping. Report: outputs/s6-bringup/20261220-WCD937x资源清理与空闲恢复.md. Snapshot: outputs/s6-checkpoint-wcd-lifecycle-20261220. Prior sealed snapshots and original delivery final.img unchanged; no remote push.
