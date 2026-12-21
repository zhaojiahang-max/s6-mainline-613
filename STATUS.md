## 2026-12-21 源码同步状态

当前设备最近一次现场记录为 Linux 6.13.7-h130-mainline #182，SSH 已通，尚未进入 Android 桌面。
本轮仅同步源码，没有刷写 boot、修改分区、重启设备或重新播放音频。

- 完整内核源码包含双 DSI 初始化顺序、FocalTech panel follower、AW1852 双功放、APR/RPMsg 接收就绪及音频/时钟生命周期修复。
- 最新 defconfig 包含 EROFS、NTFS3、Binder/BinderFS、FUSE、IPv6、dm-verity 等 Android 准备配置，禁用企鹅 LOGO。
- 当前源码已包含后续 Android 启动候选的配置/设备树，不能把它等同于已验证的 #182 boot。
- #182 镜像 SHA256：`e8c3a9f9f64aa37e187d19b5dd177e121c6bb9b5cc6f52da4c44c6850fd950fb`。
- Android stage1 候选已准备但未刷入；Android 16/17/18 桌面启动尚未完成。
- 2026-12-21 现场记录：Wi-Fi/SSH 60 秒检查无丢包；GPU 可枚举，Turnip 物理设备 Vulkan API 1.3.354；音频此前由用户确认双侧有音乐。
- 长期稳定性、麦克风、蓝牙耳机音频仍未验收；前后摄像头/升降、电源管理/PD/旁路供电仍未接通；当前运行环境没有 SELinux enforcing 证据。

完整源码与工程快照坐标、构建脚本依赖及限制见 `docs/SOURCE-SNAPSHOT-20261221.md`。

---

# S6 #182 permanent boot reflash — December 20, 2026

Updated 2026-12-20T22:14:47+08:00. Goal ACTIVE. User authorized permanent boot flashing and requires a verified backup before any other partition write. Linux 6.13.7-h130-mainline #182 is now running on the device. Android desktop is not booted; PID 1 remains /init.

Correct S6 defconfig was restored after a previous build lost CONFIG_ARCH_QCOM and dependent hardware options. The rejected kernel (SHA256 a326a144ce228da2e145f6019e40115e1c08af13f51723079aff3c62ea60f4b7) was never flashed and is retained in rejected-allcores-config-*. Corrected build used 12 jobs with ARCH=arm64 and CROSS_COMPILE=aarch64-linux-gnu-. Build-standard gate passed; embedded config matches the S6 config and embedded DTB matches generated DTB.

Permanent boot: allcores-fixed1.img, 64 MiB, SHA256 e8c3a9f9f64aa37e187d19b5dd177e121c6bb9b5cc6f52da4c44c6850fd950fb. Written to /dev/block/by-name/boot -> /dev/block/sde11 in TWRP; full SHA256 matched immediately and again after boot through SSH. Original #177 ramdisk/ABL DTB/cmdline retained. #177 rollback and its desktop copy remain intact.

Before flash, current Android boot (a38c65ac...) and TWRP recovery (c1ae3e68...) were read in full, pulled to the host, and checked against live partition hashes. Backup: C:\Users\hi\Documents\Codex\2026-12-19\new-chat\outputs\s6-bringup\before-boot-reflash-20261220-220439. Recovery hash remained unchanged after boot write. No other partition was flashed. Latest boot is D:/Desktop/S6-6.13.7-boot-latest.img, verified identical.

Runtime evidence: allcores-fixed1-serial.txt, allcores-fixed1-ssh-state.txt, allcores-fixed1-full-dmesg.txt. #182, same boot_id through serial and SSH, wlan0 192.168.1.25/24, DRM card0/renderD128, ALSA card0, EROFS/NTFS3 registered. Backlight=0. These are startup checks, not full driver or long-term stability validation. No speaker audio was replayed. Display-startup SMMU fault, Bluetooth -84 startup frames and WCD impedance warnings remain in dmesg.

HWC3 executable link corrected from -shared (entry=0, not runnable as init service) to -pie (entry=0x2e290, /system/bin/linker64). Init RC, VINTF v4 and vendor file_contexts build fragment packaged. Not deployed or runtime verified. User requests permanent integration; do not substitute a temporary mount namespace for final Android init/vendor integration. Any future partition write needs a fresh verified host backup of that partition first.

Remaining whole-device requirements and Android16/17/18 goal remain open. No remote push or credentials added.

---

# S6 persistent Bluetooth pairing checkpoint — December 20, 2026

Updated 2026-12-20T20:42:05+08:00. Goal ACTIVE; Android desktop is not booted. Device remains verified #177 clock-orphan1.img; desktop boot SHA256 bc153617be28c6a63947755656814af10108c85369093f99330f9f4cdb57c111. No image flash this phase. Failed #178 remains rejected; reverted source must be rebuilt before repackaging stale out artifacts.

Bluetooth pairing advanced: Windows passive confirmation with a temporary discoverability window held by the same process, S6 initiating via BlueZ, succeeded at 20:25:51 +08:00 (Windows BTHUSB8). Both sides paired; S6 Bonded/Trusted=yes, Windows Remembered/Authenticated=true. Corrected numeric-confirmation method 2->3. Earlier Windows-initiated authentication31/1244 failures and first listener1460 timeout retained; no claim of a complete root-cause fix. Security policy/encryption/key lengths/address unchanged.

Persistent keys bound from data (0700 directories/0600 record, F2FS nosuid,nodev,noexec). Startup helper now explicitly enables connectable; SHA2565c72d6011719e1dcf0b7cd9a3dd1a2a5dc725524ac81d776a9b4cc5045bc57d8. Service restart preserved pairing. One normal whole-device reboot changed boot_id57af1c71-5ecb-49ac-a0ee-3e161ac1443a ->11dd38f7-2f00-4361-a431-270816e3c84e; COM4/Wi-Fi/SSH returned, #177 intact. After manual helper start, stored pairing reauthenticated and enabled AES-CCM without re-pairing. Limited restart evidence, not long-term stability; boot automatic startup still disabled.

Audio NOT usable/stable. Windows A2DP Sink node Started but KS SRC/SNK interfaces Disabled. Encrypted link reached remote L2CAP PSM25 refusal (not supported), no active PipeWire Bluetooth device/stream. Targeted Windows node restart denied by OS permissions despite pnputil exit0. AudioPlaybackConnection explicit-interface attempts STA/MTA threw InvalidCastException; receiver not opened. FreeBuds6i, actual codecs/PCM, audio quality/latency and long-duration reconnect unverified; AAC absent, WirePlumber warnings remain. No speaker playback or microphone capture this phase.

Backlight initially reset to50 after first serial blank; manually re-blanked and final0. Native real win/sda13 readonly mount restored /mnt/s6-win. Download logger continues. No raw btmon/key export. Report20261220-蓝牙持久配对验证.md and bt-listen5/reconnect6/audio7/persist8/audio9/persist10/audio11 evidence. Wi-Fi long-term stability, display SMMU fault, pstore retention, enforcing SELinux, microphone/Dolby, cameras/lift, charger/PD/bypass, Android16 desktop/17/18 remain unfinished. Prior statuses below are history.

