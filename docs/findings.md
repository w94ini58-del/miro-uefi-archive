# 技术结论汇总（都是真机实测，不是推断）

## 1. VA → PA 偏移

```
delta = 0x18bc000000
PA = (VA + delta) mod 2^64
```

实测样本：

| VA | PA |
| --- | --- |
| `fffffff007394904` | `8c3394904` |
| `fffffff007545154` | `8c3545154` |
| `fffffff0075524b0` | `8c35524b0` |
| `fffffff0094d8018` | `8c54d8018` |
| `fffffff007545120` | `8c3545120` |

踩过的坑：曾把 `fffffff007394904` 算成 `8c3734904`（差 0x3C000），导致“walker 不在预期位置”的误判。

## 2. 静默挂住的真凶：`common_start` 末尾返回地址算错

`common_start`（va `fffffff00755232c`）尾部反汇编：

```
5524b4: add  x0, x20, x22
5524b8: sub  x0, x0, x23
5524bc: ret
```

其中 `x20 = boot_args`（pa `8c7a78000`）、`x22 = boot_args[0x08] = fffffff004000000`、`x23 = boot_args[0x10] = 00000008c0000000`，代入得 `ret` 目标 = **`0x4ba78000`** —— 一片普通 RAM，不是 `_arm_init`。内核建完表、开完 MMU 后一条 `ret` 跳进空白内存，异常，而 VBAR 是用同一个公式算出来的垃圾值 → 静默死，零内存写入。

**修法（b11/b12）**：loader 在 PSCI `CPU_ON` 之前，把 `8c35524b0` 起 5 个字改写成 `movz x30,#0x5120 / movk ...,lsl16 / lsl32 / lsl48` + `ret`（编码 `d28a241e f2a0ea9e f2dffe1e f2fffffe d65f03c0`），即 `x30 = 0xfffffff007545120`。只改 RAM。b12 上机后 `_arm_init` 栈帧首次出现真实数据。

## 3. payload `--checkpoint N` 的地图

`_loader_checkpoint`（va `fffffff007566c7c`）= 读槽 → 和 x0 比较 → 相等就跳回 loader。真正存在的 id：

| id | 位置 |
| --- | --- |
| 1–5 | `common_start` 内联（入口 / VBAR / 清表 / 建表 / `msr sctlr_el1` 之后） |
| 10 | `_arm_init+0x1b4` |
| 11 | `+0x1d8` |
| 30,31,32,33 | `+0x1e4 / 0x1f0 / 0x1fc / 0x210` |
| 34,35 | `+0x2b0 / 0x2f0` |
| 12 | `+0x2fc` |
| 40,41,42,43,44 | `+0x314 / 0x378 / 0x388 / 0x3a0 / 0x3ac` |
| 13,14,15,16 | `+0x3b8 / 0x3c4 / 0x3dc / 0x3ec` |
| 17,18,19 | `+0x514 / 0x53c / 0x54c` |
| 20,21 | `+0x908 / 0x984` |

**没有 6–12 这些“空 id”对应的检查点**。早期把 `--checkpoint 6..12` 全部挂上去测试、得出“卡在 6~12”的结论，那些结论全部作废。

## 4. 内核真正用的栈是 `_intstack_top`，不是 `_excepstack_top`

- `_excepstack_top`（pa `8C54EC000`）区间全 0，曾据此判断“栈帧没写、内核没执行”——误判。
- 内核实际使用 `_intstack_top`（pa `8C54E4000`，SPSel=0 时），该区间里能看到 `_static_if_init+0x90` 的返回地址。

## 5. boot_args 实测值

| 偏移 | 值 |
| --- | --- |
| `+0x00` | `0x00020002` |
| `+0x08` | `fffffff004000000` |
| `+0x10` | `00000008c0000000` |
| `+0x18` | `00000001eff00000` |
| `+0x20` | `8c7a7c000` |

## 6. 当前卡点：`_kern_feature_override_apply`

`_arm_init+0x18c` 调 `_static_if_init`（va `fffffff00739487c`），它遍历 va `fffffff0094d8a18` 的表，实测两项：

1. `fffffff00734d5ec` = `_kern_feature_override_apply`
2. `fffffff0073e8df0` = `_static_if_tests_setup`

“盖章”探针（把循环里的 `mov x0,x19` 换成 `stur x21,[x21,#-8]`）证明：**第 1 项被调用过，第 2 项没有**。同时 `gVirtBase / gPhysBase`（`8c31d5108 / 8c31d5118`）仍为 0 → `arm_vm_init` 还没到；内核日志仍是 0 字节。

未定论的细节：盖章落点比预期偏 2 字节（写到 `A1A` 而非 `A18`），说明表基址可能被内核挪过，只有结论（第 1 项死、第 2 项没跑）成立。

## 7. UEFI 侧的两个硬结论

- **USB**：miro 的 eUSB2 PHY 不能被 OpenCore 的驱动碰，只初始化 DWC3 控制器即可（`OcUsbLib.py` 三处改动），否则报 `no USB driver for this phone`。
- **UFS**：`ufshc@1d84000` 是 UFSHCI 4.0 + MCQ，本仓库零处理，三轮探针全部超时（`reg 0x08 = 0x400`）。这也是“只能跑 RAM 里的东西”的根本原因之一。

## 8. 板级文本必须是 LF

`board-*.txt` 用 CRLF 会被 loader **静默丢弃**，不报错、不提示。
