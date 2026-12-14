# dtbo.img 反编译分析（步步高 S6 / P20H130）

分析对象：用户从 S6 设备 `/dev/block/by-name/dtbo` 导出、经资料库分享的 24MB `dtbo.img`。
分析时间：2026-12-12。

## 结构

`dtbo.img` 含 **9 个 FDT overlay blob**（version 17）。反编译存档在 `reference/dtbo-overlays/`（o0–o8.dts）。

| # | model | compatible | 关键内容 |
|---|---|---|---|
| 0 | — | 小 blob | 无 panel/touch |
| 1 | QRD | `qcom,sdmmagpiep-qrd` | panel 379、ST FTS 触控 |
| **2** | **IDP** | `qcom,sdmmagpiep-idp` | **board-id `<0x22 0x0>`，FocalTech 触控 + 霍尔 + 全套 panel** |
| 3 | QRD | sdmmagpiep-qrd | 同 #1 |
| 4 | IDP | `sdmmagpie-idp` | 非 P 版 |
| 5 | USBC Audio IDP | sdmmagpie-idp | 音频变体 |
| 6 | — | — | ST FTS 变体 |
| 7 | Dual Display IDP | sdmmagpie-idp | 双屏变体 |
| 8 | — | — | ST FTS 变体 |

overlay #2（board-id 0x22 = IDP）信息最全，是本分析主用。

## 确认的硬件映射（已回填 6.13 设备树）

### 触控（关键）
| 项 | 下游原值 | 主线对应 |
|---|---|---|
| 驱动 compatible | `focaltech,fts` | 主线**无此驱动**，需移植 |
| I2C 地址 | `0x38` | |
| 总线 | `qupv3_se7_i2c` = `i2c@0xa84000` | **主线 `&i2c7`**（原初稿误用 i2c2，已修正）|
| IRQ | GPIO 9, flags `0x2008` | `interrupts = <9 0x2008>` |
| RESET | GPIO 8 | `reset-gpios = <&tlmm 8 ...>` |
| 触控点数 | 10 | |
| 坐标 | `<0 0 0x63f 0x87f>` = 1600×2176（竖屏）| panel 2176×1600 为横屏旋转使用 |
| 引脚 | gpio6/gpio7, function `qup11` | I2C 数据/时钟 |

**重要对照**：主线 davinci 用 Goodix GT9889 @ i2c9，**IRQ=9、RESET=8 与 S6 完全相同**。若 S6 触控 IC 实为 Goodix 兼容，可直接复用主线 `goodix,gt9889` 驱动，省去移植 FTS。

### 霍尔传感器（翻盖/皮套检测）
| 芯片 | 兼容串 | I2C 地址 | 总线 |
|---|---|---|---|
| MXM1120 | `magnachip,mxm1120,down` / `,up` | 0x0c / 0x0f | `qupv3_se9_i2c` = `i2c@0xa8c000` = **主线 i2c9** |
| IST8801 | `isentek,ist8801-0` / `, -2` | 0x18 / 0x1b | 同上 i2c9（status=okay）|

主线无这些驱动，需新写（学习机翻盖检测专属）。

### 屏幕 panel（仍未解决）
overlay 里的 panel 全是**手机屏**，无一匹配 S6 的 12.7″ 2176×1600：
- sw43404 amoled BOE 1440×2880 / 1080×2160
- Dual Sharp WQHD、rm69298/rm69299 amoled、nt35695b FHD、Sharp qsync…
- 触控坐标 1600×2176 印证 panel 是 1600(宽)×2176(高) 的竖屏定义

**结论**：这份 dtbo 是高通 IDP 参考模板（board-id 0x22），S6 的真实 panel 定义不在此。最终确认仍需：
1. 真机 `dmesg | grep -iE 'panel|dsi'`（有 root 直接可读），或
2. 从屏幕排线 IC 丝印识别 panel 型号，或
3. 找到 S6 专属的 `dtbo`/`dtb` 定制分区（若厂商另存）

## 收获总结

- ✅ 触控：I2C7@0x38、IRQ9、RESET8 —— 已填注释并修正总线
- ✅ 霍尔：MXM1120（0x0c/0x0f）+ IST8801（0x18/0x1b）@ i2c9
- ✅ i2c 总线映射修正：触控 i2c7（原误 i2c2）
- ❌ 屏幕 panel 型号：仍需真机 dmesg / 拆机确认