---

# S6 #177 rollback and Bluetooth authentication checkpoint — December 20, 2026

Updated 2026-12-20T20:15:37+08:00. Goal ACTIVE; Android desktop is not booted. Current device is Linux 6.13.7-h130-mainline #177, clock-orphan1.img, full boot readback and desktop D:/Desktop/S6-6.13.7-boot-177-clock-fixed.img SHA256 bc153617be28c6a63947755656814af10108c85369093f99330f9f4cdb57c111. COM4/SSH recovered after rollback. Backlight verified 0.

#177 uses the cited upstream orphan-clock reparent v3 proposal (not claimed merged). Clock KUnit: 84 passed, 4 skipped, 88 total; original DSI clock WARNs and early PLL lock error disappeared on hardware. Display-startup SMMU fault remains. #178 smmu-display1 identity-domain experiment failed boot, user reported repeated reboots; exact source change reverted and #177 restored with full readback. TWRP pstore empty, exact failure cause unproven. Failed image retained; out directory still has #178 build artifacts and must be rebuilt from reverted source before packaging.

Bluetooth NOT stable/usable. Earlier Windows pairing, encrypted ACL and A2DP transport registration were observed, but pairing failed after reboot. Current Windows/S6 not paired and no audio transport. BlueZ/PipeWire private runtime and persistent key bind mount installed, manual startup only; cross-boot key persistence unverified. Corrected Windows confirmation callback method mismatch (2 versus actual 3). One verification attempt now invokes callback but confirmation response is 31 and final authentication result 1244; S6 Simple Pairing Complete status 0x05. No weakening of security settings. Windows BTHUSB 16/37 failures and earlier event18 key-storage warning retained, root cause unproven. Raw btmon stays private; only filtered events may be exported.

FreeBuds6i, actual SBC/LDAC negotiation, PCM audio, end-to-end latency and reconnection/long-duration stability remain unverified; AAC absent. WirePlumber warnings remain. Wi-Fi prior #176 300s:7/299 ping loss,300/300 SSH heartbeats,30/30 hash echoes; not long-term stability. Prior confirmed stereo music retained without replay. Dolby, dual-mic correctness, camera/lift, charger/fuel gauge/PD/bypass, SELinux enforcing, pstore retention and Android desktop remain open. Real NTFS is sda13 (readonly test); Download is sda14 userdata. Logging continues to internal Download.

Report: outputs/s6-bringup/20261220-蓝牙配对与内核回退进展.md. Evidence bt-callback3-*, clock-orphan1-*, 177-rollback-full-dmesg.txt and smmu-display1-FAILED.md. No remote push or goal completion. Prior statuses below are history.

---

# S6 display memory reservation and connectivity checkpoint — December 20, 2026

Goal ACTIVE. Current #176 splash-reserve1.img (64MiB, SHA256 d34d2bf836baa66a4c3b924321632b07e9416ed8ba5e1e10fcf2af4a4aec1776); full boot readback and desktop D:/Desktop/S6-6.13.7-boot-176-splash-reserve.img match. #174/#175 rollback retained. Android desktop is not booted.

Reserved exact stock 23MiB cont_splash at0x9c000000 with no-map; #175 had it in ordinary System RAM and simplefb failed. #176 confirms reserved range, successful simplefb registration and native msmdrmfb takeover. simplefb mapping WARN gone; four DSI clock WARNs remain. Orphan reparenting/parent enable error path identified, generic clock core unchanged. Genuine display-startup SMMU fault IOVA0/SID0x800 remains separate and unresolved.

Wi-Fi init now prefers valid factory wlan_mac.bin and derives a device-specific locally administered address from SoC/UFS IDs only when ath10k reports random fallback. No persist write or machine-specific public DTS address. Read-only derivation on #174, startup #175/#176 agree on8a:63:26:e4:f8:f1; #175/#176 DHCP192.168.1.25. ssh s6 strict existing-host-key verification retained. Fixed identity does not establish radio stability. #175 120s lost12/120 pings, heartbeats120/120, echoes11/11; #176 300s lost7/299, heartbeats300/300, echoes30/30. Limited test results, no causal A/B claim.

#174 manual BT setup and three power/LE scan cycles passed with no new HCI timeout or RX/TX error. Earlier failed #173 reset/dump evidence remains; pairing/link/audio and cross-boot stability unverified, automatic startup still disabled. #176 Android GLES/Vulkan/AHB30s24 rounds passed. Final source hashes snapshot retained. Native Android composer/desktop, enforcing SELinux and Android17/18 remain open.

#176 real win NTFS sda13 readonly mounted at/mnt/s6-win; no real-volume writes. Download logging continues; pstore retention remains failed. Backlight0, no speaker replay, no new microphone test. Cameras/lift, charger/fuel gauge/PD/bypass, Dolby and full driver stability remain unfinished. Report20261220-显示内存与无线地址修正.md contains evidence and scope. Prior statuses below are history.

---

# S6 stability and Download logging checkpoint — December 20, 2026

Goal ACTIVE. Current device Linux 6.13.7-h130-mainline #174 / storage-logs2.img, 64 MiB, SHA256 957965881651c621b31ad2dd05f8457c2573ae3e53e6521e8ace4080d4d094cc. Full boot readback matched; desktop D:/Desktop/S6-6.13.7-boot-174-storage-logs.img matches. #172 erofs1 desktop rollback retained. Android desktop is not booted.

New CONFIG_F2FS_FS_SECURITY and system DMA heap enabled. Real userdata is mounted and Download/S6-logs/boot-<boot_id> logs update every 60 seconds; ownership1023:1023, mode660 and media_rw_data_file xattr verified. Earlier boot directories and original user-supplied #172 ramoops file persist. pstore backend registers, but both default cold reboot and explicitly requested warm reboot lost the test markers; cross-reboot retention remains unresolved. No panic was triggered. Current dmesg still has simplefb mapping and DSI PLL/clock WARNs.

GLES/EGL real Android loader, pbuffer and AHardwareBuffer shader readback passed. #172 GPU/Vulkan loop passed 300s/240 rounds; #173 real system DMA heap regression passed 30s/24 rounds. HAL SHA256 remains99b08185d0b381803d10ecf59ec6bbb3bea5410eab222d8f5354178ca3f3c4d9. No desktop/composer/CTS or long-duration proof. SELinux remains permissive; loaded diagnostic policy is lost on reboot. F2FS xattr support does not establish enforcing.

Wi-Fi is NOT stable: prior five-minute rounds lost124/299 and136/298 pings, many2MiB echoes timed out although SSH heartbeats survived. #173 after reboot improved to6/6 echo hashes and60/60 heartbeats over60s, still lost2/60 pings. Power-save off did not solve the earlier issue. WLAN MAC is still randomized; current DHCP192.168.1.24, ssh s6 updated with strict existing host-key checks. No causal A/B claim.

