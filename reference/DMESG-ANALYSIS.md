# dmesg 运行日志分析（步步高 S6）

分析对象：用户从设备 root 抓的 dmesg.txt（994KB，8832 行）。抓取时系统已运行 125s，日志跨度 125s→1009s。
分析时间：2026-12-12。

## 关键结论

### 1. 触控驱动与坐标（已确认）
- 驱动日志标签 **`[FTS_TS]`** —— 确认 FocalTech FTS 驱动在运行。
- 触控芯片 **Device ID = 0x82**（`fts_wait_tp_to_valid:TP Ready,Device ID:0x82`）。
- **触摸坐标实测范围：X 0–1599, Y 0–2175**（625 个采样点统计）→ **1600×2176 分辨率**，与 dtbo 的 `focaltech,display-coords = <0 0 0x63f 0x87f>` 完全一致。
- 屏幕物理 2176×1600（横屏），触控 1600×2176（竖屏）→ **系统靠 DRM 旋转 90°**。主线设备树里 touchscreen 节点的 size-x=1600/size-y=2176，显示侧再旋转。
- 触控随 DRM blank/unblank 事件 suspend/resume（`drm_notifier_callback`）——主线实现需挂 DRM notifier。

### 2. panel 型号：本次 dmesg 未捕捉到
- 日志里 DSI 相关只有 2 处中断注册（`DSI_0 IRQ 466`、`DSI_1 IRQ 467`），无 panel 名称/时序。
- 原因：抓取时系统已运行 2 分钟，**开机早期 panel 初始化日志被环形缓冲冲掉**；且设备反复休眠唤醒（suspend/resume）产生大量电源/SELinux 噪音。
- 全量搜索 BOE/ILI/NT355/NT365/STARED/CSOT 等 panel 厂商关键字均无命中。

### 3. 附带发现：WiFi 驱动问题（下游已知坑）
- `icnss_pm_suspend_noirq returns -11` 反复出现 —— 下游 ICNSS（QCA CLD）WiFi 驱动 suspend 崩溃。
- 主线 6.13 用 `ath10k_snoc` 替代 ICNSS，正好绕开此问题（与 4.14 源码作者的记录一致）。

## 待获取：panel 型号（最后一块拼图）

在线读取命令（root，切英文输入法逐条输）：
```bash
su
cat /sys/class/drm/card0-eDP-1/modes
cat /sys/kernel/debug/dri/0/state
getprop | grep -iE 'panel|lcd|display'
cat /proc/cmdline
```
或开机瞬间抓（重启后用 `dmesg -w` 实时刷屏截取前 30 秒的 panel 初始化行）。

若都拿不到，只能拆机看屏排线 IC 丝印。

---

## 2026-12-14 追加：进 fb 且抓不到日志的真正根因

### 现象
- `boot-s6-minimal.img`（自定义 DTB）刷入后直接回 fastboot，**ramoops/pstore 里没有任何新日志**。
- 对照：`test-mykernel-stockdtb.img`（同一内核 + 原厂 DTB）能进内核，ramoops 跑到 `timer_probe` 才卡。

### 根因
主线 `sm7150.dtsi` 的 memory 节点是空壳：
```dts
memory@80000000 { device_type = "memory"; reg = <0 0x80000000 0 0>; }; /* size = 0 */
/* 注释: We expect the bootloader to fill in the size */
```
高通 ABL 只会给**它认识的原厂 DTB** 回填内存大小，不给自定义 DTB 回填。结果内核拿到 0 字节内存，在 earlycon 初始化之前就死掉，所以完全无日志、直接回 fb。这也解释了为什么原厂 cmdline 明明带 `earlycon=msm_geni_serial` 却一个字都打不出来。

（佐证：能进内核的原厂 DTB 其 memory reg 也是 `<0 0 0 0>`，但 ramoops 里内核却正确识别到 `0x80000000-0x27b9fffff` 约 8GB —— 正是 ABL 回填的结果。）

### 修复
在 `sm7150-eebbk-h130.dts` 末尾写死真实内存，不再依赖 ABL：
```dts
&{/memory@80000000} {
    reg = <0x0 0x80000000 0x1 0xfba00000>;  /* 0x1_fba00000 = 7.93 GiB */
};
```
注意 `#size-cells=2`，8GB 的 size 必须拆成 hi/lo 两个 32-bit cell（写成 `<0 0x80000000 0 0x1fba00000>` 会被 dtc 截断成 `0xfba00000`）。

### 修复后产物
- `output/sm7150-eebbk-h130.dtb`（80KB，memory 已修正）
- `output/boot-s6-minimal.img`、`output/boot-s6.img`（均已用新 DTB 重打包）

### 下一步验证
用 `fastboot boot boot-s6-minimal.img` 临时启动：
- 若这次 ramoops 有内核日志（`Machine model: SDMMAGPIEP SoC`），说明内存修复生效，进入下一阶段排 timer/ramdisk。
- 若仍无任何日志，则问题在 ABL 拒绝 DTB 本身（而非内存），需转而对照原厂 DTB 的 header/匹配字段。

## 2026-12-14 第二次修正：改用原厂 DTB 作基底（memory 修复无效）

### 上一次修复的结果
写死 memory 大小后仍然卡 fb、且仍无任何 ramoops 日志。
结论：ABL 直接拒绝整张自定义 DTB，根本没把内核跑起来 —— 问题不在内存节点，
而在自定义 DTB 本身不被 ABL 接受。

### 决定性对照
| 镜像 | DTB | 结果 |
|---|---|---|
| test-mykernel-stockdtb.img | 397KB 原厂 SDMMAGPIEP DTB | **能进内核**（有 ramoops，卡在 timer_probe） |
| boot-s6-minimal.img（自定义DTB） | 111KB 主线编译 DTB | fb，无任何日志 |

ABL 只认它熟悉的那张原厂 DTB。因此策略改为：**以原厂 DTB 为基底，只修致命缺陷**。

### 原厂 DTB 的两个 timer 缺陷
1. `arm,armv8-timer` 中断 flags 是老式 `0xf08`（含 CPU-mask 高位），6.13 不认。
   主线要求 `<GIC_PPI 1 IRQ_TYPE_LEVEL_LOW>` = `<1 1 8>`。
   → 已把 `0xf08` 全部改成 `0x08`。
2. `arm,armv7-timer-mem` 节点引用不存在的 `interrupt-controller@b220000`，
   导致 `arch_timer: Frame missing virt irq`。主线 arch_timer 不需要它。
   → 已设 `status = "disabled"`。

### 本次产物
- `output/stock-h130-timerfixed.dtb`（397KB，原厂基底 + timer 修复，已校验）
- `output/boot-s6-minimal.img` / `boot-s6.img`（用该 DTB 重打包）

注意：原厂 DTB 用的是下游 panel compatible，6.13 内核没有对应驱动，
因此这版**即使进到 init 屏幕也不会亮**——但目的是先越过 fb、拿到新 ramoops，
确认 timer 修复后内核能走多远，再决定 panel/framebuffer 如何回填。
