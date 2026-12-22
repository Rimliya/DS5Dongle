# DS5Dongle · Pico 2 W 双模式手柄接收器

[English](README.EN.md)　·　[下载 M4 固件](https://github.com/Rimliya/DS5Dongle/releases/download/gip-m4-r1/DS5Dongle-GIP-pico2_w-M4.uf2)　·　[下载控制台](https://github.com/Rimliya/DS5Dongle/releases/tag/gip-m4-r1)　·　[编译 M4 固件](docs/GIP-BUILD.md)　·　[使用指南](docs/GIP-M4.md)

用 Raspberry Pi Pico 2 W 把 DualSense 无线连接到 Windows 11 电脑。支持手柄原生功能的游戏可以直接用 DualSense 模式。遇到只认 Xbox 手柄的游戏，同时按住 **Create + Options 约 2 秒**，切到 Xbox One 模式。再按一次组合键即可切回。

**固件、P4 通信协议和 DS5Profiles 命令行工具开源。** Windows 控制台免费闭源，按需安装。手柄输入和板载配置无需控制台常驻。

> [!IMPORTANT]
> M4 面向 Windows PC 内部测试，不支持 Xbox 主机。GIP 使用非唯一的[共享测试 PID `1209:000E`](https://pid.codes/1209/000E/)，仅限内部测试，禁止用于生产、销售或分发的设备。

## 下载 M4 固件

**[直接刷入的 UF2](https://github.com/Rimliya/DS5Dongle/releases/download/gip-m4-r1/DS5Dongle-GIP-pico2_w-M4.uf2)**　·　**[固件完整包 ZIP](https://github.com/Rimliya/DS5Dongle/releases/download/gip-m4-r1/DS5Dongle-GIP-M4.zip)**　·　[固件 SHA-256](https://github.com/Rimliya/DS5Dongle/releases/download/gip-m4-r1/DS5Dongle-GIP-M4-SHA256SUMS.txt)　·　[许可与来源](docs/GIP-THIRD-PARTY.md)

- **第一次使用**　先备份原有设置。断开 Pico 2 W 电源，按住板上的 **BOOTSEL** 接入 USB，看到 RP2350 磁盘后松开。只把 `DS5Dongle-GIP-pico2_w-M4.uf2` 复制到磁盘，等它自动消失，再按[首次连接说明](docs/GIP-M4.md#刷入与首次确认)配对手柄。
- **已经刷过 M4**　如果版本和校验值相同，无需重刷。完整包与单独下载的 UF2 相同，另附命令行工具、示例、第三方许可和 MPL 音频源码。直接下载 UF2 时也请保留这些声明。

## 下载 Windows 控制台 0.4.3

**[安装版 MSI](https://github.com/Rimliya/DS5Dongle/releases/download/gip-m4-r1/DS5Dongle-Console-0.4.3-win-x64.msi)**　·　**[便携版 ZIP](https://github.com/Rimliya/DS5Dongle/releases/download/gip-m4-r1/DS5Dongle-Console-0.4.3-win-x64-portable.zip)**　·　[SHA-256 校验值](https://github.com/Rimliya/DS5Dongle/releases/download/gip-m4-r1/DS5Dongle-Console-0.4.3-SHA256SUMS.txt)　·　[免费使用许可及第三方声明](https://github.com/Rimliya/DS5Dongle/releases/download/gip-m4-r1/DS5Dongle-Console-0.4.3-LICENSES.txt)

两种版本任选其一。需要 Windows 11 x64、[.NET 10 桌面运行时 x64](https://dotnet.microsoft.com/zh-cn/download/dotnet/10.0) 和 [Microsoft Edge WebView2 运行时](https://developer.microsoft.com/microsoft-edge/webview2/)。本版未签名，建议下载后使用 PowerShell 的 `Get-FileHash` 与校验清单核对。

- **安装或升级**　先从托盘退出旧版，直接运行新版 MSI。升级会保留当前的开机自启动设置和已有的快捷方式。若旧版升级时已丢失自启动，请在托盘菜单中重新勾选。便携版请完整解压后运行 `DS5Dongle.exe`。
- **固件下载**　从「诊断 → 连接与使用指南」也能打开 M4 发布页。已刷入本版 M4 的接收器可直接连接。控制台不会刷机或安装驱动。
- **只想用开源工具**　可以直接使用固件完整包里的 `tools/DS5Profiles.exe`，也可以[单独编译 DS5Profiles](docs/GIP-M4.md#先离线看配置)。命令行和图形界面共用[配置文件格式](docs/GIP-M4-协议.md)与[示例](examples/)。

![控制台工作台，可查看输入状态、切换模式和调整灯带](docs/images/console-workbench.png)

## Xbox 增强档怎么用

**在 DualSense 原生模式读写配置，切到 Xbox 模式使用增强效果。** 摇杆校准在两种模式下都生效。切换模式会让 USB 手柄和音频短暂断开，建议先切好再打开游戏。

1. 在「Xbox 增强档」里进入「档位管理」，先备份四档。原生按键和灯光设置需要另外导出。
2. 选择一个档位，试用预设或调整参数。点「临时应用」，再点「设为当前」。不写入闪存的改动会在断电后丢失。
3. 按住 **Create + Options** 切到 Xbox 模式。开启切档快捷键后，同时按住 **L3 + R3** 和十字键 **上、右、下、左** 中的一个约 0.7 秒，分别选中 1、2、3、4 档。
4. 满意后切回原生模式，核对档位再点「写入闪存」。启动档、切档快捷键和档位灯需要另外保存。

| 想实现的效果 | 使用方式 | 最低版本 |
| --- | --- | --- |
| 游戏只震握把，食指也能感到反馈 | 在 Xbox 模式使用智能震动补偿，游戏接管扳机时自动让出 | M2 R4 |
| 两种模式共用摇杆校准 | 修正中心、内外死区和响应曲线 | M3 |
| 举枪后微调准星 | 用体感叠加右摇杆输入，可设置按住 L2 时生效 | M3 |
| 调整按键与档位 | 自定义 Xbox 按键映射，按组合键切档，用灯色区分档位 | M3 |
| 调整扳机手感 | 分别设置阻力、突破点、短后坐或短行程，可让 L2 控制 R2 效果 | M4 |
| 按游戏自动选档 | 在电脑上启用游戏联动，按本机进程名匹配规则 | M2 R4 |

游戏联动默认关闭，需要保持控制台或 `DS5Profiles watch` 运行。自动切到 Xbox 模式需要另行允许。处于 Xbox 模式时无法直接写档，可用实体快捷键切档，或先返回原生模式。

![Xbox 增强档示例，L2 持续阻力和 R2 后坐](docs/images/console-trigger.png)

## 开发与许可

- [编译、测试和已知限制](docs/GIP-BUILD.md) · [固件实现](src/gip/) · [P4 协议](docs/GIP-M4-协议.md) · [命令行工具](tools/DS5Profiles/)
- [MIT 许可](LICENSE) · [MPL 2.0 音频文件](src/audio.cpp) · [依赖与来源](docs/GIP-THIRD-PARTY.md) · [旧版 R3 记录](docs/GIP-M2.md)

本项目从 [awalol/DS5Dongle](https://github.com/awalol/DS5Dongle) 独立维护，感谢上游作者和贡献者。上游的[标准固件说明](https://github.com/awalol/DS5Dongle/blob/3c4377489e31469c2d259f0f5487108f5bd864a3/README.md)仍可查阅。控制台单独分发，相关产品名称和商标归各自权利人所有。