Microphone5x4s capture completed and mixer restoration passed, but channel0 statistics are suspiciously static; dual-mic functionality unconfirmed. No raw recordings retained and no speaker playback this phase; previous user-confirmed stereo music retained as limited evidence. No Dolby implementation found. NTFS3 temporary-image30-round full readback/remount passed. After the user pointed out the real partition, #174 mounted /dev/sda13 PARTNAME=win (83.0GiB) readonly at /mnt/s6-win; directory traversal and three existing files' complete SHA256 before/after unmount-remount matched. Real-volume writes and long-duration stability remain untested; readonly mount retained. Report20261220-NTFS真实分区检查.md.

Dedicated128MiB FAT32 USB image exported as S6SHARE, Windows1MiB write/readback and device readonly re-mount hash matched. #174 reconnect readback matched, safely ejected then export off; ACM protocol restored, backlight0. Failure rollback solidified; no exhaustive fault injection. Image path /data/media/0/Download/S6-share.img; command /usr/sbin/s6-usb-storage on|off|status. Reaper unified and per-channel capture diagnostic included.

Bluetooth saved Android adapter address once allowed power-on, but repeated initialization now has HCI reset timeout/QCA firmware dump and power-on failures. Automatic startup was removed; standalone prototype is not production readiness. Pairing/connection/audio unverified. Camera/lift has no video/media device; charger/fuel-gauge/power_supply, PD and battery bypass remain absent. No guessed power-register writes.

Reports: outputs/s6-bringup/20261220-稳定性与日志检查.md and20261220-pstore日志分析.md. Sources storage-logs2-sources; graphics package updated with GLES and success/failure scope. Prior statuses below are history. All unresolved driver and Android16/17/18 integration work remains. No remote push, independent review, done transition or goal completion.

---

# S6 Android services and GPU buffer interop checkpoint — December 20, 2026

Goal ACTIVE. Device remains Linux 6.13.7-h130-mainline #172 / erofs1.img, SHA256 29006e96142a06e54d1fe27b8ac6fe17896168989524ee4510a0b40af90cc3b2. Desktop copy D:/Desktop/S6-6.13.7-boot-172-erofs.img matches. Android desktop is not booted; no kernel flash or Android partition writes in this graphics phase.

Final evidence android16-service-stack5.txt and android16-service-image2.txt supersedes the earlier pending/disabled service observations below. Actual Android16 servicemanager and hwservicemanager publish ready=true with the GSI's embedded system_ext/product mounted at their normal paths. Real Binder allocator V2, mapper5 cross-process import, metadata/reserved-region bidirectional sharing pass. Negative reservedSize/count and bounded 128-byte names checked through Binder. Preserved minigbm reserved and count patches.

Vulkan DMA-BUF and AHardwareBuffer BLOB each produce 4096 correct results. 127x65 RGBA AHardwareBuffer -> VkImage -> GPU clear -> CPU readback passes all 8255 pixels with FOREIGN ownership transfer. Turnip Android HAL remains unchanged: 99b08185d0b381803d10ecf59ec6bbb3bea5410eab222d8f5354178ca3f3c4d9. DMA-BUF diagnostic now uses the actual pixel FD size, excluding separate metadata FD allocation; no GPU workaround.

Real Android16 platform/system_ext/product and Android11 vendor CIL compiled and loaded using init's flags. SELinux stays permissive; Android process domains/enforcing not verified. Loaded policy persists until reboot, though selinuxfs is mounted only in the private diagnostic namespace. Input/policy archive SHA256 0f9f71f89e59994d14f97efad41628a08a3fbd39245f5abc483808b84bcb5104, 14 files. Kernel warns about policy capability 12. Temporary root-only lifecycle property bridge and permissive sphal links are diagnostics, not production Android init/security configuration.

Package regenerated and SHA256SUMS checked. Report outputs/s6-bringup/20261220-Android分配器服务与图形缓冲GPU互通.md; package ANDROID-SERVICES.md retains scope, failures and source limitations. Some dependencies are branch archives with hashes rather than pinned commits; platform C++ ABI adaptation/common V7 have limited verification.

Next: GLES/EGL, DRM composer, SurfaceFlinger and production init/VINTF/security integration. UBWC/GPU-only/video buffers, sync-FD across components, ARM32, CTS, long-duration graphics and whole-device stability remain unverified. Android17/18 have no runtime evidence. Services/checkers exited, backlight=0, source mounts retained read-only. Audio untouched. No goal/card completion, independent review or push. All prior whole-device open items remain.

Earlier status follows as history.

---

# S6 Android mapper/allocator checkpoint — December 20, 2026

Goal ACTIVE. Device still runs Linux 6.13.7-h130-mainline #172 / erofs1.img (SHA256 29006e96142a06e54d1fe27b8ac6fe17896168989524ee4510a0b40af90cc3b2), with built-in EROFS already verified. No kernel flash or Android partition write in this graphics phase; Android desktop is not booted.

New minigbm MSM/gralloc0/mapper5/allocator AIDL V2 binaries built. Allocator direct-object allocation, mapper import/CPU access/free and exec+SCM_RIGHTS cross-process sharing passed: 127x65 RGBA8888, 8255 pixels with zero mismatches, bidirectional metadata and 4096-byte reserved region. Fixed allocator reservedSize propagation/bounded name reading and mapper getReservedRegion outputs; patch and evidence retained. This does not validate allocator Binder service, UBWC, AHardwareBuffer, or Vulkan buffer import.

Original Android Vulkan loader compute still passes with new gralloc0 environment: Adreno618 API1.3.354, 4096 results with zero mismatches. New DMA-BUF diagnostic instead waits for hwservicemanager.ready during device-extension enumeration and was terminated by the 35-second limit. No GPU hardware-hang or unsupported-extension conclusion is established. Latest s6-gralloc-check includes this unfinished stage; earlier CPU-only pass remains separately logged.

Next: trace the actual service dependency, bring up genuine Android service/property environment, validate Binder allocator and Vulkan import, then composer/SurfaceFlinger/desktop. C++ ABI header adaptation and unfrozen common V7 interface have only limited runtime validation; some dependency archives were fetched by branch and are hashed rather than commit-pinned. Temporary permissive sphal links are diagnostic only.

Report: outputs/s6-bringup/20261220-Android图形缓冲适配进展.md. Package README/MINIGBM-STATUS.md, reproduce, manifests, evidence and SHA256SUMS updated. Read-only Android source mounts retained; namespace test exited, no checker/service process remains, backlight=0. Audio untouched. Self-review only, no independent review, no board/goal completion or remote push. Previous full-device open items remain.

Earlier status follows as history.

---

# S6 EROFS built in — December 20, 2026

