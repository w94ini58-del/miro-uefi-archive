# 没有收录的源文件（以及为什么）

本仓库只放**改动可以小到能看懂**的东西。下面这几个文件是 upstream 的大文件，改的只是其中几行；
整份 push 上来只会让人以为“这是可直接用的完整实现”，所以只在这里记录改动点。
完整文件在你本地的构建树里（`acrh/arm64/boot/src/`、`boot/opencore/`），或从 upstream v0.8.0 取。

| 文件 | 大小 | 改了什么 | 为什么没收录 |
| --- | --- | --- | --- |
| `boot/opencore/Library/OcUsbLib.py` | 22 KB | `dwc3()` 里对 `qcom,usb-m31-eusb2-phy`（EUSB2）**不写 PHY**，只把控制器周围的电源/时钟拨开；控制器挑选也改成只认 `/sys/class/udc` 里状态为 configured 的那个 | 上游大文件，改动不到 10 行 |
| `arch/arm64/boot/src/adb.c` | 35 KB | 新增 `peek <PA> [COUNT]`（物理地址读内存，4 个 u32 一行，最多 400 words），以及 `log / memory / tree / partitions / images / out / drop` 的参数解析 | 同上 |
| `arch/arm64/boot/src/othercore.c` | 22 KB | `struct kernel_live`（扫内核活标记）、`watch_stage` 心跳、`NOTE_SECONDS 55`、boot_args 填充 + `XNULDRST` 槽 | 同上 |
| `boot/opencore/Platform/OpenDuet/OpenDuet.c` | 109 KB | UFS 初始化路径上加寄存器读取与重试计数打印（`ufshc@1d84000`、`reg 0x08`） | 同上；另外它已证明无法跑通 UFS |
| `tools/ps1/round1.ps1` 等 | 8 KB | 上机自动化（reboot bootloader → fastboot boot → 等 UEFI000001 → push payload → start → 收日志） | 脚本里全是本机路径，直接公开意义不大 |

## 如果你只要那个 `peek`

它的行为就是：`adb shell peek <物理地址> [个数]`，返回每行 4 个 u32 的十六进制。
你完全可以用一个最小实现代替：在 adb 命令表里加一个分支，`for (i = 0; i < count; i++) print("%x ", *(volatile uint32_t *)(pa + 4*i));`。
本仓库所有内存取证（面包屑、盖章、栈帧、boot_args）都只需要这一个能力。
