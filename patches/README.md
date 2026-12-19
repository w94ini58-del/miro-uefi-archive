# 补丁说明

这些文件是 [oosexgang/xnu-uefi](https://github.com/oosexgang/xnu-uefi) **v0.8.0** 的直接修改版，保持原路径存放：把它们覆盖回 upstream 的对应位置即可复现构建，不需要额外的 patch 工具。

许可沿用 upstream `NOTICE.md`：`arch/arm64/boot/` 与 `boot/opencore/` 为 APSL-2.0，`dts/` 为 MIT。

---

## 1. `boot/opencore/Library/OcUsbLib.py` — 让 miro 的 USB 起来

miro 报 `no USB driver for this phone`。根因是 OpenCore 的 USB 初始化会去动 eUSB2 PHY，而 SM8750 的 PHY 已经由 XBL 配好，再碰就死。

改法：**一律不碰 PHY，只初始化 DWC3 控制器**（三处判断）。结果：UEFI 内 adb 可用，设备序列号固定 `UEFI000001`。

## 2. `arch/arm64/boot/src/adb.c` — `peek` 等调试命令

在 UEFI 的 adb shell 里补了 `peek <PA> [COUNT]`（按物理地址读内存，每行 4 个 u32，单次最多 400 words），以及配套的 `log / memory / tree / partitions / images / out / drop` 行为修正。**本仓库所有内存取证都靠它。**

## 3. `arch/arm64/boot/src/othercore.c` — 内核侧观测

- `struct kernel_live`：扫描内核映像里的活标记（`kernel_live` pa `8C3D41360`），确认“内核真的开始执行”。
- 心跳/看门狗阶段（`watch_stage`），`NOTE_SECONDS 55`：内核跑超时后仍能把 loader 的日志吐出来。
- boot_args 填充修正，配合 `XNULDRST` 槽。

## 4. `arch/arm64/boot/src/othercore_start.c` — 5 处 RAM 补丁（核心）

全部发生在 PSCI `CPU_ON` 之前的 loader 侧，**只改 RAM 里的内核副本**，不碰任何分区。每块都先校验原指令编码，不匹配就打印 `... is not there`，绠不盲改。

| # | 地址（PA） | 原指令 | 改成 | 目的 |
| --- | --- | --- | --- | --- |
| a | `0x8c355249c` | `54000001` `b.ne .` | `d503201f` `nop` | 跳过 SCTLR 回读自旋（`_start_first_cpu` 要求读回 `0x3454593d`，本机某些位不落） |
| b | `0x8c3394904` | `aa1303e0` `mov x0,x19` | `f81fa2b5` `stur x21,[x21,#-8]` | 静态初始化表“盖章”：谁被调用过就把表项写成表内指针 |
| c | `0x8c3545154` | `a903ffff` `stp xzr,xzr,[sp,#0x38]` | `f9023a99` `str x25,[x20,#0x470]` | 面包屑 C（`_arm_init` 内，越过 canary 加载） |
| d | `0x8c3545158` | `b90037ff` `str wzr,[sp,#0x34]` | `f9023e99` `str x25,[x20,#0x478]` | 面包屑 D |
| e | `0x8c35524a0` | `d2a00600` `mov x0,#0x300000` | `f9023281` `str x1,[x20,#0x460]` | 面包屑 A（`common_start` 尾部） |
| f | `0x8c35524ac` | `d538000c` `mrs x12,midr_el1` | `f9023681` `str x1,[x20,#0x468]` | 面包屑 B |
| g | `0x8c35524b0` 起 5 字 | `b5000095 ...` | `d28a241e f2a0ea9e f2dffe1e f2fffffe d65f03c0` | **把 `common_start` 末尾的 `ret` 目标改成 `_arm_init`**（`x30 = 0xfffffff007545120`），这是内核第一次真正进入 C 代码的原因 |

面包屑原理：`x20` = `boot_args` 的物理地址、`x25` = `_bootstrap_pagetables` 的物理地址，所以写进去的字落在 `0x8c7a78460 / 468 / 470 / 478`，用 `peek` 一读就知道执行到哪条。（`x1` 在那一点上是 `0x3454593d`，可区分 A/B。）

## 5. `arch/arm64/boot/dts/miro/` — 我们自己写的 miro 板级 dts

`soc.dtsi` + `board.dts`：SM8750 的 CPU cluster、PSCI、GIC（含 redist size/stride）、framebuffer、UART、UFS 节点，从真机 Android 设备树（`8c7a68000`，len `0x3d6c`）取的值。`README.md` 是 upstream 要求的设备包说明模板（状态一栏当时留空 —— 因为没到“能进系统”那一步）。

**注意**：dump 下来的原厂设备树本身没有放进本仓库（小米/高通的固件与设备树不转发），所以这里的 dts 只是我们根据它写的最小可跑子集。

## 6. `boot/opencore/Platform/OpenDuet/OpenDuet.c` — UFS 探针（未收录）

`ufshc@1d84000` 是 UFSHCI 4.0（MCQ），我们加了读 `reg 0x08` 等寄存器的探针。实测 `reg 0x08 = 0x400`，三轮探针全部超时 —— 本仓库完全没有 MCQ 支持，UFS 用不了。该文件 109 KB 且改动很小，为避免误导“这是完整可用代码”，本仓库只记录结论、不包含该文件；改动为在 UFS 初始化路径上加了寄存器读取与重试计数打印。