Goal ACTIVE: stable Linux6.13.7/drivers on public Snapdragon730G S6, preparing for Android16/17/18. Current image erofs1.img / #172, 64MiB, SHA256 29006e96142a06e54d1fe27b8ac6fe17896168989524ee4510a0b40af90cc3b2. Full boot flash readback matched. Rollback capture-screen3.img/#171 retained (ad33978f39454f74cfc68911194bb5ff07bd68eb7e9f7296670ef03d4f328448).

EROFS was disabled; now CONFIG_EROFS_FS=y with XATTR/POSIX_ACL/SECURITY/BACKED_BY_FILE and LZ4/microLZMA/DEFLATE/Zstd decompression. defconfig and out/.config match; standard build and package checks passed. No EROFS source change. Plain/LZ4/microLZMA/DEFLATE images mounted on #172, all file SHA256 matched; executable mode, ownership, symlink, user xattr, SELinux security label, mmap-vs-pread contents and EROFS write denial passed. Zstd runtime, nontrivial ACL and direct file-backed mounts not separately tested. This does not establish Android boot or sustained I/O stability.

COM4 restored; display vsync1206/underrun0 before blanking; screen now off, logo disabled, boot log still bounded to300s. S6 card0 registered; no audio playback/capture this round. Wi-Fi autojoined at192.168.1.20; Windows ssh s6 updated with strict existing-host-key verification. Temporary EROFS mounts removed. Existing Android-native Vulkan HAL/package retained, and mapper/allocator work remains pending. Other full-device open items remain.

Report: outputs/s6-bringup/20261220-EROFS内置支持.md. Evidence: erofs1-device-validation.txt, erofs1-build.txt, erofs1-flash-readback.txt. Source snapshot: erofs1-sources; fixtures: erofs-fixtures. Self-review only; no independent review, no board/goal completion, no remote push.

Earlier status follows as history.

---

# S6 Android-native Vulkan and Android 16/17/18 preparation — December 20, 2026

Goal ACTIVE: stable Linux 6.13.7 and drivers on the public Snapdragon 730G S6, preparing for Android 16, 17, and 18. Current device remains capture-screen3.img / #171 (ad33978f39454f74cfc68911194bb5ff07bd68eb7e9f7296670ef03d4f328448); no kernel rebuild or partition flash this round. Android desktop is not booted.

New verified result: native Android ARM64/Bionic Mesa Turnip 26.1.6 / MSM DRM HAL, compiled with NDK r28c API35. Actual installed Android16 GSI runtime and system libvulkan loaded the HMI HAL in a temporary mount namespace; GPU Adreno618 API1.3.354; Vulkan1.3 synchronization2/maintenance4 compute, all 4096 results matched. Final vulkan.default.so SHA256 99b08185d0b381803d10ecf59ec6bbb3bea5410eab222d8f5354178ca3f3c4d9 matched device. No advertised API override, no source capability patch, no runtime compiler stub libraries shipped. This is not CTS or complete graphics-stack validation.

Actual super/system metadata inspected anew; Android16 SDK36 confirmed. Four-extent system and other logical partitions mapped read-only; runtime APEX mounted read-only. Android Bionic/Toybox ran; SurfaceFlinger dependencies resolved, service not started. Android property bootstrap and sphal namespace were required for real system Vulkan loader selection. Temporary mounts and all read-only mappings released at end; screen off, audio untouched, SSH connected.

Package: outputs/s6-bringup/android16-graphics/README.md (HAL, source/build manifests, tools, hashes). Report: outputs/s6-bringup/20261220-Android原生Vulkan与后续系统准备.md. Evidence: android16-system-loader-compute4.txt and android16-final-device-state.txt. Self-review only; independent review not executed; no done transition.

Remaining: mapper/allocator and DRM composer (actual gralloc warning remains), Android init/partition/permission integration, SurfaceFlinger/desktop, GLES and ARM32, CTS and sustained stability. No Android17/18 image or runtime evidence; do not infer compatibility from Android16. Prior driver/device open items remain, including camera/lift, battery/charging, Bluetooth, recovery/suspend/cold boot and external NTFS. Boot-time IOMMU warning remains in dmesg. No remote push or credentials added.

Earlier status follows as history.

---

# S6 current status — capture-screen3, December 20, 2026

Goal ACTIVE. Device runs Linux 6.13.7-h130-mainline #171 in the diagnostic initramfs, NOT the Android desktop. Current image capture-screen3.img is 64 MiB; SHA256 ad33978f39454f74cfc68911194bb5ff07bd68eb7e9f7296670ef03d4f328448. Build/config/package checks and full boot flash readback passed. Prior capture-screen2.img (b1e84d75b88d0de156ebbbf68c408eef572c47891eec83704f063b9270936a9a) retained.

Android16 GSI confirmed at D:/workspaces/6.13/system.img (SDK36); Android init/partition mounting and matching graphics/audio HAL integration remain unfinished. Prior Android16 on 4.14 is historical evidence only. No system/vendor/data rewrite this round.

User confirmed visible boot text on #170; automatic display/touch powerdown at about 304 seconds verified. #171 retains the 300-second cap and was manually blanked after checks; logo disabled. Vulkan GPU API 1.3.354 enumerated on #170, previous #167 Vulkan1.3 compute checked 4096 results with zero mismatches; same userspace package retained. Linux glibc package is not an Android HAL or full CTS certification.

WCD dual-AMIC backend/routes/port mapping added. Fixed TX macro multichannel bookkeeping and mute coverage after a real failed mixer restore. Two successive #171 two-second 48kHz stereo capture runs returned 384000 bytes each and restored all saved mixer values. No recording retained; human speech and physical dual-mic quality remain unverified. SoundWire read-valid mismatch and q6asm stop-response warning remain. Speakers previously confirmed by user; no playback this round. Dolby components not found or installed.

Wi-Fi/SSH autostart works on #171 at 192.168.1.19; Windows ssh s6 updated with strict verification of the existing host key. DHCP address changed across boots; stable addressing/long-term validation remain open. Screen off and capture closed at end. Real serial USB unplug/replug validation outstanding.

Report: outputs/s6-bringup/20261220-Android16启动状态与录音链路.md. Source snapshot: outputs/s6-bringup/capture-screen3-sources. Self-review only; no independent-agent review or done transition. Camera/lift, battery/charging, Bluetooth, ADSP recovery, external NTFS sustained I/O, Android integration and whole-device stability remain open. No remote push.

Earlier status follows as history.

---

# WCD937x lifecycle cleanup — December 20, 2026

Whole-device goal remains ACTIVE. Current Linux 6.13.7-h130-mainline #166 image wcd-lifecycle1-dark.img, 64 MiB, SHA256 7a02221d964c5f96384f0f8be4da20e049bec6fc1ef5b5751b0cc359f94c0c11. Boot full readback matched; boot ID 0518ebbb-430b-46d1-9f53-4998f4aedd1e. Rollback #165 apr-rxready2-dark.img remains available (9f3cc36ed7fba0487216b800519eff77b132236ce9a9dd8d2673e33294d9c36f).

