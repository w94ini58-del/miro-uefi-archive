# 来源与许可

本仓库**只**发布以下四类内容，不含 upstream 源码副本、不含 Apple 的 Darwin 文件、不含小米/高通的固件与设备树：

1. **改动过的文件**（`patches/` 下，保持 upstream 原路径）— 相对 [oosexgang/xnu-uefi](https://github.com/oosexgang/xnu-uefi) v0.8.0。
   许可沿用其 `NOTICE.md`：
   - `arch/arm64/boot/`（loader，源自 HackiOS `xnuloader`）、`Kconfig` 等：**APSL-2.0**
   - `boot/opencore/`（OpenDuet，源自 OpenCore）：**APSL-2.0**
   - `arch/arm64/boot/dts/`、`tools/`、`build.config.*`：**MIT**
2. **我们自己写的工具**（`tools/py/`、`tools/ps1/`、`tools/sh/`）：**MIT**
3. **真机日志与板级文本**（`logs/`、`boards/`）：实验数据，**MIT**
4. **文档**（`README.md`、`docs/`、各目录 README）：**MIT**

## 明确没有的东西

- 原厂 `boot.img`、`vendor_boot`、`super`、任何分区镜像；
- dump 出来的小米设备树（`phone.dtb`）；
- 高通的 ADSP/GPU/Wi-Fi/蓝牙/触控固件；
- Apple 的任何 Darwin 二进制、签名文件、iOS 设备树。

## 明确没有做过的动作

在整个实验过程中，**没有对手机任何分区执行过写操作**：没有 `fastboot flash`、没有 `fastboot erase`、
没有 root、没有刷 Magisk、没有改 super 分区。所有内核文本修改都发生在 **RAM 里的副本**上，
`fastboot boot` 一次重启即全部丢失，Android 原样回来。

## 致谢

- [oosexgang/xnu-uefi](https://github.com/oosexgang/xnu-uefi) / [hackios-xnu-kernel](https://github.com/oosexgang/hackios-xnu-kernel)
- OpenCore / OpenDuet（Acidanthera）
- capstone（反汇编）
