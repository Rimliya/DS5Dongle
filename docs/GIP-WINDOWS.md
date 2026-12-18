# Pico 2 W · Windows 11 手工验收

**全部硬件项均为 UNVERIFIED。** M1 是单独刷入的输入测试版。用同一块 Pico 2 W 和同一根 USB 数据线测试，完成后可以手工刷回 standard。仅在自己的测试环境使用 `1209:000E`，它是[共享的内部测试编号](https://pid.codes/1209/000E/)。不要把使用该编号的设备用于分发、销售或量产。

## 1. 记录无设备基线

拔下 Pico，断开其他手柄和接收器，避免 DualSense 直连 Windows。退出可能接管输入的程序。解压交付包，在包含两个 UF2 的目录打开 PowerShell。以下命令只核对文件和读取系统状态。

```powershell
Get-Content .\SHA256SUMS.txt
Get-FileHash .\*.uf2 -Algorithm SHA256 | Format-List Path,Hash
.\tools\test-gip-windows.ps1
```

核对两个文件的完整散列，任何不符都先停止。脚本默认只查一次。记录 OS 构建号、驱动规则、设备数量及 XInput 槽位。无设备时显示 `UNVERIFIED` 是预期结果。若已有相同 VID/PID，先隔离其他设备。原版使用另一套 USB 描述符，不能用此脚本判定原版成败。

## 2. 只手动刷入一份 UF2

1. 如板上已有其他用途的固件或重要设置，先保留原有恢复文件、记录配置。此处的 standard 只能恢复本次基线程序，不能恢复先前的私有固件或已经更改的配对数据。
2. Pico 断电，按住板上的 **BOOTSEL** 再接入 USB 数据线，出现 **RP2350** 可移动卷后松开。确认是 Pico 2 W。若仅显示 RPI-RP2，先核对是否为旧款 RP2040。可参考 [Raspberry Pi 的 BOOTSEL 说明](https://www.raspberrypi.com/documentation/microcontrollers/pico-series.html)。
3. 将 `DS5Dongle-GIP-pico2_w-M1-3c43774.uf2` 单独复制到该卷根目录。等待复制完成、卷自动消失并重启。不要运行清空 Flash 的 UF2，不要把两个镜像一起复制。
4. 先保持手柄关机。M1 在 USB 上独立出现，目标是在收到主机 START 后给出空闲输入。此时就可以检查枚举。

## 3. 分开判断 PnP、驱动和 XInput

再次运行 `.\tools\test-gip-windows.ps1`。同时打开设备管理器，按连接查看新设备。在属性的“详细信息”页检查硬件 ID、兼容 ID、匹配设备 ID 和服务。以下为目标和本机驱动文件给出的预期，待实机核实。

| 层次 | 通过条件 | 未通过时记录 |
| --- | --- | --- |
| USB | 新增且只有一台 `USB\VID_1209&PID_000E\…`，产品串 `Pico 2 W GIP M1`，无未知设备 | 换直连的数据口或数据线复核，记录设备状态、问题代码与产品串 |
| 驱动 | 兼容 ID 包含 `USB\MS_COMP_XGIP10`，设备工作正常，问题码 0。本机预期为 `XboxComposite` / `dc1-controller.inf` / `dc1-controller`，上层筛选器 `xboxgip` | 保存驱动提供商、版本、匹配 ID、问题代码。显示名可能是 Xbox Gaming Device 或系统本地化名称 |
| 游戏输入 | 相对基线新增 XInput 槽位，手柄未连接时应为空闲状态，拔下 Pico 后对应槽位消失 | 只有 USB 名称或设备管理器正常仍不足以通过。检查是否已有四个槽位、其他手柄或映射程序占用 |

驱动信息因系统版本而异。可用下列只读命令确认绑定。结果中的实例路径含设备序列号，对外反馈前请遮盖。

```powershell
Get-PnpDevice -PresentOnly |
    Where-Object { $_.InstanceId -like 'USB\VID_1209&PID_000E\*' } |
    ForEach-Object { pnputil /enum-devices /instanceid $_.InstanceId /drivers }
```

若缺少 XGIP10，优先检查 `0xEE` 字符串、`0x90 / wIndex=4` 兼容 ID 请求和 Windows USB 描述符缓存。若驱动已匹配但没有槽位，重点查 Hello、Metadata 分片及确认、START、状态与第一帧。可对照已有的 USB 分析仪记录，首次连接可能请求元数据，缓存命中可能直接 START。不要强绑其他驱动、改注册表、关签名检查或尝试认证中继。记录失败停在哪一层即可。

## 4. 无线输入

1. 让 DualSense 离开 USB 线。首次使用时，手柄关机后按住 **Create** 并按住 **PS**，直到灯条闪烁，靠近 Pico。参照 [Sony 配对手势](https://www.playstation.com/en-au/support/hardware/pair-dualsense-controller-bluetooth/)。这一步由 Pico 发起搜索，无须把手柄添加到 Windows 蓝牙。
2. 曾配对的手柄可先单按 PS。若开机搜索已结束且未连接，短按一次 Pico 的 BOOTSEL 重新搜索。**运行时长按约 1.5 秒会清除配对**。已有连接时单击会先断开，必要时待断开后再单击。
3. 在 PowerShell 执行下列采样。存在多个槽位时可在辨明后追加 `-Slot 0` 至 `-Slot 3`。脚本调用系统 [XInputGetState](https://learn.microsoft.com/en-us/windows/win32/api/xinput/nf-xinput-xinputgetstate)，默认无连续采样，上限 120 秒，结束后自行退出。约 20 ms 的采样间隔用于人工检查，不可用来测量固件回报率或延迟。

```powershell
.\tools\test-gip-windows.ps1 -Seconds 60
```

按下、保持约一秒、松开，逐项对照。转动两根摇杆一整圈，分别压到底两个扳机，再同时按下，最后松开所有控制。

| DualSense | XInput 预期 |
| --- | --- |
| 十字键 ↑ ↓ ← → | `0001 / 0002 / 0004 / 0008`，斜向为相邻两位组合 |
| Options / Create | Menu (Start) `0010` / View (Back) `0020` |
| L3 / R3，L1 / R1 | `0040 / 0080`，`0100 / 0200` |
| × / ○ / □ / △ | A `1000` / B `2000` / X `4000` / Y `8000` |
| L2 / R2 | LT / RT 两个独立的 0–255 数值，回弹后接近 0 |
| 左右摇杆 | LX、LY、RX、RY，向右和向上为正。中心接近 0，满量程理论范围 −32768 至 32767，记录实际漂移和范围 |

完整按过上述数字键后，按位或的 `Observed button mask` 预期为 `0xF3FF`。仍需逐键核实映射和松开归零。观察 `packet` 随状态变化，不要求静止时递增。`joy.cpl` 只能辅助看按键和摇杆，旧式 DirectInput 可能把两个扳机放在同一轴上。PS、静音、触摸、陀螺仪、震动、扳机反馈和音频不在 M1 的 Xbox 输入范围内。

## 5. 断线、恢复和回滚

- 重新开始一分钟采样。保持一个按键或摇杆偏转时短按一次板上 BOOTSEL。确认蓝牙断开后键值、轴和扳机全部回零，Pico 的 USB 设备及槽位保留。单按 PS 重连后重新操作，应能恢复且无卡键。
- 静置至少 60 秒后复测。再进行三次拔插，核对每次只多一个当前设备及槽位，拔出后恢复基线。GIP 设备 ID 每次冷启动重新生成，设备实例路径可能变化。再测一次 Windows 睡眠与恢复，记录是否需要重插。M1 不提供远程唤醒。
- 按第 2 节手工刷入 `DS5Dongle-pico2_w-standard-3c43774.uf2` 即可回到原生 DS5。原生固件未连接手柄时可能隐藏 USB 或只显示唤醒键盘。配对后检查 HID、UAC 播放与麦克风、触觉、扳机、灯效、唤醒和重连。回报率需在相同设置与输入负载下比较 USB 总线记录。
- 建议保留 Windows 构建号、手柄型号和固件、两份 UF2 散列、PnP 与 XInput 基线/插入/拔出输出、实际按键掩码、轴极值、扳机峰值、断连回零和恢复结果。每项独立记录 PASS / FAIL / UNVERIFIED。

实现边界、已知问题和完整构建证据见 [M0 / M1 技术记录](GIP-M0-M1.md)。
