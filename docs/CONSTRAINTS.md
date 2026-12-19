# Constraints — S6 6.13.7 构建质量门槛

只许收紧；放宽要登记例外（owner + 到期日）。Last reviewed: 2026-12-21.

## 一、底线
- 无密钥/凭证入库（D:\workspaces\MIGRATION-NOTES.md 的 token 不许出现在任何文档/脚本）
- 不留未实现桩/TODO 代替实现
- 不删/跳过检查来让改动通过

## 二、带数字的强制项（每条都能跑）

| 维度 | 规则 | 检查命令 | 运行时机 | 失败处理 |
|---|---|---|---|---|
| 配置唯一源 | defconfig == out/.config | `cmp -s linux-6.13/out/.config linux-6.13/arch/arm64/configs/sm7150-h130_defconfig` | 每次构建后 | 阻断 |
| 关键开关 | 6 项 =y 齐全 | `grep -c '^CONFIG_(SND_SOC_WSA881X|TOUCHSCREEN_FTS|NTFS3_FS|DRM_PANEL_SHARP_H130_WQHD|ATH10K_SNOC|QCOM_PDC)=y' ...` = 6 | 每次构建 | 阻断 |
| 脚本语法 | bash -n 0 error | `bash -n s6-mainline-613/scripts/build-s6-613.sh` | 每次编辑 | 阻断 |
| 全量构建 | 退出 0 且打印 BUILD_OK + sha256 | `bash s6-mainline-613/scripts/build-s6-613.sh <name>` | 每次改动 | 阻断 |
| 镜像尺寸 | == 67108864 bytes | `stat -c %s work/boot-s6-builtin-ufs-<name>.img` | 每次构建 | 阻断 |
| 刷机后启动 | COM4 5s 内回来；V 的 vsync > 0 且 underrun 0 | 手测（s6-com-send.ps1 -Send V） | 刷机后 | 回滚上一张 |
| 审核 | done 前过 AI 审核（AI-REVIEW.md） | 卡片 summary 里有 AI 审核: | 卡片->done 前 | 阻断 |
| 门槛脚本耗时 | ≤ 5 s | `time bash .../check-build-standard.sh` | 每次 | 记录 |

## 三、当前阈值

- 增量构建 ≤ 180 s（实测见 docs/GATES.md）
- 明文密钥 0
