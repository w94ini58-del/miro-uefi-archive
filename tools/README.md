# tools

## `py/` — 离线分析（在 PC 上跑，需要 `capstone`）

三个脚本都读**从 boot.img 里解出来的 Mach-O 内核**，路径用环境变量 `XNUKERNEL` 指定（不设则读当前目录的 `kernel.macho`）：

```powershell
$env:XNUKERNEL = "C:\path\to\kernel.macho"
```

| 脚本 | 作用 |
| --- | --- |
| `a64dis.py <hexVA> <hexLen>` | 反汇编指定 VA 区间（自动做 VA→fileoff） |
| `sym.py <hexVA> ...` | Mach-O 符号查询，输出 `symbol+0xNN` |
| `cpmap.py` | 扫全 `__TEXT_EXEC`，列出所有 `_loader_checkpoint` 调用点及其 id |
| `findcp.py` | 早期粗糙版检查点扫描，**已弃用**，留作对照 |

例：`python a64dis.py fffffff00755232c 900`、`python sym.py fffffff00739487c`。

## `ps1/` — 上机（Windows + platform-tools）

| 脚本 | 作用 |
| --- | --- |
| `round1.ps1` | 主入口：`reboot bootloader` → `fastboot boot` → 等 `UEFI000001` → push payload → `start` → 收日志。参数 `-Serial/-Img/-Payload/-Tag/-KernelWait/-SkipBoot` |
| `cp-sweep.ps1` | checkpoint 批量扫描（`-List` 必须是字符串再 split） |
| `live-peek.ps1` | 批量 `peek` 并解析成地址表 |
| `probe.ps1`、`run-peek.ps1`、`wait-boot-b3.ps1`、`try-kernel.ps1` | 早期单用途脚本，留作参考 |

单条命令里如果带 150 s 轮询会碰到 5 分钟工具上限，所以轮询要拆成两段。

## `sh/` — 构建与 UEFI 内探测片段

在 WSL（`C:\Windows\System32\wsl.exe -d Ubuntu`）里跑：打 payload（`mkpayload.py`）、打 loader、包 UEFI 镜像、UFS 探针、checkpoint 测试等一次性命令。按序号顺序看就是当时的工作流。
