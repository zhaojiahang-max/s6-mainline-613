# 步步高 S6（EEBBK P20H130）→ Linux 6.13 主线移植工作区

## 目标设备

| 项目 | 值 |
|---|---|
| 设备 | 步步高 S6 学习平板，型号 P20H130 |
| SoC | 高通骁龙 730G（SM7150-AB），平台代号 sdmmagpie |
| 原厂内核 | Linux 4.14.190（后续 4.14.357）|
| 屏幕 | 12.7"，2176×1600 |
| 触控 | FocalTech FTS（下游 `focaltech_touch`）|
| 霍尔 | MXM1120（UP/DOWN）+ IST8801 |
| PMIC | PM6150 + PMI632 |
| WLAN | WCN3990（下游 qcacld-3.0，主线 ath10k_snoc）|

## 为什么是 6.13

- `sm7150-mainline/linux` 提供 **v6.13.7 稳定 tag** 和完整的 SM7150 主线支持（`sm7150.dtsi` 5000+ 行、13 款设备树）。
- 6.12 恰好是 SM7150 主线支持的空档：Google ACK `android16-6.12-lts` 只有 PMIC 和 SM6125（OPPO 那台），没有 SM7150；主线社区也从 6.11 直接跳到 6.13。
- 因此 **6.13 是 SM7150 可用主线里最低且最稳的版本**，比回移 6.12 省大量工作。

## 文件说明

| 文件 | 用途 |
|---|---|
| `PORTING-CHECKLIST.md` | **先看这个**：分阶段移植清单、现成/需移植/需新写对照、术语映射 |
| `kernel/dts/sm7150-eebbk-h130.dts` | S6 的 6.13 主线设备树初稿（含 FIXME 标注）|
| `kernel/configs/sm7150-h130.config` | S6 内核配置片段（基于 sm7150.config 的增量）|
| `Makefile.append` | 需要追加到内核 DTS Makefile 的行 |
| `scripts/stage_s6_dts.py` | 把 DTS/config 挂载到克隆的内核树（幂等）|
| `scripts/build.sh` | 本地一键编译脚本 |
| `.github/workflows/build-s6-613.yml` | GitHub Actions 云端编译工作流 |

## 快速开始

### 云端编译（推荐）

1. 把本目录内容放到一个新仓库的 `s6-mainline-6.13` 分支。
2. 触发 Actions 的 `Build EEBBK S6 (H130) Linux 6.13 mainline kernel`。
3. 下载产物 `s6-h130-6.13.7`：含 `Image.gz`、`sm7150-eebbk-h130.dtb`、`Image.gz-dtb`。

### 本地编译

```bash
bash scripts/build.sh /path/to/build
```

### 临时启动（不要直接 flash）

```bash
fastboot boot Image.gz-dtb     # 先用 boot，保留原厂系统可恢复
```

## Stage 0 真机信息采集（移植前必做）

见 `collect/` 目录，分在线/离线两条路：

**在线（设备能开 USB 调试时）——抓运行时硬件信息：**
```bash
# 把脚本推到设备并执行
adb push collect/device_capture.sh /data/local/tmp/
adb shell "sh /data/local/tmp/device_capture.sh"
adb pull /sdcard/s6-capture ./s6-capture
```
产出：`00-device.txt`（型号/kernel）、`01-iomem.txt`（内存布局）、`02-dt-root.txt`（msm-id/board-id）、`03/04-dt-*-paths.txt`（屏/触控节点）、`06-dmesg-hw.txt`（关键硬件日志）、`09-partitions.txt`（分区/fstab）。

**离线（有 boot.img 时）——提取并反编译原厂 DTB：**
```bash
bash collect/extract_dtb.sh /path/to/boot.img ./dtb-out
```
产出：`h130-downstream.dts`（完整下游设备树，可直接对照主线节点）。

**Termux + 已 root（推荐，本设备已解锁并 root）：**
```bash
termux-setup-storage                             # 授权访问 /sdcard
su                                               # 进入 root shell
bash /sdcard/termux_root_capture.sh              # root 专用增强版
```
运行后**只需把 `/sdcard/s6-capture/00-SUMMARY.txt` 发回**即可（自动生成，含屏幕/触控/内存地址/msm-id 等全部关键字段）。有 root 时 `/proc/device-tree` 就是原厂 DTB 的展开版，无需 boot.img。若摘要中屏幕/触控字段不全，再补发 `02b-dt-full-dump.txt` 或 `06-dmesg-hw.txt`。

