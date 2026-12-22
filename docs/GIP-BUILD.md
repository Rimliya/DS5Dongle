# 在 Windows 上构建 M4

[返回首页](../README.md) · [使用与回退](GIP-M4.md) · [P4 协议](GIP-M4-协议.md) · [许可和依赖](GIP-THIRD-PARTY.md)

适用于 **Raspberry Pi Pico 2 W**。默认的 CMake 配置仍是上游原生模式。下面的脚本显式开启可切换的 GIP 模式。它只编译和测试，不会访问接收器或自动刷机。

> [共享测试标识 `1209:000E`](https://pid.codes/1209/000E/) 不具有唯一性，仅限内部测试。不能将使用这个标识的设备用于生产、销售或分发。如需验证同一版本，可直接下载[预编译 M4](https://github.com/Rimliya/DS5Dongle/releases/download/gip-m4-r1/DS5Dongle-GIP-pico2_w-M4.uf2)和[完整包](https://github.com/Rimliya/DS5Dongle/releases/download/gip-m4-r1/DS5Dongle-GIP-M4.zip)。面向其他硬件或分发设备前，须核对 USB 标识和[依赖许可](GIP-THIRD-PARTY.md)。

## 准备环境

本次构建使用 Windows x64、Arm GNU Toolchain 15.2.Rel1（`arm-none-eabi`）、CMake 3.31、Ninja 1.13、Git 和 Python 3.15。把各工具的可执行文件目录加入 PATH。完整验证还使用 MinGW GCC/G++ 14.2 和 .NET 10 SDK x64。

从一个空目录打开 PowerShell。请用 Git 克隆，GitHub 自动生成的源码压缩包不包含 WDL 和 Opus 子模块。

```powershell
git clone --recurse-submodules --branch gip-m4-r1 https://github.com/Rimliya/DS5Dongle.git
Set-Location DS5Dongle
git clone --branch 2.3.1 --depth 1 https://github.com/raspberrypi/pico-sdk.git .deps/pico-sdk
git -C .deps/pico-sdk submodule update --init --recursive
git -C .deps/pico-sdk/lib/tinyusb fetch --depth 1 origin 98741b55959564746998d0453c32d87064629d7c
git -C .deps/pico-sdk/lib/tinyusb checkout --detach 98741b55959564746998d0453c32d87064629d7c
$env:PICO_SDK_PATH = (Resolve-Path .deps/pico-sdk).Path.Replace('\','/')
python -B tools/build-gip-stages.py --stage m4
Get-FileHash build/m4-work/m4/ds5-bridge.uf2 -Algorithm SHA256
```

已安装 SDK 时也可以指定现有的 `PICO_SDK_PATH`。初次构建会按需获取 picotool，已有本地缓存时可设置 `PICOTOOL_FETCH_FROM_GIT_PATH`。编译日志在 `build/m4-work/logs`。构建日期和编译环境不同可能改变哈希。

| `--stage` | 输出 |
| --- | --- |
| `standard` | 原生固件，无 GIP |
| `m1` | 早期 GIP 输入测试 |
| `r4` | M2 R4 双模式、四档和震动补偿 |
| `m3` | 增加摇杆、体感和映射 |
| `m4` | 包含上述双模式功能和自适应扳机，版本串 `3c43774-gip-m2-m4` |

## 完整验证

```powershell
python -B tools/build-gip-stages.py
.\build\m4-work\cli\DS5Profiles.exe show .\examples\02-auto.json
.\build\m4-work\cli\DS5Profiles.exe watch .\examples\games.example.json --dry-run
```

完整命令会编译五种固件、检查镜像和 SRAM 布局、执行 13 项主机测试，并以三个 TinyUSB 模拟设备验证命令行工具和跨版本回退。只使用开源命令行工具时，可以[单独构建](GIP-M4.md#先离线看配置)，无需安装控制台或编译固件。

## 验证范围

- 在同一构建环境下，公开源码编出的 R4、M3、M4 镜像分别与先前的内部候选版本逐字节一致。M4 本次构建的 SHA-256 为 `c70dacf42d639a5d46eaefbfd337ae30fbcca123e015144661bc112bb555ab43`。
- 普通 DualSense、Pico 2 W 和 Windows 11 的首轮 M4 实测覆盖模式切换、按键、摇杆、四档切换、双侧补偿、体感输入、左侧阻力、右侧后坐和联动突破。一次后台测试只有握把震动，前台复测才确认两侧扳机。测试使用临时配置，结束后恢复原档。
- 尚未完成设备闪存写入、掉电恢复、真实游戏联动、长时间运行、休眠重连、完整音频体验及 DualSense Edge 的实机验收。独立的 R4 和 M3 镜像只做了软件验证。控制台已在 Windows 上实测从 0.4.2 升级至 0.4.3，验证了开机自启动设置、开始菜单快捷方式和用户数据的保留。
