# 步步高 S6（EEBBK P20H130）→ Linux 6.13 主线移植

把步步高 S6 学习平板的原厂 4.14 内核迁移到主线 **Linux 6.13.7**（`sm7150-mainline`），目标是让主线内核在这台骁龙 730G 设备上真正跑起来。

> **最新状态（2026-12-16）**：内核已含 PDC + SELinux 双补丁并完成编译。已完整解包当前安卓16原厂 boot.img(64MB)/dtbo.img(24MB)，确认其主板 DTB 与参考 DTB 同源（msm-id=366 / board-id=0x22 / sdmmagpiep-idp）。定位到两个关键根因：① pdcfull 只改 PDC 节点 cell 数、未同步全树 3-cell 中断导致退步；② **80KB 主线 DTB 卡 fb 的真因是 board-id=<0 0> 不匹配本机 ABL（要求 0x22）**。已据此修正主线 DTS 根身份并生成 `boot-mainline-idp.img`，**等待真机验证是否越过 fb**。详见 `reference/DMESG-ANALYSIS.md` 第七节。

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
