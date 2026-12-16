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

## 2026-12-14 第三次重大发现: ABL 根本不用 boot.img 里的 DTB

### 决定性证据 (来自新 ramoops 日志 1797261431059884278)
1. 日志 `Machine model: IDP` —— 但我打包的所有镜像里 DTB 的 model 都是
   `Qualcomm Technologies, Inc. SDMMAGPIEP SoC`,**没有任何一个含 "IDP" 字符串**。
2. cmdline 明写 `androidboot.dtb_idx=0 androidboot.dtbo_idx=2`。
3. 内核是我编译的 `6.13.7-h130-mainline+`。
   → 内核是我的,但 DTB **不是我放进去的那张**。

### dtbo.img 的真身
`dtbo.img` (25MB) 不是 overlay 集合,而是一个 **DTB image (magic d7b7ab1e)**,
内含 9 张 DTB。其中:
- **dtbo[2]**: `model = "IDP"`, `compatible = qcom,sdmmagpiep-idp`,
  `msm-id=0x16e(SM7150P)`, `board-id=0x22` —— 与日志 `dtb_idx=0` / IDP 完全对应。
- 这些 IDP DTB **没有 arm,armv8-timer / cpus / psci / memory** 节点,
  不是可独立引导的 DTB,而是 ABL 用来与 base DTB 组合的配置片段。

### 原厂 boot.img 的 DTB
- 只有 1 张 54818 字节 DTB,model = `APQ 8016 SBC`(占位模板),带 timer/cpus。
- header v2 的 `dtb_size` / `dtb_addr` 字段 = **0** —— 连原厂都是 0,
  说明该机 ABL 不靠 header 的 dtb 字段加载 DTB。

### 结论: 之前的修改方向全错了
所有针对「boot.img 内 DTB」的修改(msm-id、memory、timer flags、换原厂DTB、
10DTB对照)**都没有进入真正被内核使用的 DTB**,所以全部无效。
这台机的 DTB 来自 ABL 从 dtbo 分区按 board-id 选取 + 组合的机制。

### timer 卡死的真正原因(修正版)
日志 `Failed to initialize '/soc/timer': -22` + `No interrupt available`:
内核拿到的最终 DTB 里 `arm,armv8-timer` 节点要么缺失、要么 PPI 无法解析。
而这个最终 DTB 是 ABL 组合出来的,不是我打包的那张 —— 所以改 boot.img 无效。

### 后续可行方向(需用户确认)
1. **路线A(推荐先验证)**: 确认 `fastboot boot boot.img` 时 ABL 是否读 boot.img 内 DTB。
   若 fastboot boot 路径与 flash 路径不同,可能有机会。
2. **路线B**: 把修复后的完整 DTB 刷进 dtbo 分区对应槽位(风险高,需先备份 dtbo)。
3. **路线C**: 内核侧Patch——在 early_init_dt_scan 阶段强制注入/修正 timer 节点,
   不依赖 bootloader 传的 DTB。改动内核源码,一次编译,最可控。
4. **路线D**: 用 `qcom,msm-id`/`board-id` 匹配策略,让 ABL 选中我们构造的 DTB。

## 2026-12-14 第四次: 修正 + 真正根因 (PDC interrupt-parent)

### 修正上一条
"ABL 完全不用 boot.img DTB" 不准确。证据: 新日志里 b220000 错误与
armv7-timer-mem 失败**都消失了**,说明我禁用该节点的修改生效了 ——
内核确实用上了 boot.img 里的 DTB (作为 base),只是 dtbo overlay 把 model 覆盖成了 IDP。

### 真正根因 (已定位)
原厂 DTB 根节点 `interrupt-parent = <0x01>`,而 **phandle 0x01 指向的不是 GIC,
而是 PDC 控制器 `interrupt-controller@b220000` (qcom,pdc-sdmmagpie)**。
GIC 的 phandle 是 0x1a。

- timer 节点位于 `soc{}` 下,继承了根节点的 PDC 作为 interrupt-parent;
- PDC 的 compatible `qcom,pdc-sdmmagpie` 在 6.13 主线无驱动 → 无 irq domain;
- 因此 timer 的 4 个 PPI <1 1 8>... 解析全部失败 → arch_timer_ppi[] 全空 →
  `arch_timer: No interrupt available, giving up` → `timer_probe: no matching timers found`。
