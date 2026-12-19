# miro-uefi-archive

在 **Redmi K80 Pro（codename `miro`，SM8750 / 骁龙 8 至尊版）** 上，用 `fastboot boot` 从 RAM 启动 [oosexgang/xnu-uefi](https://github.com/oosexgang/xnu-uefi) v0.8.0（Darwin-OpenCore）的真实实验记录、补丁、探针工具与日志。

**不写任何分区。** 全程只有 `fastboot boot <img>`：UEFI 从 RAM 跑、内核从 RAM 跑、对内核文本的修改只发生在 RAM。重启即回 Android。

## 结论（一句话）

**内核真的跑起来了，但走不进用户态。**

- 做到了：UEFI 点屏 → UEFI 内 adb（`UEFI000001`）→ 板级包 → XNU 内核首次真正执行 → 进入 `_arm_init` 的 C 代码 → 推进到静态初始化表，卡死在 `_kern_feature_override_apply`。
- 做不到：`arm_vm_init`（`gVirtBase/gPhysBase` 仍为 0）、任何内核日志（无 console）、root 挂载（ramdisk 是占位）、用户态。
- 根因判断：这个仓库面向 iPhone，`build.sh` 每次都明确打印 `no iPhone device tree (.../ios27/DeviceTree.bin): the loader is built with a placeholder identity, and Darwin will not start`。Darwin 需要真实的 identity + iOS 设备树 + 签名用户态，这三样在 miro 上都不存在。

给出过的分阶段概率（当时的估计）：推到“内核自报卡点”约 70%、挂上 root 10–15%、到用户态 1–3%。实际走到第一步就停了，与估计一致。

## 硬件与环境

| 项 | 值 |
| --- | --- |
| 设备 | Redmi K80 Pro（`24122RKC7C`），代号 `miro` |
| SoC | SM8750，8 核，核分配 `100 200 300 400 500`（QHEE 只放行这些） |
| 系统 | HyperOS / Android 17，A 槽，未 root，bootloader `unlocked: yes` |
| 屏 | 1440×3200 2K OLED；framebuffer `0xfc800000`，5760 B/line |
| 内存 | 10.9 GiB；payload base `0xd0000000` |
| 存储 | UFS 4.0，`ufshc@1d84000`（UFSHCI 4.0 / MCQ，**没通**） |
| USB | `dwc3@a600000`，base `0xa600000` |

## 里程碑（全部真机验证，按时间）

| 轮次 | 内容 | 结果 |
| --- | --- | --- |
| 起 | `Darwin-OpenCore-TWRP.zip` 刷入 UEFI | 点屏成功，但报 `no USB driver for this phone` |
| b1 | 修 `OcUsbLib.py` 的 eUSB2（只初始化 DWC3，不碰 PHY） | UEFI 内 adb 可用，设备名 `UEFI000001` |
| b2–b5 | 板级包、`PAYLOAD_BASE=0xd0000000`、payload 下载（52 MB 100%） | 能下载能 start，但内核静默无输出 |
| d1–d5 | UFS 探针三轮、checkpoint 扫描（cp3–cp12） | UFS 全超时；cp 结论后来证实**无意义** |
| c1 | 第一版 board 配置跑内核 | panic 在 `_gic_v3_irq_cpu_init+0x190`（读 GICR_TYPER） |
| c2 | `loader.io_base=0` + 绝对 GIC 地址 + redist size/stride | panic 消失，转静默挂住 |
| b10 | nop 掉 `common_start` 里的 SCTLR 自旋 | 无效，但确认了自旋点位置 |
| b11/b12 | 改写 `common_start` 尾部 5 个字，把 `ret` 目标改成 `_arm_init` | **内核首次真正进入 C 代码**，`_arm_init` 栈帧出现真数据 |
| b13–b14 | 面包屑探针 A/B、C/D | 四点全命中，执行链贯通到 `_arm_init` |
| b15/b16 | 静态初始化表“盖章”探针 | 表第 1 项被调用、第 2 项没有 → 卡死在 `_kern_feature_override_apply` |

## 已排除的路线（别再走一遍）

| 路线 | 为什么不行 |
| --- | --- |
| 鸿蒙（hmos-asteroids / UniOHOS / hmos2wly / ohos_port） | 逐条评估后判定不适合本机，无 miro 设备树、HDF 驱动全缺 |
| 鸿蒙 system 做成 GSI 走 DSU | Android init 与 OHOS init 不兼容 |
| 切 60 GB 分区再还原 | `resize.f2fs` 不支持缩小，无法回退 |
| 本地 WSL 直连 GitHub 拉 XNU | 约 4 KB/s，不可用 |
| 旧 SunUEFI | 在 miro 上不点屏 |
| `start` 不带宽 ramdisk / `bootcpu=7` | 直接被拒 / PSCI 返回 `-6` |
| payload `--checkpoint 6..12` | 内核里**根本没有** 6–12 号检查点（见 `docs/findings.md`） |

## 仓库结构

```
README.md                        本文件：结论、里程碑、失败清单
NOTICE.md                        来源与许可（为何只发改动文件）
docs/
  findings.md                    所有实测结论：VA→PA、checkpoint 地图、栈坑位、boot_args
  PROGRESS-20261219.md           b11–b16 的当日进度报告（原样）
  code-not-included.md           未收录的大文件及其改动点（OcUsbLib.py、adb.c 等）
patches/
  README.md                      每个补丁的地址/原指令/替换指令/目的
  arch/arm64/boot/src/othercore_start.c   5 处 RAM 补丁（已收录）
  arch/arm64/boot/dts/miro/     我们写的 miro 板级 dts（soc.dtsi / board.dts / README）
tools/
  README.md                      用法
tools/py/                        反汇编与符号工具（capstone / Mach-O 解析），路径走 XNUKERNEL
boards/                          板级文本（LF！CRLF 会被静默丢弃）
```

## 复现要点

1. **上机顺序**（已验证可靠）：
   `adb -s <serial> reboot bootloader` → `fastboot boot UEFI-miro-bN.img` → 轮询 `adb devices` 出现 `UEFI000001`
   → `adb push payload /ram/` → `adb shell "start bootcpu=1 cpus=1"` → 等待 → `adb shell log` / `peek`。
2. **UEFI 内 adb 命令**：`info / log / memory / tree / peek ADDR [COUNT] / partitions / read / images / out / start [ARGS] / stop / drop / fastboot / reboot / poweroff`。`peek` 只吃物理地址，每行给 4 个 u32，单次最多 400 words。
3. **VA→PA**：`delta = 0x18bc000000`，`PA = (VA + delta) mod 2^64`。例：`fffffff007394904` → `8c3394904`。
4. **同一台手机上一次内核还在跑时不能再 `start`**（`a core of the last system is still running`），每个测试都要重启一轮。
5. **从 UEFI 回 Android**：`adb -s UEFI000001 shell reboot`（约 25 s）。UEFI 内 `adb shell fastboot` 进的是 loader 自带 fastboot（序列号 `xnuloader`，对 96 MiB 镜像报 `bad size`），不要用它刷东西。

## 下一步该做什么（如果有人接着做）

1. 给内核装打印通道：把内核 printf 的输出落到 loader 的 log 缓冲区，走 adb 读。现在全靠面包屑猜，这是收益最大的一步。
2. 修 `virtBase/physBase` 的语义，让 `common_start` 末尾那条 `ret` 本来就算对，不必依赖 b12 的文本补丁。
3. 换真 ramdisk（现在是 32 MB 全零占位），否则过了当前卡点也会在挂 root 时死。
4. 攻 UFS（UFSHCI 4.0 / MCQ，本仓库零处理），否则永远只能跑 RAM 里的东西。

## 许可与来源

本仓库只发布**改动过的文件**、我们自己写的工具与文档，不含 upstream 源码副本、不含小米/高通的固件与设备树。详见 `NOTICE.md`。

- 上游：https://github.com/oosexgang/xnu-uefi （v0.8.0）

**没有**任何分区写入、没有 `flash`、没有 root、没有刷任何东西到手机存储上。
