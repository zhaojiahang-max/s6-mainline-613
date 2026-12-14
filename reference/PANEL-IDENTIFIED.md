# 屏幕 Panel 已确认：Dual Sharp WQHD（决定性发现）

确认时间：2026-12-12。来源：设备 `/proc/cmdline`（root 读取）。

## cmdline 关键证据

```
msm_drm.dsi_display0=dsi_dual_sharp_wqhd_video_display
androidboot.dtbo_idx=2
androidboot.dtb_idx=8
```

- **panel = `dsi_dual_sharp_wqhd_video_display`** —— 双路 Sharp WQHD video 屏，最终确认！
- `dtbo_idx=2` → 正是已反编译的 overlay #2（IDP, board-id 0x22）
- `dtb_idx=8` → 正是 sdmmagpiep SoC DTB #8

这条证据把 boot.img / dtbo.img / dmesg 三份资料完全串联起来了。

## DRM 运行态交叉验证（`/sys/kernel/debug/dri/0/state`）

```
connector[28]: DSI-1, crtc=crtc-0
mode: "1600x2176x60"  60Hz  pclk=245222 kHz
  h: 1600 1612 1622 1654   v: 2176 2431 2437 2471
plane: size=1600x2176, format=AB24, crtc-pos=800x2176+0+0 和 +800+0
```
→ 双 DSI 各驱动半屏 800×2176，拼成 1600×2176，60Hz。与 panel 节点 `0x320×0x880`（800×2176）吻合。

## Panel 完整参数（dtbo overlay #2, fragment@11, `qcom,mdss_dsi_sharp_wqhd_video`）

| 参数 | 值 | 解析 |
|---|---|---|
| panel-name | "Dual Sharp wqhd video mode dsi panel" | |
| type | dsi_video_mode | video 模式 |
| bpp | 0x18 = 24 | RGB888 |
| traffic-mode | burst_mode | |
| lanes | 0/1/2/3 全开 | 4 lanes |
| 分辨率(每路) | 0x320×0x880 = 800×2176 | 双路 → 1600×2176 |
| 物理尺寸 | 0x93×0xc5 mm = 147×197 | 每路；整屏需按拼接收缩 |
| framerate | 0x3c = 60 | 60Hz（另支持 0x3b=59）|
| 时序 H | front 6 / back 16 / pulse 0 | |
| 时序 V | back 0x22=34 / front 0xff / pulse 6 | |
| PHY 时序 | `<0x1a0606 0x22200707 0x4020400>` | hs/rq 等 |
| reset-sequence | 1/20ms, 0/20ms, 1/20ms | |
| reset GPIO | gpio 9 | |
| TE GPIO | gpio 10 | |
| ENP/ENN GPIO | 0x40 / 0x41 | 双电源使能 |
| 背光 | pwm, period 200us, level 1–255, default 0x46 | PMIC PWM 1 (pm6150l_pwm_1) |
| 拓扑 | `<0x02 0x00 0x02>` dual_port | 双 DSI 控制器 0+1 |
| on-command | `29 01 ... 11 ... 29`（含 0x99 95 27 页切换、0x11 sleep out、0x29 display on） | 初始化序列 |
| off-command | `... 28 ... 10`（display off、sleep in） | |
| ESD | reg_read 模式，状态寄存器 0x0a/0x10d/0x10e/0x1ac | |

## 对主线 6.13 移植的意义

1. **panel 不再是未知数**：主线需新写一个 `panel-sharp-wqhd.dtsi` + 对应驱动的简单 panel（DRM `panel-simple` 或移植下游 mdss panel）。
2. **双 DSI 拼接**是难点：主线 sm7150 的 MDSS 驱动支持双 DSI，可参考 davinci 的 DSI 配置，但需要按此 panel 的 800×2176 + topology 写。
3. **坐标方向**：panel 原生 1600×2176（竖屏），设备横屏使用靠 userspace/DRM rotation。设备树里 framebuffer/simplefb 应写 1600×2176，与触控坐标一致（之前初稿写的 2176×1600 需修正！）。

## 需要修正的设备树字段

- `framebuffer` width/height：初稿写 2176×1600 → 应改为 **1600×2176**（原生 panel 方向）
- 触控 size：1600×2176（已确认，一致）
- 横屏显示由上游 compositor 旋转处理

## Linux 6.13 主线驱动框架（2026-12-12 起草，尚未真机验证）

已新增 `kernel/drivers/gpu/drm/panel/panel-sharp-h130-wqhd.c`，基于主线独立 DSI panel 驱动风格（参考 panel-sharp-lq101r1sx01 / panel-samsung-atna33xc20），关键决策：

| 项目 | 实现 |
|---|---|
| compatible | `eebbk,h130-sharp-wqhd`，仅在 master DSI0 注册一个 panel |
| 双 DSI | `qcom,dual-dsi-mode` + `qcom,master-dsi` + `qcom,sync-dual-dsi`；命令由 MSM DSI manager 镜像到从路 |
| 上报分辨率 | 整屏 **1600×2176**（非每路 800），横向时序由 MSM 均分 |
| mode/clock | `245222 kHz`，H `1600 1612 1622 1654`，V `2176 2431 2437 2471`，DRM_MODE_TYPE_PREFERRED |
| 生命周期 | prepare=供电/复位/Sleep Out(+120ms)；enable=Display On；disable=Display Off→Sleep In(+120ms)；unprepare=断电 |
| 初始化包 | 保留了下游 `00 00` 长写、`99 95 27` 进页、`11` sleep out、`29` display on、`99 00 00` 退页的真实顺序 |
| 供电/IO | `vddio-supply`=vreg_l13a_1p8；reset=PM6150L GPIO9(ACTIVE_LOW)；ENP/ENN=TLMM64/65 |
| 复位序列 | 下游 `<1 20 0 20 1 20>`，因 reset 为 ACTIVE_LOW，逻辑 `0/1/0` 对应物理 `1/0/1` |
| 背光 | 交给 `pwm-backlight`（`pwms=<&pm6150l_lpg 0 200000>`），不混入 DCS 初始化 |
| 参数源 | video burst / RGB888 / 4 lanes / MIPI_DSI_MODE_LPM 来自实测与 dtbo |

**仍未完成（真机点亮前的硬骨头）：**
1. 整包 DCS 初始化命令只迁移了页切换与 sleep/display 主命令，下游 `on-command` 中其余寄存器配置尚未逐条搬入；首点可能黑屏或需补包。
2. reset GPIO 属于 PM6150L（SPMI GPIO），主线 `PINCTRL_QCOM_SPMI_GPIO` 是否已在 6.13.7 提供并可用需确认。
3. panel TE GPIO10 使用 `mdp_vsync` function，需与 MSM DSI TE 匹配验证。
4. 完整内核尚未构建、未在真机启动；当前只做到驱动对象 + DTB 的源码级编译检查。
