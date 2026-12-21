# DS5Dongle-GIP M2 · 控制台 0.2.0 与可选 R3

> 这是 [R3 与控制台 0.2.0](https://github.com/Rimliya/DS5Dongle/tree/gip-m2-r3) 的历史记录。下文中的旧目录和构建命令对应当时的标签。当前版本请看 [M4 指南](GIP-M4.md)。

**先装控制台就能用原来的 R2。** 原生模式能看电量，Xbox 模式能看蓝牙连接、GIP 握手和震动计数。需要 Xbox 模式电量时再手动刷 R3。R3 实机表现、应用和手柄联调以及普通安装和卸载均为 **UNVERIFIED**。本地构建于 2026-12-18，目标为 Raspberry Pi Pico 2 W 和 Windows 11 x64。

## 文件怎么选

工作区的 `build/` 下分别存放应用和固件。控制台内置中文离线配置页。MSI 和 ZIP 仅需选一个。

| 目录 | 文件与用途 |
| --- | --- |
| `DS5Dongle-Console-0.2.0` | `DS5Dongle-Console-0.2.0-win-x64.msi` 为当前用户安装。`-portable.zip` 全部解压后运行 `DS5Dongle.exe`。另有独立的 `DS5Dongle-Console.html`，在 Edge 或 Chrome 中打开 |
| `DS5Dongle-GIP-M2-R3` | `DS5Dongle-GIP-pico2_w-M2-R3.uf2` 为电量试验版。目录中只有一个 UF2 |
| `DS5Dongle-GIP-M2-R2` | `DS5Dongle-GIP-pico2_w-M2-R2.uf2` 为用户实测过四路短震动的双模式版，可回退 |
| `DS5Dongle-GIP-M0-M1` | `DS5Dongle-pico2_w-standard-3c43774.uf2` 为未经修改的上游标准版。目录内另一个带 M1 的文件是早期独立协议试验版 |

MSI 未签名。校验值见各自的 `SHA256SUMS.txt` 或 `support/MANIFEST.sha256`。可用 PowerShell 的 `Get-FileHash -Algorithm SHA256 -LiteralPath <文件路径>` 复核。应用需要 .NET 10 Desktop Runtime x64 和 Edge WebView2 Runtime，本机编译及离屏界面测试已使用它们。安装不会刷写固件。应用没有驱动、服务、启动任务、云端账号和更新下载器。游戏和实体切换在完全退出控制台后仍由固件负责。

## 使用和验收顺序

1. 先保持已有固件。装好后从桌面或开始菜单打开控制台，连接一个 Pico 并打开手柄。原生模式应自动读取设备和 v5 设置。先导出 JSON 备份。关闭主窗口默认收起到托盘，左击图标显示可拖动的置顶浮窗，双击返回主窗口。右键可调整提醒、收起行为或退出。Windows 勿扰模式可能阻止气泡通知。
2. 比较主窗口、托盘数字和浮窗。原生模式为蓝色，Xbox 为绿色，低电量为橙色。放电至 20% 或以下应提醒一次。接上充电线后观察充电中和满电状态。只给手柄充电时建议使用独立电源，以免引入第二个 USB 游戏控制器。每档约 10%，无法提供逐点百分比。手柄关闭后应清空上次读数，恢复后应重新取值。
3. 同时按住触摸板**左边的 Create 和右边的 Options** 小键约 2 秒，再松开两键。PS 键不参与。等待 USB 重连。在原生模式也可点击“切换到 Xbox One”并确认。切回请用实体组合键。短按仍传给游戏，长按生效前游戏也可能打开菜单。切换前请暂停游戏并导出未保存草稿。
4. Xbox 模式观察 `XboxComposite`、`START`、元数据 `194 / 194` 和绿灯。按动面键、方向、两摇杆、L2/R2，确认控制台和 `joy.cpl` 有反应。R2 显示电量未知是预期行为。关闭并重开手柄，在 Pico 仍有 USB 枚举的情况下也应分别报告蓝牙断开和重连。
5. 如需 R3，请先退出控制台。在固件运行时连续短按三次 BOOTSEL，或拔线后按住 BOOTSEL 插线，看到 RP2350 卷再松手。只复制 R3 目录内的 UF2，等盘符自动消失。运行时**不要长按 BOOTSEL**，约 1.5 秒会清配对。单击为配对或切换配对对象，双击为重启。应用没有 BOOTSEL 指令。若要回退，用相同步骤单独复制 R2 或标准版。
6. 重启默认进入原生模式，在诊断页核对 `3c43774-gip-m2-r3`。记下原生电量，切入 Xbox，等几秒后复核电量档位、充电方向、关机清空、重连刷新。在无其它游戏手柄时退出再打开控制台，确认初始即在 Xbox 也能读取。建议分别在主板 USB 口和日常使用的集线器测试。只验证 USB 枚举不足以验收电量。
7. 暂停其他游戏和震动程序，手握手柄、指尖轻搭 L2/R2，保持窗口前台，分别点击“左右主震动”和“L2 / R2 震动”。每组先左后右，各约 450 ms。切到诊断查看 GIP 指令、蓝牙入队及错误计数，停振后四路当前值应全零。保持短时测试即可。失焦后应停测。若有持续震动，立即关闭手柄，保留诊断信息后回退。
8. 再按组合键切回原生，检查 HID、扬声器与麦克风端点。分别测试音频播放、录音、音频触觉、触摸板、快捷键、自适应扳机与原生回报率。对比应用完全退出、收起到托盘、前台显示三种状态。若应用无响应，确认没有程序独占手柄，再点“检查设备”。USB 重新枚举后部分游戏或音频应用可能需要重新选设备。
9. 原生模式先只改灯色并“临时应用”，检查读回后恢复。确需持久化时再“写入闪存”，保持供电，重新上电确认。测试 USB 相关选项时按界面提示重连。完成后右键托盘退出。卸载从 Windows“已安装的应用”操作。偏好和 WebView2 缓存保留在 `%LOCALAPPDATA%\DS5Dongle-GIP`。

在仓库根目录或 R3 的 `support` 目录执行以下只读检查。前三行用于 Xbox，最后一行在切回原生后单独运行。检测槽位时先断开其他手柄。`tools/test-gip-rumble.ps1` 会主动输出震动，仅在已准备好进行实物测试时手动运行。

```powershell
.\tools\test-gip-windows.ps1 -Seconds 15
.\tools\read-gip-status.ps1
.\tools\read-gip-status.ps1 -Motor
python -B tools/measure-ds5-windows.py --seconds 10
```

## 本机证据与限制

| 构建 | 已观察的结果 | 尚未验收 |
| --- | --- | --- |
| 独立 M1 R2 | 刷入后实测 XboxComposite 问题码 0，194/194、2 ACK、1 START、0 超时、0 USB 错误，完成 GIP 输入 5393 帧。XInput 槽 0 观察到掩码 `0xF3FF`、LT/RT 峰值各 255 和四轴变化。原始记录见 `support/previous/m1r2` | 第一版 M1 曾经绑定驱动但没有 XInput 槽位，失败的确切环节 **UNVERIFIED**。独立 M1 R2 仅用于输入和握手对照 |
| M2 初版 | Windows 11 26H2 26300.10066 上原生 HID、扬声器和麦克风端点出现。切入 Xbox 后 `USB\MS_COMP_XGIP10` 匹配 `dc1-controller.inf` 10.0.26100.9818，服务 `dc1-controller`、上层筛选 `xboxgip`，问题码 0。G2 记录 194/194、2 ACK、1 START、0 超时、0 USB 错误。XInput 槽 0 采样 18 秒，14 个按钮合并掩码 `0xF3FF`，LT、RT 峰值 255，两摇杆均变化。切回后原生设备返回，F6 记录切换 2 次、蓝牙掉线 0 次。实物灯条绿、金、蓝 | 摇杆全行程、实际音频效果、Edge 真机、长时间运行 **UNVERIFIED**。初版没有 GIP 震动转发 |
| M2 初版原生模式 | Windows 用户态 10 秒共收到 10001 份 64 字节 ID 01，间隔折算 1000.00 Hz。p50 1.000 ms，p95 1.033 ms，p99 1.068 ms，最大 2.114 ms。SensorTimestamp 变化率 641.10 Hz | 不能据此推算蓝牙采样率、总延迟或 R2/R3 的回报率。R2/R3 原生实测速率 **UNVERIFIED** |
| M2 R2 | 本机 09:28 记录 G2 Active。先前游戏只发送 `LT/RT/L/R = 0/0/100/100`。前台四路复测 09:33:32，主电机走 XInput，扳机走 Windows.Gaming.Input，GIP 计数 14→25，蓝牙入队 4→12，错误 0，最终四路为 0。用户确认本次手感正确 | 不同游戏是否发送独立扳机指令、长时间震动和控制台内置测试的实物手感 **UNVERIFIED**。脚本原始日志保留了早期未发现手柄和后台输出无效的尝试 |
| M2 R3 | 固件已构建，主机模拟覆盖 256 种电源字节、断开清空和 G2 兼容。M2 R2 的真实状态样本在新控制台解码为连接且电量未知 | **UNVERIFIED**，未刷入。电量、握手、灯条、震动、重连和性能均需在此版本重测 |
| 控制台 0.2.0 | 应用和测试项目 Release 构建均 0 警告 0 错误，8 项协议测试、Edge 22 项离线操作和 18 项桌面通信模拟通过。Windows USB 接口至父集线器查询通过。WebView2 离屏测试覆盖 R2、R3、异常值、离线、诊断和阻止外部导航。托盘与浮窗验证六种状态。MSI 管理解包，简体中文、当前用户、两个快捷方式及 HKCU 检查通过。MSI、便携版与发布目录的 13 个文件逐字节相同。解包副本的离屏测试通过，产品登记未改变 | 测试时未检测到 Pico。应用连实物、系统气泡能否显示、长时间占用、真实的安装升级卸载 **UNVERIFIED**。模拟图均来自测试数据 |

MSI 文件的 SHA256 为 `a010d6be64d8c91941c96f7ddebff5a338a7d030226a01aa9e750e624409ed43`。控制台目录的 `support/logs`、`support/screenshots` 收录应用证据。R3 目录的 `support/previous` 是先前的手动实测记录，`support/logs` 记录本轮编译和模拟测试。保留旧阶段报告中的原始验证状态，更新后的结论以本页为准。

## 原理与风险

### 动态切换

在完整 standard 上打开 `DS5_GIP_M2`，和独立的 M1 编译选项互斥。`src/gip/mode.cpp` 从蓝牙原始帧读取实体键，间隔超过 150 ms 会重新计时。保持 2 秒后锁定到两个键都松开。退出时释放手柄、键鼠和执行器，预留 36 ms 发送窗口，再在主循环卸载 TinyUSB、等待 300 ms 后以新描述符重建。使用 BTstack 单次定时器。无系统重启或持久模式写入。8 秒未收到 USB SET_CONFIGURATION 时回退一次，此项不判断 START 和实际游戏输入。原生音频会话在离开时结束，切回后由主机重新打开。

原生模式保留 DualSense / Edge、USB 音频、触摸、配置、键盘和可选鼠标。Xbox 模式单独枚举 GIP，端点间隔 4 ms。START 时覆盖灯条为 `#00C024`，切回时恢复原生设置，未锁定的灯色还会被游戏改变。Windows PC 的枚举推理与测试条件见 [M1 R2](GIP-M1-R2.md) 及微软的 [MS-GIPUSB 第 5.1 节](https://learn.microsoft.com/en-us/openspecs/windows_protocols/ms-gipusb/a9992580-283a-4aeb-94ed-dd9d7c9e7359)。未实现主机认证、认证模拟或转发，不支持 Xbox 主机。Windows 版本、驱动缓存、设备独占和其他 Xbox 控制器可能影响识别。`1209:000E` 仅供[内部测试](https://pid.codes/1209/000E/)，不得用此标识对外发售或分发设备。

### 震动与电池

- [Direct Motor Command](https://learn.microsoft.com/en-us/openspecs/windows_protocols/ms-gipusb/ee8c5b28-e8da-4cc4-bb48-17781b8371af) 的 `0x09` 在 `src/gip/rumble.cpp` 分别处理 LT、RT、左右主电机，支持掩码、延时、持续时间和重复。复用蓝牙 `0x31`、序列号和 CRC。根据 Edge 或固件版本选择增强震动。DualSense 的扳机用 `0x26`、30 Hz 和八档幅度近似，`0x05` 停止，不能保证和 Xbox 原装扳机手感相同。普通 [XInput 双电机](https://learn.microsoft.com/en-us/windows/win32/api/xinput/ns-xinput-xinput_vibration) 不会联动 L2/R2。桌面测试单独请求 [Windows.Gaming.Input 的四个通道](https://learn.microsoft.com/en-us/windows/uwp/gaming/gamepad-and-vibration)，退出或失焦仅停止本应用发起的脉冲。
- 原生模式从 64 字节 HID 输入报告的下标 53 读取电量，含首字节报告 ID。R3 只在读取 USB 字符串 `0xF0` 时使用最近一帧蓝牙电源字段，沿用 G2 的 20 字节结构。第 18 号字节的低 3 位仍是连接、OUT 已准备、USB 已打开。高 5 位的 0 表示无数据，1–11 表示放电 0–100%，12–22 表示充电 0–100%，23 为满电，24–26 为电压、温度或其他充电异常，31 为无效值。断开时清空。`0xF1` 的 R1 仍为震动诊断，使用“刷新状态”读取新计数。
- 桌面应用从 Windows [设备实例](https://learn.microsoft.com/en-us/windows-hardware/drivers/install/devpkey-device-instanceid) 和 [总线地址](https://learn.microsoft.com/en-us/windows-hardware/drivers/install/devpkey-device-address) 定位父集线器，核对产品名后只读描述符。该方案只把 Xbox 电量提供给本控制台和诊断脚本，未添加 USB 接口、游戏输入包字段、蓝牙查询或固件定时轮询。Windows 系统面板、游戏、DSX 和浏览器不会因此自动获得同一读数。
- 设备变化和恢复使用 Windows 通知。USB 未枚举时没有常规状态轮询，瞬态错误有两次短重试。Xbox 已枚举时每 2 秒读取 G2，原生后台每 15 秒检查状态。可视化只在前台首页按约 33 ms 间隔取样，最多 5 秒的原生快捷键学习期间缩短为 8 ms。约 2.3 秒断开提醒宽限期用于吸收 USB 切换，主界面可短暂显示离线。
- 原生配置使用 `F7` 的 41 字节 v5、`FA` 的 55 字节映射、`FB` 的 9 组 7 字节快捷键。`F8/F9` 返回版本和音频状态。仅更改有差异的区段，提交前查冲突，应用后回读，M2 闪存保存另外检查 F6 计数及 CRC 结果。中断后可能已应用部分区段，需重新读取。JSON 导入先保留为草稿。旧 v0.8.0 网页和此协议不可混用。
- [WebHID](https://developer.chrome.com/docs/capabilities/hid) 页面需用户选择原生设备。浏览器只能通过 Gamepad API 发现兼容的 Xbox 输入，无法确认该设备一定是 Pico。扳机按钮取决于浏览器的 [trigger-rumble 支持](https://developer.mozilla.org/en-US/docs/Web/API/GamepadHapticActuator/playEffect)。离线页没有托盘、Xbox 诊断和 Xbox 电量。桌面 WebView2 仅加载内置资源，限制导航、下载、网页权限与消息来源，参照 [Microsoft 安全建议](https://learn.microsoft.com/en-us/microsoft-edge/webview2/concepts/security)。

## 构建和复核

分支 `codex/xbox-gip`，基线 [awalol 的 3c43774](https://github.com/awalol/DS5Dongle/commit/3c4377489e31469c2d259f0f5487108f5bd864a3)，即 `v0.8.0-55-g3c43774`。`origin` 指向 [Rimliya 的 fork](https://github.com/Rimliya/DS5Dongle)。本轮没有推送、创建 Release、合并第三方分支、自动刷写或安装应用。

| Release 固件 | BIN 字节 | UF2 字节 | UF2 SHA256 |
| --- | ---: | ---: | --- |
| 原版及本轮关闭 GIP 重编 | 796456 | 1593856 | `76f51025a3020f1821d8e99c2731db051b9dfb6cfcfcec0292e73d6f2c6061f1` |
| M2 R2 | 808848 | 1618432 | `adb556a2155b72e87b793027e89b5314b861420987c07e3011acb0a378214173` |
| M2 R3 | 808944 | 1618432 | `31602f6968e3c3517e969560f56eebcd916caab7095eed69e9e2944e538206ce` |

R3 比 R2 的 BIN 多 96 字节，因 UF2 按页封装而文件大小相同。R3 BIN SHA256 为 `19783f3f170b39438312a9e006354af9ddc9d8ac424dc3bda118a0d694700e02`。检查了 RP2350 前导块、3160 个 ARM-S 页、BIN 对应关系和配置保留区。SDK 2.3.1，GNU Arm 15.2.1，150 MHz，PIO 分频 2，无超频。抽查的 26 个上游函数仍在 SRAM。静态堆可用跨度由 106112 降至 104380 字节，未计运行期占用。GIP 对象无直接堆分配、阻塞队列或 sleep 引用。编译保留与原版相同的 Opus 浮点取整和两处数组写入告警、两处 volatile 自增告警。未更改依赖库或静默告警。

全套 Python 测试运行 12 个方法，11 个通过，`test_wake` 的 `connected_suspend_wake_off` 和 `connected_suspend_wake_on` 与原版一样报错。原测试在挂起 3 秒时期待断连，`src/wake.cpp` 使用 7 秒。另在两套临时副本验证 3 秒、6.999999 秒仍连接，7 秒断开，各自 13 个场景通过。原始失败记录和补充实验 `wake7.py` 一并保留。没有改动原测试或原生延迟。真实睡眠、唤醒、掉电与并发音频 **UNVERIFIED**。

固件依赖及原始调用路径见 [M0/M1 记录](GIP-M0-M1.md)。准备好同样的工具链、子模块、PICO_SDK_PATH 和 picotool 后，用独立目录配置。桌面包使用 .NET SDK 10、[WebView2 SDK 1.0.4402.50](https://www.nuget.org/packages/Microsoft.Web.WebView2/1.0.4402.50)、[Windows SDK for .NET](https://www.nuget.org/packages/Microsoft.Windows.SDK.NET.Ref/10.0.19041.57)、[WiX 4.0.6](https://www.nuget.org/packages/wix/4.0.6) 及同版 UI 扩展。`desktop/package.ps1` 默认在 `.deps/desktop/wixtools` 查找 WiX 和 UI 扩展，`.deps/desktop/licenses` 查找打包许可。使用 PowerShell 7。

```powershell
cmake -S . -B build/m2r3-release -G Ninja -DCMAKE_BUILD_TYPE=Release -DVERSION=3c43774-gip-m2-r3 -DDS5_GIP_M2=ON
cmake --build build/m2r3-release --target ds5-bridge
python -B tests/test_gip_m2.py -v
python -B -m unittest discover -s tests -p "test_*.py" -v
node --test tests/web-protocol.test.js
dotnet restore desktop/DS5Dongle.csproj --locked-mode
dotnet build desktop/DS5Dongle.csproj -c Release --no-restore
dotnet run --project tests/desktop/DesktopChecks.csproj -c Release -- --ui build/desktop/ui
.\desktop\package.ps1
.\tests\check-desktop-package.ps1
python -B tests/check-web.py
```

`tests/check-web.py` 为离线包创建 `build/desktop/browser/run.html` 与 `bridge.html`。用独立 Edge 测试配置打开，在页面执行后读取 `document.body.dataset.result`，本次分别为 `PASS 22 checks`、`PASS 18 bridge checks`。`DesktopChecks --probe` 只读取状态。模拟测试不会打开真实设备。Windows Installer 用 `/a` 解包进行比对，未进行常规安装。

### 文件与许可

精确文件清单在两个新交付目录各自的 `support/CHANGED-FILES.txt`。`support/source/DS5Dongle-GIP-M2-R3.patch` 以 `3c4377489e31469c2d259f0f5487108f5bd864a3` 为基线，包含新增文件和应用图标。在干净副本检查补丁后可用 `git apply`，当前工作区已有修改，无需再应用。

- `CMakeLists.txt` 和 `src/gip/` 负责构建选项、独立 M1、协议、USB、定时、切换及震动。R3 相对 R2 的固件改动仅落在 `mode.cpp`、`mode.h` 和 `usb.cpp`。
- `src/main.cpp`、`bt.*`、`usb.cpp`、`usb_descriptors.cpp`、`cmd.cpp` 是原生接入点。`audio.*`、`elastic.*`、`wake.*` 增加切换边界的状态处理。`src/audio.cpp` 保留 MPL 2.0 文件头。M0/M1 文档的“未改动”只描述当时版本，R3 交付另有修改后的该文件全文和许可证。
- `web/` 提供页面、原创矢量手柄、样式及协议。`desktop/` 包含 WinForms、USB/HID、WebView2 通信、托盘浮窗、图标和安装包。`tests/`、`tools/` 含模拟测试和手动诊断。Web 设置项依据本仓库协议重写，未打包原作者网站资源。
- 上游 MIT、GP2040-CE 署名及固件依赖见 [第三方声明](GIP-THIRD-PARTY.md) 和 R3 的 `support/licenses`。DualSense 输出格式参考 [SDL](https://github.com/libsdl-org/SDL/blob/main/src/joystick/hidapi/SDL_hidapi_ps5.c)、[报文注解](https://gist.github.com/Nielk1/6d54cc2c00d2201ccb8c2720ad7538db) 和 [dualsensectl](https://github.com/nowrep/dualsensectl/blob/master/main.c)。未引入这些项目的运行库。控制台包内附 `LICENSES.txt` 及 `Windows-SDK.rtf`。

## 后续优先级

1. **M2 验收** 优先进行上述 R2 对照和 R3 真机电量、通知、设置读写、反复切换及原生性能复测。保留每次 G2/R1 和 Windows 设备记录。
2. **M3 输入覆盖** 复核 Guide、Share、边缘按键、扳机和摇杆全范围、断连中性输入、多个控制器的槽位和不同游戏的行为。
3. **M4 反馈和稳定性** 重点验证长时间混合震动、延迟与重复、低电量、睡眠唤醒、断流停振、音频恢复。分别覆盖普通版与 Edge，在披露测试条件的前提下比较 USB 到达间隔。
4. **M5 发放前检查** 获取适当的 USB 标识，确认板载无线和运行库再分发许可，扩大 Windows 版本和集线器组合，验证签名、升级卸载、版本回退和可重现构建。保留 PC 范围，不引入主机认证或常驻驱动。