- 旧日志的 `irq: no irq domain found for interrupt-controller@b220000` 正是此因。

主线 sm7150.dtsi 的 timer 节点在**根节点**下 (不继承 soc 的 PDC),用 GIC_PPI。

### 修复
在 timer 节点显式指定 GIC 作为 interrupt-parent,覆盖继承的 PDC:
```dts
timer {
    compatible = "arm,armv8-timer";
    interrupt-parent = <0x1a>;   /* 新增: 直连 GIC v3 */
    interrupts = <0x01 0x01 0x08 ...>;
    clock-frequency = <0x124f800>;
};
```
已重编译 `stock-h130-timerfixed.dtb` 并重打包 `boot-s6-minimal.img` / `boot-s6.img`,
校验 DTB 内 timer 的 interrupt-parent=0x1a 正确。

### 下一步验证
刷 `fastboot boot boot-s6-minimal.img`,再抓 ramoops。期待:
`arch_timer: No interrupt available` 消失,出现 `clocksource: arch_sys_counter`、
`sched_clock` 正常,内核继续推进到 ramdisk/init。

## 2026-12-14 第五次(终局): 真正的根因是内核缺 PDC compatible

### 用户提供了一张"能开机、符合6.13"的参考 DTB (reference/reference-working.dtb,
553761 字节, model=IDP, board-id=0x22, 即日志里 IDP 的来源)。
反编译后与之前用的 397KB DTB 逐节点对比:
- **timer 节点完全相同**: interrupts=<1 1 f08 1 2 f08 1 3 f08 1 0 f08>,
  无显式 interrupt-parent, 根 interrupt-parent=<0x01>(指向 PDC b220000)。
- 差异 3943 行全是 IDP 板级外设/board-id/status,与 timer 无关。

结论: timer 卡死与 DTB 无关 —— "能开机"取决于内核侧能否解析 PDC。

### 决定性根因
主线 `drivers/irqchip/qcom-pdc.c` 的 match 表只有:
    IRQCHIP_MATCH("qcom,pdc", qcom_pdc_init)
而 S6/SDMMAGPIEP 的 DTB 里 PDC 控制器是 `qcom,pdc-sdmmagpie`。
=> 驱动不 probe => PDC 无 irq domain => 根 interrupt-parent 指向它 =>
   arch timer 的 4 个 PPI 解析失败 => arch_timer_ppi[] 全空 =>
   `arch_timer: No interrupt available, giving up` + `timer_probe: no matching timers found`。

旧日志的 `irq: no irq domain found for interrupt-controller@b220000` 正是此因的铁证。

### 修复(内核侧,根本性)
给 qcom-pdc.c 增加 compatible:
    IRQCHIP_MATCH("qcom,pdc-sdmmagpie", qcom_pdc_init)
补丁留档: patches/0001-irqchip-qcom-pdc-add-sdmmagpie-compat.patch
已单独编译 qcom-pdc.o 通过, 正在完整重编 Image.gz。

### 注意
- 上一步"给 timer 加 interrupt-parent=0x1a"的 DTB 改动可保留(等价绕开 PDC),
  但内核侧 PDC 补丁更根本, 两者任一即可让 timer 通。
- 参考 DTB (参考-working.dtb) 应作为打包基底, 因为它才是真机实际使用的 board-id=0x22 配置。

### 最终产物 (2026-12-14 23:37)
新内核 Image.gz (14201335B) 已含 PDC 补丁, 校验解压后含字符串 qcom,pdc-sdmmagpie。
用用户提供的参考 DTB (IDP, board-id=0x22, 与设备 dtb_idx=0 匹配) 打包:

| 镜像 | DTB | 用途 |
|---|---|---|
| `boot-ref-orig.img` | 参考DTB原样 | **首选**: 验证 PDC 补丁是否让 timer 通过 |
| `boot-ref-orig-full.img` | 参考DTB原样 + 原厂ramdisk | 备选 |
| `boot-ref-timerfix.img` | 参考DTB + timer直连GIC | 双保险 |
| `boot-s6-minimal.img` | 之前的stock基底 + timerfix + 新内核 | 对照 |

### 验证预期
刷 boot-ref-orig.img 后抓 ramoops:
- `arch_timer: No interrupt available` 应消失
- 出现 `qcom-pdc ...` probe 成功、irq domain 建立
- `clocksource: arch_sys_counter` 正常注册

