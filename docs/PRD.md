# PRD — S6 6.13.7 内核构建标准化（vibecoding-delivery）

日期: 2026-12-21  Owner: 本会话(agent)  Status: 已冻结

## 1. 一句话

把步步高 S6（SM7150P）的 Linux 6.13.7 内核构建从"翻 README 手动拼命令"变成**一条命令、配置唯一源、可验证可回滚**。

## 2. 痛点（基线）

- 之前每次出镜像要手敲 7 步：dtbs → 拷 dtb → 拷进 arch/arm64/kernel/s6_builtin.dtb → touch .S → Image.gz → 手工编 init/pcmtest+cpio → pack_bootimg → sha256 → cp 到 Windows。**任何一步漏了就是另一个 image。**
- 配置来源混乱：out/.config 被 scripts/config 改过多次，arch/arm64/configs/sm7150-h130.config 只剩 70 行的旧片段。
- 没有门槛（构建/配置/Boot 的检查不成文）、没有回滚记录、没有运维（串口 init 命令）文档。

## 3. 用户与场景

| 场景 | 用户动作 |
|---|---|
| 改完驱动/dts 要出新镜像 | `bash s6-mainline-613/scripts/build-s6-613.sh <name>` 一条命令 |
| 回归 | 刷入后看 COM4 启动 + 发 V 看 vsync |
| 接手下一次会话 | 读 docs/CONSTRAINTS.md + docs/DEPLOYMENT.md + docs/OPERATIONS.md |
| 改挂了 | 看 docs/DEPLOYMENT.md 的 rollback（s6-backup 里上一张镜像）|

## 4. 成功标准（可验收）

1. `s6-mainline-613/scripts/build-s6-613.sh final` 从 defconfig 开始跑，最后输出 `BUILD_OK final` + sha256（不手工步骤）。
2. `arch/arm64/configs/sm7150-h130_defconfig` 是唯一配置源：构建后 `cmp out/.config 该文件` 一致；关键开关 =y 齐全。
3. 新镜像 64 MiB，sha256 打印并复制到 /mnt/d/workspaces/s6-backup/。
4. 刷入后：COM4 起、`V` 显示 intf1 vsync >0 / underrun 0。
5. 有 CONSTRAINTS / DEPLOYMENT / OPERATIONS / GATES 证据文件，且检查脚本能跑红。

## 5. 非目标

- 不修"显示亮灰屏 / WSA 音频不 attach"（仍是两张 open 卡，单独跟进）。
- 不改变内核程序行为（本次只动构建与文档）。
- 不做 GitHub CI（本机没网/没 runner；本地 check 脚本先当门槛）。

## 6. NFR（数字）

- 增量构建（defconfig+dtbs+Image.gz，incremental）≤ 180 s（实测填 GATE 证据）。
- check-build-standard.sh ≤ 5 s。
- 回滚：s6-backup/ 保留上一版镜像，可 dd 回去。
