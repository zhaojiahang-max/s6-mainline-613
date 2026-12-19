# BUILD — S6 6.13.7 快速开始

## 一条命令
```bash
bash /home/hi/s6-gitee/s6-mainline-613/scripts/build-s6-613.sh final
# → BUILD_OK final + sha256，产物 work/boot-s6-builtin-ufs-final.img，已复制到 /mnt/d/workspaces/s6-backup/
```
增量实测 26.5s。全量 per-config 构建也是同一条命令（defconfig 已完整快照）。

## 门槛检查（≤5s）
```bash
bash /home/hi/s6-gitee/s6-mainline-613/scripts/check-build-standard.sh
# → CHECK_BUILD_STANDARD_OK (rc 0)
```

## 文档
- docs/PRD.md / docs/CONSTRAINTS.md / docs/DEPLOYMENT.md / docs/OPERATIONS.md / docs/GATES.md
- docs/decisions/ADR-001-build-standardization.md
- 全量运行记录：/home/hi/s6-gitee/README.md 末尾
- 未决策略：看板两张 open 卡（显示亮灰 / WSA 音频）。