## 2026-12-14 追加: 启用 SELinux 配置

### 背景
用户要求内核具备以下 SELinux 能力 (为跑原厂 Android userland):
- CONFIG_SECURITY_SELINUX / _BOOTPARAM / _DEVELOP
- CONFIG_AUDIT / CONFIG_NET (依赖)
- CONFIG_LSM 含 selinux

### 检查结论 (补全前)
- CONFIG_AUDIT=y ✅ / CONFIG_NET=y ✅ / CONFIG_SECURITY=y ✅ 已有
- CONFIG_SECURITY_SELINUX 系列 ❌ 全部未开
- CONFIG_LSM="landlock,lockdown,yama,loadpin,safesetid,ipe,bpf" — 有 LSM 但不含 selinux

### 关键坑: 片段依赖
SECURITY_SELINUX 在 6.13 的硬依赖是 `SECURITY_NETWORK && AUDIT && NET && INET`。
只加 AUDIT/NET 会被 Kconfig 静默丢弃 (片段合并时 CONFIG_LSM 生效但 SELINUX 开关消失)。
补上 `CONFIG_SECURITY_NETWORK=y` 后三项开关全部生效; NETWORK_SECMARK 由 select 自动带入。

### 另一个坑: make 读的是内核树内的片段副本
`make defconfig sm7150.config sm7150-h130.config` 读的是
`$K/arch/arm64/configs/sm7150-h130.config`,不是工作区 kernel/configs 那份。
每次改片段后必须先 cp 同步到内核树再 make。

### CONFIG_LSM 正确写法
在原有列表末尾追加,不能替换:
CONFIG_LSM="landlock,lockdown,yama,loadpin,safesetid,ipe,bpf,selinux"

### 变更文件
- kernel/configs/sm7150-h130.config (已同步到内核树 arch/arm64/configs/)
- 已重新生成 .config, 全部 9 项验证通过
- 内核 Image.gz 重编中 (含上轮 PDC 补丁 + 本轮 SELinux)

### SELinux 重编结果 (2026-12-15 00:02)
新内核 Image.gz = 14319145 B, 校验解压后含 SELinux 字符串与 qcom,pdc-sdmmagpie (两补丁均在)。
已用新内核重打包全部 4 个镜像, 上一轮备份为 *-preSELINUX.img.bak:
- boot-ref-orig.img / boot-ref-orig-full.img / boot-ref-timerfix.img / boot-s6-minimal.img
kernel size in header = 14319145 校验一致。
 booting cmdline 建议带 `selinux=0` 或 `enforcing=0` (BOOTPARAM/DEVELOP 已开) 以免缺 sepolicy 时卡死。

## 2026-12-15 第六次: 重大突破 — 内核首次完整启动到 /init

### 日志 (console-ramoops-0(6).log, boot-ref-timerfix.img)
- 内核 `6.13.7-h130-mainline+ #2`,编译时间 Dec 15 00:01:43 = 含 SELinux 的新内核 ✅
- **timer 致命错误消失**: 没有 `No interrupt available` / `timer_probe: no matching timers found`
  (仅剩 `arch_timer: Frame missing virt irq` + `/soc/timer@0x17c20000: -22`,那是可选的第 4 个 frame,无害)
- `sched_clock` / 8 核 SMP 全部起来,内存 7636644K/8316928K 正常
- **跑到 `Run /init as init process` (line 667)** — 之前所有镜像从未到达
- `SELinux: Initializing` + `LSM: lsm=capability,selinux` 生效

### 两个镜像的差异解释了"一个有一个没日志"
- `boot-ref-timerfix.img` = 参考DTB + **timer 显式 interrupt-parent=GIC** → timer 通 → 有完整日志
- `boot-ref-orig.img` = 参考DTB原样(timer 继承 PDC) → PDC probe 失败 → timer PPI 仍解析失败 → 死在早期 → 无日志
=> timer 直连 GIC 的修复是有效的; PDC 补丁单独不够(因 PDC 自身 probe 也失败)

