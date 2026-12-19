# OPERATIONS — 日常运维 / 日志在哪 / 坏了怎么办

## 日志
- 串口: `D:\workspaces\s6-com-full.ps1 -PortName COM4 -Seconds 30 -OutFile ...`（发 'd' 取 cmdline+kmsg）
- WSL 副本: `/home/hi/s6-gitee/logs/mainline-*.clean.txt`
- 运行记录: /home/hi/s6-gitee/README.md（追加式，最后一行=最新）
- 镜像: `D:\workspaces\s6-backup\test-s6-builtin-ufs-*.img`

## 串口 init 调试命令（/init 在 initramfs 里，源码 work/s6dbg_init.c）
| 键 | 作用 |
|---|---|
| d | cmdline+model+pstore+kmsg |
| k | dmesg |
| V | DPU vsync/underrun 统计 |
| w / z / t | fb 填 白 / 黑 / 绿 |
| C / 1 / 2 / 3 | CRC |
| P / Q | pcmtest 播放（阻塞 / 后台） |
| T / E / J / K / L / X / Y / W | 时钟 / soundwire / pinctrl / core_irq / kms dump / asoc 等诊断 |
| r | 写 BCB 进 TWRP |
| b | reboot |

## 坏了怎么办（顺序）
1. COM4 还在 → 发 k 看 dmesg。
2. COM4 无 → 看 adb recovery；无 → 长按电源重启 / 进 TWRP。
3. 重刷上一张可用镜像（docs/DEPLOYMENT.md §4）。
4. 详情都写 README.md 最后几条。

## 构建
`bash /home/hi/s6-gitee/s6-mainline-613/scripts/build-s6-613.sh <name>`
检查: `bash .../scripts/check-build-standard.sh`

## 已知未决（open cards）
- 显示亮灰屏 (card-42497880…) — dispcc 修复后变亮但仍无画面
- 音频 WSA slave 不 attach (card-dae5e1de…) — wcd937x 路径 DAPM on 但没声
