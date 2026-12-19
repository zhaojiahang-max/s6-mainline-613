# DEPLOYMENT — S6 6.13.7 内核镜像刷机 / 回滚

前置: 设备 COM4 在线（mainline）或 TWRP adb 在线（adb devices 见 recovery）。
工具: `D:\UotanToolbox\Bin\platform-tools\adb.exe`、`D:\workspaces\s6-com-send.ps1`、`D:\workspaces\s6-com-full.ps1`。

## 1. 进 TWRP（设备在 mainline 时）
```powershell
powershell -File D:\workspaces\s6-com-send.ps1 -PortName COM4 -Send 'r' -Seconds 5 -OutFile D:\workspaces\s6-com-bcb.txt
# 等 5–15 s，adb devices 出现 recovery
```
（`r` = init 写 misc BCB boot-recovery → reboot → 自动进 TWRP。若 init 卡死不回：用户长按电源 ~10s。）

## 2. 刷 boot
```powershell
$adb='D:\UotanToolbox\Bin\platform-tools\adb.exe'
& $adb push D:\workspaces\s6-backup\test-s6-builtin-ufs-<name>.img /tmp/x.img
& $adb shell 'dd if=/tmp/x.img of=/dev/block/by-name/boot bs=1M; sync; sha256sum /dev/block/by-name/boot; reboot'
```
必须看到 sha256 == 本地 .img 的 sha256（3de4d885… 为 final）。

## 3. 启动验证
- 等 COM4 出现（`[System.IO.Ports.SerialPort]::GetPortNames() -contains 'COM4'`）。
- `s6-com-send.ps1 -PortName COM4 -Send 'V' -Seconds 5` → 看 encoder-0/status: intf1 vsync>0 / underrun 0。

## 4. 回滚（实测）
上一张能开的镜像都在 `D:\workspaces\s6-backup\test-s6-builtin-ufs-*.img`（final 之前可用 lpi64=0ea3b113 / lpi62=b16bc9ce）。
同第 1–2 步把旧 img dd 回 boot。**每次出新镜像前把当前能用的 sha 记在这。**
- 已知可用：final 3de4d885、lpi64 0ea3b113、lpi62 b16bc9ce。
- 回滚一次实测：见 docs/GATES.md Gate5。

## 5. 失败模式
- COM4 没回来但 adb 无：可能 init 卡 → 长按电源进 TWRP → 重刷上一张。
- 刷完 sha 不一致 → 不要 reboot，重 dd。