Only new kernel change: WCD937x watchdog managed IRQs now use devm_free_irq on codec removal; failed requests and later probe failures unwind acquired IRQs and clsh_info. APR RX readiness fix retained. Build gate passed; checkpatch 0 errors/0 checks, one missing commit-description metadata warning. Existing init format-truncation build warnings remain.

Single #166 whole-device boot registered S6 card0. Three card driver unbind/rebind rounds released and rebuilt IRQ actions/card successfully. Five idle codec runtime PM on/auto cycles reached active/suspended, slaves resumed; controls restored to auto. No PCM opened, mixer changed, or audio played. These results do NOT establish ADSP-only recovery, full audio stability, cold boot, or whole-system suspend. Previous #164 ADSP-only fatal/-16 failure stays unresolved; no new ADSP stop/start was attempted. Self-review only, independent AI gate not executed, no done transition.

Final state: S6 card0 registered, both PCM status files closed, ADSP/wireless domains running, backlight target/actual=0, logo disabled, touch suspended=1 irq_disabled=1 follower=1, codec/slaves suspended auto, no loaded external modules, tainted=512 from existing startup WARNs. Tracefs reads in final snapshot failed because that path was not mounted; this is not an observed tracing-state result.

Wi-Fi reconnect first timed out in SCANNING; DHCP returned 0 but no lease/gateway. Later logs show completed key exchanges interleaved with handshake timeout, beacon loss and disconnects. Final snapshot in 4WAY_HANDSHAKE, no IP/default route, DHCP_NO_GATEWAY; Wi-Fi is NOT restored/stable. Bluetooth DOWN RAW, no new address/profile validation. Credentials excluded. S6 has no cellular baseband.

Open: ADSP single-domain teardown/recovery; Wi-Fi; Bluetooth address/connections; display/clock/IOMMU WARNs; battery/charging; camera/lift; real multitouch resume; external NTFS sustained I/O; cold boot/system suspend/long-term stability; PID1 orphan reaping. Report: outputs/s6-bringup/20261220-WCD937x资源清理与空闲恢复.md. Snapshot: outputs/s6-checkpoint-wcd-lifecycle-20261220. Prior sealed snapshots and original delivery final.img unchanged; no remote push.

Earlier status follows as history.

---

# APR receive readiness fixes soundcard startup — December 20, 2026

Whole-device goal remains ACTIVE. Current image: apr-rxready2-dark.img, Linux 6.13.7-h130-mainline #165, 64 MiB, SHA256 9f3cc36ed7fba0487216b800519eff77b132236ce9a9dd8d2673e33294d9c36f; full boot readback matches. Four unique whole-device boots register S6 card0. Final patch initializes APR callback state, announces RX readiness, then probes child services; RPMSG avoids duplicate announcement. #163 parent async failed and is reverted. #162 remains a rollback image.

Existing tracepoints show successful ADSP mailbox register writes despite stalled queues in #162/#163. #164 early RX preparation restores APR replies/rx_done, and #165 queue samples show ADSP TX4592/4592 RX7856/7856. No pointer/firmware/mailbox-bit changes or readiness-timeout bypass. No PCM/mixer/audio playback was performed. Audio stability is not proven.

Separate unresolved failure: ADSP-only stop/restart after card registration on #164 triggered DSP fatal plus WCD/codec -16; APR recovered but the soundcard did not rebuild. Do not repeat that operation as a generic diagnostic; current capture script refuses it when card is present. Full-device warm boot restores registration. Cold boot and long-term audio/error recovery remain unverified.

Current boot 11524349-6eb0-4aba-8f65-065a739f00f0: backlight=0, logo disabled, touch suspended=1 irq_disabled=1 follower=1; ADSP/wireless domains running, S6 card0 registered. No loaded external modules, tainted=512 from existing WARNs, external taint cleared. Tracing/events disabled, no instances. Wi-Fi connected at 192.168.1.15 with DNS success but gateway/external pings 2/5 each; earlier candidate DHCP_NO_GATEWAY retained. Bluetooth scan regression observed 25 nonzero distinct addresses; after final reboot controller DOWN RAW pending runtime address. No credentials embedded.

IOMMU/DSI/clock WARNs, Bluetooth -84/address/connection, battery/charging, camera/lift, real touch recovery, external NTFS sustained I/O, full suspend/cold boot/long-term validation and debug PID1 zombie reaping remain open. S6 has no cellular baseband. Report: outputs/s6-bringup/20261220-APR接收准备顺序与声卡启动恢复.md. Snapshot: outputs/s6-checkpoint-apr-rxready-20261220. Self-review only; independent AI gate not completed. Original final.img unchanged; no remote push.

Earlier status follows as history.

---

# Bluetooth diagnostic progress — December 20, 2026

Whole-device goal remains ACTIVE. Current installed image: bluetooth2-dark.img, Linux 6.13.7-h130-mainline #162, 64 MiB, SHA256 de1cd7c74e5361028a32ccea2786b9a8295cbe1aa08b665932b6d4c72fa9c5cd; full boot readback matches. #161 failed at a missing UART alias; #162 fixes it. #160 and #152 remain available for rollback. Original delivery final.img is untouched.

WCN3990 UART3, stock-mapped rails and standard firmware initialize hci0. With a temporary local address, LE scans observe 39 nonzero distinct addresses and BR/EDR inquiry one; a second warm boot repeats LE discovery. Short simultaneous LE scan/gateway ping observes 36 addresses and 10/10 responses. This is diagnostic progress, not stable Bluetooth completion: no factory address source/auto initialization, no pairing/profile/wake test; startup -84 and zero-address reports remain unexplained. Controller is powered off at handoff.

Wi-Fi remains unstable: first #162 gateway/external pings 1/5 and 2/5; later gateway 10/10; after warm reboot 3/5 and 4/5, DNS successful, current IP 192.168.1.13. Initial association timeout and later reason=15 disconnect are retained. No AP comparison or sustained-stability fix is claimed.

ADSP LCX/LMX/XO runtime holding on #160 did not restore communication. After a normal ADSP restart while held, TX tail/head 864/3392 remained stuck; earliest pending packet now APR TX_DATA (20 bytes), so the earlier QMI response is not an established sole trigger. Module resources auto-released/unloaded. Mailbox return values remain unmeasured. Current ADSP/wireless domains run but no soundcards. No PCM/mixer/audio test was performed.

Current boot dbaadd27-726f-4384-9815-a89f48fbba78: backlight=0, touch suspended=1 irq_disabled=1 follower=1, no loaded modules, tainted=512 from boot WARNs, external-module taint cleared. Tracer=nop, tracing_on/events=0, no instances. Persist unmounted; Wi-Fi config file absent; no live diagnostic scanners/servers. A dead timeout zombie under debug PID1 remains a process-reaping limitation.