**Termux 通用版（root 状态自动检测）：**
```bash
bash collect/termux_capture.sh
```
有 root 抓全量；无 root 只抓基础项并提示缺口。结果在 `/sdcard/s6-capture/`。

> 学习机如无法开 USB 调试：从固件包提取 boot.img，用离线路径 `extract_dtb.sh` 即可；屏幕型号也可拆机看屏排线 IC 丝印。

## 已从原厂 boot.img 确认的硬件数据（2026-12-12）

用户提供了原厂 `boot.img`（64MB）。反编译其内嵌 DTB 后确认（详见 `reference/BOOT-IMG-ANALYSIS.md`）：

- `qcom,msm-id = <366 0x0>`（SM7150 ✅）、`qcom,pmic-name = PM6150` ✅
- **framebuffer / cont_splash 基址 = `0x9c000000`**（已从 FIXME 变为确认值）
- **ramoops = `0xa2100000`, size `0x80000`**（已落实为 reserved-memory 节点）
- 反编译的下游 DTS 存档在 `reference/`（soc.dts / sdmmagpiep-soc.dts）

**dtbo.img 也已反编译**（2026-12-12，详见 `reference/DTBO-ANALYSIS.md`）：
- 触控：**FocalTech FTS @ i2c7(0xa84000) 地址 0x38，IRQ GPIO9，RESET GPIO8**，10 点，坐标 1600×2176 → 已修正设备树总线（原误 i2c2）
- 霍尔：MXM1120(0x0c/0x0f) + IST8801(0x18/0x1b) @ i2c9
- 对照 davinci 主线 Goodix GT9889 用相同 IRQ9/RESET8，可尝试复用主线驱动

**屏幕 panel 已确认**（2026-12-12，详见 `reference/PANEL-IDENTIFIED.md`）：从 `/proc/cmdline` 读到
`msm_drm.dsi_display0=dsi_dual_sharp_wqhd_video_display`（`dtbo_idx=2`/`dtb_idx=8`）——**双路 Sharp WQHD video 屏，2×(800×2176)=1600×2176@60Hz**。DRM state 与 dtbo 里的 panel 节点（时序/on-command/背光/拓扑）全部交叉验证。已据此修正设备树 framebuffer 方向为 1600×2176（原 2176×1600 有误）。dmesg 另确认触控 FTS Device ID 0x82、实测坐标 1600×2176。

至此三份原厂资料（boot.img / dtbo.img / dmesg+cmdline）已把全部关键硬件字段确认完毕。剩余为纯开发工作：写/移植 Sharp panel 驱动（含双 DSI 拼接）、FTS 或 Goodix 触控驱动、霍尔驱动。

## 验证状态

- ✅ `sm7150-eebbk-h130.dts` 已通过 **v6.13.7 真实头文件 + cpp + dtc** 编译，回填真实地址后再次通过，产出 77KB DTB（无 error）。
- ✅ `stage_s6_dts.py` 端到端测试通过（含幂等性验证）。
- ✅ `build.sh` / workflow 语法检查通过。

## 重要提醒

- **设备树初稿含 FIXME**：RAM 地址、屏幕 panel、触控驱动、霍尔驱动必须按真机信息补齐，不能直接当成品。
- 屏幕（2176×1600 BOE）和 FocalTech 触控是最大工作量，主线 6.13 无现成驱动。
- 学习机 Bootloader 若能解锁，先用 `fastboot boot` 验证，切勿覆盖原厂 `boot`。
- 原厂 boot.img 的反编译成果已归档在 `reference/`；屏幕/触控仍需 dtbo，Stage 0 采集见 `PORTING-CHECKLIST.md`。

## 参考来源

- 主线内核：https://github.com/sm7150-mainline/linux (v6.13.7)
- SM7150 Wiki：https://wiki.postmarketos.org/wiki/Qualcomm_Snapdragon_730/730G/732G_(SM7150)
- 下游 4.14 源码：https://github.com/hhsbjbsj/android_kernel_eebbk_sm7150
- 架构范式（OPPO 6.12 项目）：https://github.com/hhsbjbsj/android_kernel_oppo_sm6125-resukisu-final (pchm30-gki-6.12-stage1)
