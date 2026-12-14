# 诊断用 boot 镜像说明

## test-mykernel-stockdtb.img.gz — "卡一" 镜像

- **来源**：主线 6.13.7 内核（`Image.gz`）+ 原厂单张 SDMMAGPIEP DTB（397KB）
- **状态**：真机验证**能进内核**（ramoops 有完整日志），但卡在 timer 阶段：
  ```
  arch_timer: No interrupt available, giving up
  irq: no irq domain found for interrupt-controller@b220000
  timer_probe: no matching timers found
  ```
- **用途**：作为对照基准，证明 6.13 内核本身可引导、boot 布局正确，问题集中在原厂 DTB 的 timer 中断编码与主线不兼容。
- **原始大小**：67108864 字节（64MB，含大量零填充）
- **原文件 MD5**：`ca3ad4db219a0289679095ee833bccbc`
- **压缩原因**：Gitee 免费版单文件上限 50MB，原镜像 64MB 超限，故 gzip 压缩为 14MB。

### 解压还原

```bash
gzip -dk test-mykernel-stockdtb.img.gz
# 得到 test-mykernel-stockdtb.img，MD5 应为 ca3ad4db219a0289679095ee833bccbc
```

### 刷入

```bash
fastboot boot test-mykernel-stockdtb.img      # 临时启动，不写入
# 或 fastboot flash boot test-mykernel-stockdtb.img
```

启动后进系统/recovery 抓取日志：
```bash
su
cat /sys/fs/pstore/console-ramoops-0
```