Battery/charging was investigated only: factory profiles are 8020 mAh/4.4 V, thermistor 10 kOhm beta3440, distinct from 100/47/150 kOhm ID resistors. QG/ADC/SDAM remain modules, QG disabled; no battery/charger success claim. Existing IOMMU/DSI/clock WARNs, real touch recovery, camera/lift, external NTFS sustained I/O, cold boot, full suspend and long-term validation remain open. S6 has no cellular baseband.

Report: outputs/s6-bringup/20261220-蓝牙初始化扫描与ADSP电源对照.md. Increment: outputs/s6-diagnostic-bluetooth-adsp-20261220. Self-review recorded; independent AI gate not completed. Pending user-assisted checks remain pending; no repeated requests or inferred approval.

Earlier status follows as history.

---

# Wi-Fi/ADSP diagnostic baseline restored — December 20, 2026

Current device: baseline-resume1-dark.img, Linux 6.13.7-h130-mainline build #160, SHA256 b24cc354985411ece9e7ffccd08dc0bb8b5256303932a119be87cfd619da70e2; full boot readback matches. APR/AFE experiments are reverted; checkpoint kernel-files and init source match #152. Generated Image.gz and initramfs now belong to #160. Original delivery final.img remains unchanged.

Backlight target/actual=0, touch suspended=1 irq_disabled=1 follower=1; ADSP and wireless shared-firmware domain running. Wi-Fi reconnected after diagnostic cleanup at 192.168.1.11, DHCP and DNS pass; latest gateway/external IP ping 5/5 each, earlier gateway ping 3/5 retained as instability evidence. Wireless stability is NOT solved. Earlier on unchanged #152 four 1 MiB uploads succeeded at 0.688–0.911 Mbit/s with TCP retransmissions. Verified TCP headers show no zero receive window, but are not over-the-air capture.

Still no soundcards: q6afe waits for ADSP readiness. #154/#155 and new #156–#159 diagnostics did not fix registration. A verified 272/272-event GLINK trace shows version/channel handshake and remote APR intents, followed by host 20-byte queries with no APR response/rx_done in the capture window. EBUSY later is a symptom, not an established root cause. Mapper module, old-board and panel-power comparisons are finite samples; no causal fix is claimed. No PCM was opened, no mixer was changed and no audio was played.

Read-only descriptor snapshots additionally show ADSP TX tail=608, head=6120 (5512 bytes pending), RX empty, unchanged from uptime ~590 to ~738 s; wireless-domain queues are empty. The first pending packet is a QRTR/QMI GET_DOMAIN_LIST response (msg 0x21), not an APR packet. Factory ADSP service-domain metadata and mailbox offset match the inspected mainline definitions. No root cause or fix is claimed. External snapshot modules were unloaded and a normal warm reboot performed; current boot ID e014f467-90ac-4ea4-9464-94cee07ddaca, no loaded modules, tainted=512 due existing boot WARN (not zero, external-module taint cleared).

Tracing and temporary transfers/HTTP server cleaned up. New report: outputs/s6-bringup/20261220-WiFi波动与ADSP启动对照.md. Snapshot: outputs/s6-diagnostic-adsp-wifi-20261220. User assistance for full shutdown/manual power-on, close-router/other-AP/confirmed 5 GHz and real touch recovery remains pending. Camera/lift, Bluetooth, battery/charging, external NTFS sustained I/O, full suspend and long-term stability remain unfinished. S6 has no cellular baseband. Whole-device goal remains ACTIVE. No independent AI gate or remote push claimed.

Earlier snapshots follow as history.

---

# Wi-Fi diagnostic and rollback — December 20, 2026

Current device is restored to touch-panel3-dark.img, Linux 6.13.7 build #152, SHA256 337c50115dedd32bbeccaf3da74b4d97fe742d38ef9d23b8d312fca2bd5e8fcb; full boot readback matches. Wi-Fi reconnected at 192.168.1.9, gateway/external IP 5/5 each and DNS rc=0. Backlight=0; touch suspended=1 and irq_disabled=1. No audio playback was performed.

Sustained Wi-Fi upload is still failing. Power-save off, A-MSDU limiting, disabling both aggregations, and factory-voltage candidate #153 did not solve it. Temporary aggregation/power-save settings were restored. Candidate #153 (d11f3d53e45266b212e799c7951eb2c8075c1f3968500a8f2a1a50ccfbbde4e7) is retained only for diagnosis, NOT currently installed. Canonical DTS and synchronized snapshot are restored to baseline. Generated kernel Image.gz/vmlinux still belong to candidate #153 until the standard build script runs again; do not package them as the restored source/device build.

Read-only checks found no soundcards on both candidate #153 and restored #152, with q6afe deferred for ADSP readiness although remoteproc is running. A late bind on #153 did not recover it. Do not claim boot audio registration is stable; do not attribute this occurrence solely to supply changes. Prior user-confirmed dual-speaker sound remains historical evidence; no new PCM playback or hearing test occurred.

Evidence: outputs/s6-bringup/20261220-WiFi双向传输与供电对照.md. Diagnostic bundle: outputs/s6-diagnostic-wifi-20261220. Next: user-confirmed close-range/different-AP comparison, then data-path/calibration evidence; silence-preserving investigation of ADSP service readiness. Whole-device goal remains ACTIVE. GPU render evidence comes from earlier checkpoints, real touch recovery input still awaits capture. Camera/lift, Bluetooth, battery/charging, full suspend, cold boot and external NTFS sustained I/O remain unfinished. Existing display boot warnings/IOMMU fault remain open. No independent AI gate or remote push is claimed.

Earlier status snapshots follow as history.

---

# Current GPU / touch checkpoint — December 20, 2026

Current flashed image is touch-panel3-dark.img (64 MiB), SHA256 337c50115dedd32bbeccaf3da74b4d97fe742d38ef9d23b8d312fca2bd5e8fcb. Full boot readback matches. Logo remains disabled, backlight remains zero; no audio was played.

Added FTS drm_panel_follower power ordering, serialized transitions, IRQ synchronization and read-only panel_state. Five panel2 cycles and three final panel3 cycles show correct suspend/IRQ states with zero backlight; old post-blank I2C -110 errors did not recur. Hardened legacy tp_ctrl length/read bounds and resume error propagation; final boundary checks passed. Real multi-touch after this change still awaits a new user-assisted event capture.

FD618 hardware GPU rendering with Mesa freedreno is now proven by per-pixel readback, including 1600x2176 x 16 frames. Explicit GBM render-node implementation and source are preserved. Earlier GPU runtime-PM repeat checks passed. Closing the last DRM fd restores fbdev, so the host wrapper requests panel powerdown afterward. This is not full system suspend or long-term graphics validation.

Final candidate Wi-Fi association/DHCP/DNS and initial 5/5 gateway + 5/5 external pings passed (192.168.1.7). A later large transfer timed out with weaker signal and some gateway loss; power-save comparison is under investigation. Do not claim all Wi-Fi stability issues are resolved. Network credentials are not embedded.

