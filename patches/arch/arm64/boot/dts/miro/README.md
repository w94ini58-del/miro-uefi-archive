# Xiaomi Redmi K80 Pro (miro) (`miro`)

| | |
| --- | --- |
| Device | Xiaomi Redmi K80 Pro (miro) |
| SoC | CHIP (sm8750); `soc.dtsi` |
| State | 内核能进入 `_arm_init` 并被卡在 `_kern_feature_override_apply`；未进入用户态（2026-12-19，xnu-uefi v0.8.0） |

Nothing in the procedure writes to the phone's storage. It is started with `fastboot boot` and runs
from RAM; a reboot brings Android back. It needs an unlocked bootloader.

## State

| What | Feature / boot argument | State |
| --- | --- | --- |
| Boot to the home screen | none | 未达成 |
| 点屏（UEFI 自己的 framebuffer） | `loader.fb-base` | 已在真机看到（`1440 x 3200 at fc800000`） |
| UEFI 内 adb | UEFI > Usb（`usb-driver` 条目） | 已可用（设备名 `UEFI000001`） |
| 内核进入 C 代码 | `common_start` 返回地址补丁 | 已确认（`_arm_init` 栈帧有真数据） |
| 通过静态初始化 | — | **卡住**（第 1 项 `_kern_feature_override_apply`） |
| Touch | | 未试 |
| Buttons | `buttons-pmic` / `buttons=1` | 未试 |
| Brightness | `backlight { }` / `backlight=` | 未试（面板参数已有） |
| GPU / Sound / Camera / Wi-Fi | | 未试 |

## Where the values come from

`loader`、`platform`、`buttons`、`rtc`、`backlight` 的值来自真机的 Android 设备树（dump 在 `8c7a68000`，len `0x3d6c`）
与 loader 自己打印的 framebuffer 信息。设备树本体不入库。

## What a boot needs besides this package

the UEFI port（本仓库 `patches/` 的 loader 修改）+ 一份 Darwin 内核（来自 upstream 的 release kit）+ 一个 ramdisk
（当时是 32 MB 全零占位，所以即使越过当前卡点也挂不上 root）。

## Notes

- UFS 完全没通（UFSHCI 4.0 / MCQ），所以任何需要从存储读东西的做法都做不了。
- 面板是 `qcom,mdss_dsi_o11u_42_02_0a_dsc_cmd`，但 `dcs` 亮度需要 sm8750 的 gcc/dispcc 寄存器偏移，当时没填完，所以用的 `soft`。
