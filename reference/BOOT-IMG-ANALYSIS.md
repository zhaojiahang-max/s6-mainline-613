# boot.img 反编译分析（步步高 S6 / P20H130）

分析对象：用户通过资料库分享的 64MB `boot.img`（`ANDROID!` 标准 bootimg，page 4096）。
分析时间：2026-12-12。这是从原厂 boot 直接反编译出的**权威硬件数据**，优先级高于任何推测。

## bootimg 结构

| 字段 | 值 |
|---|---|
| kernel_size | 18,388,823 (18MB) |
| ramdisk_size | 708,240 (708KB) |
| page_size | 4096 |
| cmdline | `console=ttyMSM0,921600n8 androidboot.hardware=qcom ...` |
| 文件尾额外数据 | ~46MB（内含 10 个 FDT blob）|

## 内嵌的 10 个 DTB

boot.img 尾部连续存放了 10 个设备树 blob（version 17）。前 6 个是高通参考板的通用 DTB（apq8016-sbc / db820c / ipq8074 / msm8916-mtp / bullhead / angler / msm8996-mtp），**与目标无关**。真正相关的是：

| # | 偏移 | model | compatible | 说明 |
|---|---|---|---|---|
| **7** | `0x12631c7` | SDMMAGPIE SoC | `qcom,sdmmagpie` | SM7150 平台 DTB |
| **8** | `0x12c4133` | SDMMAGPIEP SoC | `qcom,sdmmagpiep` | **S6 所在平台（P 版）**，本分析主用 |

已反编译存档：`sdmmagpiep-soc.dts`（497KB, 19888 行）、`sdmmagpie-soc`。

## 从 DTB 确认的关键数据（已回填 6.13 设备树）

| 项 | 下游原值 | 用途 / 结论 |
|---|---|---|
| `qcom,msm-id` | `<0x16e 0x0>` = 366 | = SM7150，与主线 `QCOM_ID_SM7150` 一致 ✅ |
| `qcom,board-id` | `<0x0 0x0>` | 已按此修正（原初稿误用 IDP 的 `<34 0>`）|
| `qcom,pmic-name` | `PM6150` | 确认 PM6150（另有 pm6150l）✅ |
| `cont_splash_region@9c000000` | `reg=<0 0x9c000000 0 0x1700000>` | **framebuffer 基址 0x9c000000 确认**（size 0x1700000=23MB）|
| `ramoops@a2100000` | `reg=<0 0xa2100000 0 0x80000>`；record/console/pmsg 各 0x20000 | **ramoops 地址确认，已落实为 reserved-memory 节点** |
| `disp_rdump_region@9c000000` | `<0 0x9c000000 0 0x1800000>` | 与 splash 重叠区，仅需了解 |
| `dfps_data_region@9d700000` | `<0 0x9d700000 0 0x100000>` | DFPS 数据区 |
| mdss 控制器 | `qcom,mdss_mdp@ae00000`、`dsi_pll_10nm` | 下游显示子系统地址（主线地址不同，勿直接照搬寄存器地址）|

## 重要限制：屏幕 panel 与触控不在这个 DTB 里

- 这两个 DTB 是 **SoC 级通用 DTB**（`qcom,sdmmagpie[p]`），不含 `panel` 节点、不含触控节点。
- 屏幕 panel（BOE/夏普？2176×1600）与 FocalTech FTS 触控的定义在 **`dtbo` 分区的 board 级 overlay** 里，不在 boot.img。
- `qcom,msm-id=366` 但 `board-id=<0 0>` 说明这是通用基线，具体板型由 DTBO overlay 决定。

## 下一步仍需采集（本 boot.img 无法提供）

1. **dtbo.img**：从设备 `/dev/block/by-name/dtbo`（`su` 下 `dd`）导出，里面才有 panel + 触控节点。这是填屏幕/触控 FIXME 的最后一块拼图。
2. 或者 ADB/Termux `dmesg` 里 `dsi/panel/fts` 关键字（有 root 可直接 `dmesg`）。

> 采集 dtbo 的命令（Termux root）：
> `su -c 'dd if=/dev/block/by-name/dtbo of=/sdcard/dtbo.img'`
> 然后把 dtbo.img 通过资料库分享给我，即可反编译出屏幕 panel 型号与触控配置。