Read-only vendor inventory found s5k3l6 and ov16a10 sensor/module files; older Android logs recorded sensor_id 0x30c6. No camera streaming, camera powering or lift-motor operation has been attempted. Checksummed super metadata and bounded read-only vendor loop mount were used; vendor was unmounted afterward. Camera binaries and NV backups are kept private outside deliverables.

Current evidence: C:/Users/hi/Documents/Codex/2026-12-19/new-chat/outputs/s6-bringup/20261220-触控面板联动与摄像头线索.md and 20261220-GPU离屏渲染.md. Whole-device goal remains active. Still open: real touch recovery input, cold boot, full suspend/resume, startup IOMMU fault, original MAC, sustained wireless/graphics, camera/lift, Bluetooth, charging/battery and external NTFS I/O. No independent AI gate or remote push claimed. S6 has no cellular baseband.

Earlier status snapshots follow as history.

---

# Current checkpoint — December 20, 2026

Linux 6.13.7-h130-mainline on this S6 now has confirmed display output, user-confirmed dual speaker audio, and real Wi-Fi association/DHCP/DNS/external IP traffic. Audio testing remains disabled at the user's request. Logo is disabled and backlight defaults to zero.

Current boot: wifi-serial4-dark.img, SHA256 0c4a1cf773fc742a2b9660848f5a45ec49914964dbff427901cb248c1b87fa3d. Two distinct warm boots automatically exposed wlan0 and scanned 27/19 networks, with backlight zero. The old wifi-autostart1 reboot script results are INVALID due to serial readiness/input mixing. Protocol v2 uses complete frames and an explicit non-echo shell handshake.

Latest evidence and limitations: C:/Users/hi/Documents/Codex/2026-12-19/new-chat/outputs/s6-bringup/20261220-WiFi联网与默认熄屏.md. Local Wi-Fi checkpoint: outputs/s6-checkpoint-wifi-20261220. Original delivery and afe-ready1 remain separate. Network credentials are not embedded; reconnection after reboot requires configuration. S6 has no cellular baseband.

Whole-device stability, cold boot, suspend/resume, camera and lift mechanism, Bluetooth, charging, full GPU rendering, and external NTFS storage remain unfinished. No independent AI review or remote push has been claimed.

The older snapshot below is retained as history. Its date label has not been verified and does not override the December 20 evidence above.

---

# S6 (EEBBK P20H130) Linux 6.13.7 mainline — STATUS (2026-12-21)

Current image: **final = e1314232df3acd707ebf3f9647930bf1d10c27780b60a6719d6d481d7a5f2520**
(work/boot-s6-builtin-ufs-final.img → /mnt/d/workspaces/s6-backup/test-s6-builtin-ufs-final.img)
Build: bash s6-mainline-613/scripts/build-s6-613.sh <name> ; check: check-build-standard.sh
Full history: README.md (append-only, last = newest). Delivery docs: docs/.

## Working (verified)
- Boot: builtin DTB (arch/arm64/kernel/s6_builtin.dtb + setup.c s6_override_fdt) to pass ABL; 64MB boot img (stock header v2 + stock DTB).
- Serial: USB ACM COM4 (init /init debug shell: work/s6dbg_init.c, commands d k p s w z t m n b q r x V C P Q T E J K L U W X Y Z ...).
- UFS/SD: /dev/sda..sdf; misc = sda3 → init r writes BCB → auto TWRP (flash loop r→adb→dd→reboot).
- NTFS3 (backported from 6.16).
- Touch: FocalTech FTS (downstream driver port, i2c7 0x38, 10 fingers).
- Backlight: pwm ch4.
- ADSP remoteproc up; q6asm/q6afe/q6adm/q6routing; sound card #0 EEBBK S6 (sm8250-sndcard + wcd937x + swr1/swr2).
- GPU: a630 firmware + runtime resume; ath10k_snoc probes.
- Display DPU/DSI driver runs (vsync ok, underrun 0, LM CRC follows fb); screen is still light-grey, no picture.
- 6.13.7-h130-mainline, 8 cores; config: arch/arm64/configs/sm7150-h130_defconfig (8656-line snapshot).

## Open

