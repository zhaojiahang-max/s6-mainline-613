# S6 源码快照 · 2026-12-21

本轮按完整内核工作树同步 GitHub 与 Gitee，不改变设备运行状态。

## 完整内核

- GitHub：<https://github.com/zhaojiahang-max/s6-linux-kernel-6.13>
- 分支：`master`
- 提交：`4a4523817d53e8f6703bcfb62752cbf301fca460`
- 与上次完整内核快照相比共 20 个文件变更，覆盖双 DSI、触控、AW1852/ASoC、APR/RPMsg、时钟、S6 DTS 和 Android 准备配置。
- `arch/arm64/kernel/s6_builtin.dtb` 是完整内核既有跟踪文件，本次与对应设备树改动一并同步；本轮没有重新编译。

Gitee 账号 `mujunzhao` 下的分片保留原内核相对路径，可按 `/home/hi/s6-gitee/assemble.sh` 的方式合并；各分片自身 README/RESTORE-INDEX 不属于内核源码。

| Gitee 分片 | 提交 |
|---|---|
| `s6-linux-core` | `d637c7380d42ea4ac01afa270e05890628e9cbfa` |
| `s6-linux-arch` | `d9d289d15be3721290f2429ed821577d9fe542cd` |
| `s6-linux-drivers-main` | `ba415f0739ff6e0f025d9fc9f3d0abc76c7a9dfa` |
| `s6-linux-drivers-gpu` | `3ebed5f5e2747d212766c249b865efb9b7ad71a0` |
| `s6-linux-amd-headers` | `9953ccaccb4d9cbee4084ae558c3761b1ab01bee` |

五个分片合并后共 87,316 个文件，与完整内核提交的 Git blob 和文件模式逐项一致，没有缺失、额外文件或重复路径。

## 工程仓快照

- `kernel/dts/sm7150-eebbk-h130.dts`、`kernel/configs/sm7150-h130_defconfig`、panel C 源码与上述完整内核相同。
- `runtime/s6dbg_init.c`：调试 ramdisk init 源码；正在运行的 #182 实际复用已验证 #177 ramdisk，不表示本轮重新生成该 ramdisk。
- `runtime/android/s6-android-first-stage.c`：尚未刷入的 Android 启动准备，包括 mainline UFS 分区别名修复。
- `runtime/scripts/`：现场使用过的全核构建及打包脚本原始快照，保留当时的主机路径、输入镜像哈希和产物目录。运行前需准备这些本地依赖，不能直接视作独立构建入口。
- 日常构建入口仍为 `scripts/build-s6-613.sh`，构建约束见 `docs/README-BUILD.md`。完整内核已包含驱动修改，历史 `patches/` 不应重复套用。
- `kernel/configs/sm7150-h130.config`、`output/` 和原有 `init` 属于历史材料；当前完整配置以 `sm7150-h130_defconfig` 为准，旧 output 不代表最新 boot。
- 仅加入上述明确列出的源文件；不上传 Wi-Fi/SSH 凭据、密钥、原始固件、userdata、分区备份或本机工作目录。

## 已运行镜像与候选的边界

当前设备最近一次现场记录为 Linux 6.13.7-h130-mainline #182，SSH 已通，尚未进入 Android 桌面。
本轮仅同步源码，没有刷写 boot、修改分区、重启设备或重新播放音频。

- 完整内核源码包含双 DSI 初始化顺序、FocalTech panel follower、AW1852 双功放、APR/RPMsg 接收就绪及音频/时钟生命周期修复。
- 最新 defconfig 包含 EROFS、NTFS3、Binder/BinderFS、FUSE、IPv6、dm-verity 等 Android 准备配置，禁用企鹅 LOGO。
- 当前源码已包含后续 Android 启动候选的配置/设备树，不能把它等同于已验证的 #182 boot。
- #182 镜像 SHA256：`e8c3a9f9f64aa37e187d19b5dd177e121c6bb9b5cc6f52da4c44c6850fd950fb`。
- Android stage1 候选已准备但未刷入；Android 16/17/18 桌面启动尚未完成。
- 2026-12-21 现场记录：Wi-Fi/SSH 60 秒检查无丢包；GPU 可枚举，Turnip 物理设备 Vulkan API 1.3.354；音频此前由用户确认双侧有音乐。
- 长期稳定性、麦克风、蓝牙耳机音频仍未验收；前后摄像头/升降、电源管理/PD/旁路供电仍未接通；当前运行环境没有 SELinux enforcing 证据。

Android stage1 未刷候选 SHA256：`39d250daf3b55a95bac85a172dd5a6ce38c193c9e62f2114256d7a32fc1e8a44`。
本轮只检查文件一致性、Git 差异和推送结果，没有进行编译或设备测试。