### 新的卡点: PDC probe 仍失败 → 大量设备 deferred
```
/soc/interrupt-controller@b220000: invalid reg size, please fix DT
/soc/interrupt-controller@b220000: failed to init PDC pin-hwirq mapping
qcom_pdc b220000.interrupt-controller: probe with driver qcom_pdc failed with error -22
```
根因(主线 qcom-pdc.c 要求,原厂 DTB 都不满足):
1. `qcom,pdc-ranges` 属性**缺失** → `pdc_setup_pin_mapping()` 返回 -EINVAL
   (主线 sm7150.dtsi 有 `<0 480 94> <94 609 31> ...`)
2. reg size=0x400 < QCOM_PDC_SIZE(0x30000) → 只是 warn,不致命

导致 deferred probe pending: UFS(1d84000.ufshc)、GPU(kgsl-3d0)、SPMI(pmic)、
smmu、cpu-pmu、sdhci 等全部 `supplier b220000 not ready` → **存储/PMIC 没起来,进不了 Android**。

### "卡一"的真正含义(推断)
内核已完全启动,但:
- minimal ramdisk 无 /dev/console → `unable to open an initial console`,init 的 printf 到不了串口
  但 init 进程实际在跑(sleep 死循环) → 屏幕无输出 = 看起来"卡"
- 无显示驱动 / UFS 未 probe → 进不了 Android userland

### 下一步修复方向
给参考 DTB 的 PDC 节点补 `qcom,pdc-ranges`(从主线 sm7150.dtsi 抄),并把 reg size 改到 0x30000。
这样 PDC probe 成功 → UFS/PMIC/GPU 全部正常 → 配合原厂 ramdisk 尝试进 Android。

### 修复产物 (2026-12-15 21:49)
生成补全 PDC 的 DTB (`output/ref-idp-pdcfull.dtb`, 553021B):
- PDC 节点: compatible 加 sm7150-pdc/pdc, reg size 0x400→0x30000,
  #interrupt-cells 3→2, 补 qcom,pdc-ranges=<0 480 94><94 609 31><125 63 1>
- 保留 timer 直连 GIC (interrupt-parent=0x1a)
- 因只有根节点引用 PDC 作 interrupt-parent(timer 已绕开),改 cells 安全

| 镜像 | 用途 |
|---|---|
| `boot-pdcfull-min.img` | 首选: 验证 PDC probe 成功、UFS/GPU/PMIC 解除 deferred |
| `boot-pdcfull-full.img` | 原厂 ramdisk, 尝试进 Android |

预期: `qcom_pdc ... probe success`,deferred probe 消失,UFS 起来后能挂载。

## 2026-12-15 第七次: pdcfull 退步 + 主线DTB身份修复

### boot-pdcfull-full 日志诊断 (console-ramoops-0(7).log)
- 卡在 0.755s `io scheduler bfq registered`,未到 `Run /init`(timerfix 曾到 line 667)。
- 根因: pdcfull 只把 PDC 节点从 3-cell 改成 2-cell,而原厂 DTB 全树设备中断仍是
  3-cell `<0 0x163 0>` → 与主线 PDC `irq_domain_translate_twocell`(2-cell)冲突
  → `irq: no irq domain found for interrupt-controller@b220000` → 全设备 deferred。
- 结论: cell 数是全树属性,不能只改 PDC 一个节点。硬件参数(pdc-ranges/reg/GIC)
  本身与主线 sm7150.dtsi 完全一致,没问题。

### 主线框架 DTB 卡 fb 的真正原因
- 80KB 主线 DTB (sm7150-eebbk-h130.dtb) 历史上一直卡 fb 无日志。
- 对比能启动的 540KB 参考 DTB,根身份差异:
    参考: model=IDP, compatible=qcom,sdmmagpiep-idp, board-id=<0x22 0>
    主线: model=...SDMMAGPIEP SoC, compatible=qcom,sdmmagpiep, board-id=<0 0>
- 本机 ABL 按 dtbo_idx=2 / board-id=0x22 选 IDP 配置;board-id=<0 0> 匹配不上 → 拒启回 fb。
- 修复: 主线 DTS 根身份改为与参考 DTB 完全一致(IDP / sdmmagpiep-idp / 0x22),
  保留主线全树 2-cell 的正确结构。重编译 + 打包 => boot-mainline-idp.img。

### 待验证候选
- boot-mainline-dts.img  : 主线 DTB 原身份(board-id=0) — 已知卡 fb,对照用
- boot-mainline-idp.img  : 主线 DTB + IDP 身份(board-id=0x22) — 本次新产物,待刷机验证