### 1) Display: uniform bright grey, no picture
- DSI_CTRL=0x1f3 (video mode enabled, 4 lanes, clk on); panel DCS read power mode=0x9c (normal); vsync 4761, underrun 0; CRC follows fb.
- Tried (all no effect): single DSI, lane swap (1230), refgen, ACTLR/iommu, idle_pc, bw, split cfg, single-CTL active-ctl backport (underrun→0), CTL_INTF_MASTER, QoS mask 619, lane0123, underflow_clr green (screen didn't change → not the underflow colour), HS_TIMER_CTRL=0x3fd08, RDBK_DATA_CTRL=0x40000, DSI TPG checkerboard (still grey!), continuous clock, non-burst video.
- Effective change: dispcc pclk0/pclk1 CLK_OPS_PARENT_ENABLE (upstream sm7150 dispcc fix) → screen became brighter (first visible change).
- DSI regs vs Android working state still differ: LANE_SWAP_CTRL (tried), DLN0_PHY_ERR=0x88888, TIMEOUT_STATUS=1, ERR_INT_MASK0, RDBK_DATA_CTRL.
- PHY timing ≈ Android panel-phy-timings decoded; PLL vco 1471MHz.
- dmesg has early probe DSI PLL lock failed (probe-time), then bound ok.
- Window: DSI LP commands OK (DCS read) but HS video/TPG doesn't get through.

### 2) Audio: sound card #0 EEBBK S6 exists (good boot)
- wcd937x HPHL/HPHR/AUX/EAR paths DAPM all ON, hw advances, but user hears no sound (built-in speaker not on wcd937x).
- source dts (eebbk-qcom/sdmmagpiep-idp-overlay-h130) says built-in speaker is WSA (wsa-max-devs=2, wsa881x x4).
- Added: wsa-macro@62f00000, swr0@62f10000 (irq GIC_SPI 295!), wsa881x speaker@0,3/@0,4 (sdw10217211000), wsa-dai-link, audio-routing SpkrLeft/Right IN←WSA_SPK1/2 OUT, CONFIG_SND_SOC_WSA881X=y.
- swr0 registers, wsa881x enumerates as sdw:1:0:0217:2110:00:3/4; but register reads -5 (CMD_ERROR 0x80), SLV_STATUS=0, no NEW_SLAVE_ATTACHED → slave doesn't attach.
- Checked: pinctrl gpio49/50 = wsa_clk/wsa_data ok; gpio51/52 = powerdown (ACTIVE_LOW, high at probe) ok; clocks WSA_CORE or TX_CORE both tried; fixed swr0 irq to 295 (sdmmagpie overlay); ENUMERATOR_CFG=1; MASTER_ID=1.
- Tried: delayed re-init (5s) → link not connected; unbind/rebind → fail.

### 3) Intermittent boot race: no sound card
- ~half of boots: no /proc/asound/cards; dmesg 'AFE failed to vote (3)' (hw_block_id 3 = LPASS_CORE_HW_MACRO_BLOCK / LPASS_HW_MACRO_VOTE, the lpi pinctrl 'core' clk) times out repeatedly; va_macro probe -110 → deferred.
- Added: lpi-pinctrl + va_macro ETIMEDOUT → EPROBE_DEFER (clean2+); still gives up after ~20.5s.
- Retried by bind at 72s → still fails (state permanent); reboot may recover.
- Re-adding drm.debug=0x2 didn't help (test1) → not boot speed.
- good boot timeline ~230ms later than bad (adsp up 1.23s vs 1.00s).
- Unresolved.

### 4) Misc
- WiFi: ath10k_snoc probe ok, no wlan0 → WLFW (MPSS) firmware missing.
- BT / battery-charging / hall / camera: not done.

## Recent images (s6-backup)
final e1314232 (current), d0e1c5ae, clean3 7d87bbd9, clean2 fad6049e, clean1 4fbf5c34, lpi64 0ea3b113, lpi65 a48f5cdc, lpi66 0efebbad, lpi67 03911a0e, lpi68 d13e8eaa, nb1 c7832261, test1 01bd3892 ...
Rollback: dd any old img to /dev/block/by-name/boot (docs/DEPLOYMENT.md).

## Debug facts
- serial commands: docs/OPERATIONS.md / work/s6dbg_init.c.
- tools: D:\workspaces\s6-com-send.ps1 (COM4), adb.exe, s6-com-full.ps1.
- init r → TWRP usually; if stuck: user long-press power ~10s.
- if flashed sha mismatch (interrupted) → re-dd.

## Since this was written (rounds 182-189)
- final f0578752 → lane rev1 test (data-lanes 3210, no change) → rebuilt 88b377b2 → LK-dump lk1 34539a1b → final e1314232 (current).
- Additional tried: data-lanes <3 2 1 0> (no change); capture bootloader DSI PHY state at probe: pre-init regs are reset defaults → LK already reset the PHY before handoff (no working reference).
- Confirmed: dsi0/dsi1 DSI_CTRL both 0x1f3; dsi0 LANE_STATUS == Android (0x1f00), dsi1 ours 0x1f10 vs Android 0x1f1f (Android's dsi1 lanes all stopstate); no other reg difference between dsi0/dsi1 except LANE_STATUS.
- supply-entries 0x4c6 = dsi_panel_pwr_supply_no_labibb (vddio only) → our panel power setup correct.
- Android sharp panel timing == our mode (800x2176 per link, htotal 827, vtotal 2471); on-command order matches.
- U-Boot: device has no uboot partition (ABL/XBL only); mainline U-Boot sm7150 bringup (Aug 2025) has no display/DSI driver.
- Bootloader simple-framebuffer node exists (0x9c000000) but simplefb probe fails -12.

### 2026-12-21 10:4x 用户给的 U-Boot (D:\workspaces\6.13\s6_uboot.img, 622592 bytes) 试了:
- 是 Android bootimg (kernel=0x8000, 无 ramdisk) 包着 gzip 的 'Linux kernel ARM64 boot executable Image' = **U-Boot Tauchgang 2026.01-rc3-gf8c04469e828** (strings里有 eebbk,h130、qcom,sm7150 的 DT 字串).
- 刷到 boot → 起来后 COM4 消失 (USB ACM 没了) → 设备进 fastboot: `fastboot devices` -> acef70da fastboot.
- getvar all: product sm6150, variant 'SM7 UFS', kernel:uefi, unlocked:yes, max-download-size 805306368.
- `fastboot boot final.img` → FAILED (remote: unknown command); `fastboot flash boot ...` → unknown command; oem ... → unknown command. (U-Boot fastboot 只支持 getvar/reboot 之类.)
- `fastboot reboot recovery` 可以 (OKAY, 'Rebooting into recovery') → 回 TWRP → dd final (93d6451f) 回 boot → Linux COM4 OK.
- U-Boot 串: 只有 simplefb/simple-panel/samsung exynos dsi, **没有 Qualcomm MDSS/DSI 驱动** → 不能拿它点屏/对照.
- 设备 final 93d6451f (readback 已回滚, kernel #132).


## 2026-12-21 晚: LineageOS 23.2 / U-Boot / pmOS 阶段 (rounds 188-204)
- **设备现在跑的是 LineageOS 23.2** (GSI `23.2-20260524-VANILLA-EXT4-GSI`, Android 16, 内核 4.14.357-perf+ by ayin@Github-Action, KSU)。mainline 镜像在 s6-backup/test-s6-builtin-ufs-final.img = **aaab1ca6** (cmd1 revert 后的 final).
- LOS 里 adb root 可看: /sys/kernel/debug/dsi_dual_sharp_wqhd_video_display/{dsi-ctrl-0,dsi-ctrl-1}/reg_dump+state_info; state_info: BYTE_CLK=91958265, PIXEL_CLK=122611020 (我们 mainline: 91958250/122611000 ✓); /proc/config.gz 已抓 (D:\workspaces\los_config.gz).
- 试着用 kernel module (losreg.ko) 读 LOS 的 DSI PHY 寄存器: 修了 vermagic/PLT/ftrace/struct-module 布局等; insmod 成功 (lsmod 有), 但 **module init 从未被调用** (module param los_p 证明为 0). 修改过 android-4.14/include/linux/module.h (加 using_gplonly_symbols / BPF_EVENTS fields / __los_pad) 和 .config (禁 LOCKDEP, DEBUG_SPINLOCK... 等)。**注意**: .config/module.h 已被改过, 与 mainline 6.13 的构建无关 (6.13 用 linux-6.13 树, 不受影响).
- **U-Boot**: D:\workspaces\6.13\s6_uboot.img = sm7150-mainline/u-boot `tauchgang` HEAD f8c04469e828 (就是 pmOS 通用的那个 U-Boot fork). 刷到 boot 后可起, 无 USB ACM (COM4 消失), 进 **fastboot** (getvar/reboot/reboot recovery 可用; flash/boot/oem = unknown command). `fastboot reboot recovery` → TWRP → dd 回 final. U-Boot 里没有 Qualcomm MDSS/DSI 驱动 (只有 simplefb).
- **pmOS 通用 sm7150**: pmaports MR !6286 "Add a generic qcom-sm7150 device package", 用 sm7150-mainline/u-boot + systemd-boot; board/qualcomm/qcom-phone.env: bootcmd=bootefi bootmgr, 菜单项有 serial console gadget / fastboot / UMS / dump clocks. sm7150-mainline/linux 所有 branch 和 u-boot 的 dts 里 **没有 bbk/eebbk/s6 dts** (bbk-s6.dts 不存在).
- D:\workspaces\6.13\system.img = LOS 23.2 GSI (generic_arm64) — 没有 S6 专属文件.
