# ADR-001 — 构建标准化：defconfig 快照当唯一配置源 + 本地 check 脚本当门槛

## 状态
接受（2026-12-21）

## 背景
out/.config 被 scripts/config 改过很多次，旧的 70 行 sm7150-h130.config fragment 早就不全；
构建靠 README 人工 7 步；没有门槛。

## 决定
1. arch/arm64/configs/sm7150-h130_defconfig = 当前 out/.config 的完整快照（8656 行），作为唯一配置源。
2. 一条脚本 build-s6-613.sh 做完全流程（defconfig→dtbs→内嵌 dtb→Image.gz→initramfs→pack→sha→copy）。
3. 本地 check-build-standard.sh 当门槛（≤5s），不用 GitHub CI。
4. 文档四件套：PRD / CONSTRAINTS / DEPLOYMENT / OPERATIONS + GATES 证据。

## 放弃的方案
- 继续用 sm7150-h130.config fragment + sm7150.config：要额外维护"合并后和 out/.config 一致"的隐式状态，易丢开关。
- GitHub Actions CI：本机没稳定网络/runner，CI 不能跑这台的交叉编译 + 真机刷机验证；先本地门槛。
- 让构建可复现到 bit-identical sha：内核 UTS_VERSION 嵌了时间（同一树两次 3de4d885 与 53ac679d 字节不同），不追 bit 复现。

## 后果
- defconfig 一旦和 out/.config 不一致 → check 脚本报 FAIL（已实测 FAIL→PASS）。
- 每次改配置要同时更新 defconfig；否则会被门槛拦住。
