# DS5Dongle-GIP · M0 / M1 技术记录

**目标板**　Raspberry Pi Pico 2 W，RP2350 ARM-S，150 MHz。**主机**　Windows 11。**范围**　原版基线与独立的 Xbox One GIP 输入实验。运行中切换留到后续。本轮没有刷写、推送、建 Release、合入第三方分支或安装驱动。

| 要验证的事项 | 结果 | 证据或限制 |
| --- | --- | --- |
| 未修改的 standard、M1 分别构建 | PASS | 两次 Release 均链接成功，picotool 从文件识别为 pico2_w / RP2350 ARM Secure |
| 新增选项关闭时的原生行为 | 二进制一致 | 默认版在独立目录复编，UF2 和 BIN 与干净原版逐字节一致。实际回报率、音频、无线稳定性仍为 UNVERIFIED |
| Windows 11 对 USB GIP 的认证与驱动条件 | 文档及本机静态核查通过 | 见下文微软协议、INF 匹配规则和日志。未发生真实绑定 |
| TinyUSB 枚举、GIP 交互、映射 | 主机模拟 PASS | 真实 TinyUSB 设备栈与内存中的模拟 USB 控制器，无 Windows GIP 驱动、蓝牙射频或实物参与 |
| 全仓自动化回归 | 有已知失败 | 11 个测试方法中 10 个通过，wake 方法两个子场景报错，在未改动的上游也复现 |
| 上板启动、配对、Windows 枚举、XInput、实际输入和断连 | **UNVERIFIED** | 未刷板。请按 [Windows 手工验收](GIP-WINDOWS.md) 逐层确认。尚不能据此宣称固件可用 |

## 1. M0 基线与构建

最初目录仅有尚无提交的本地 Git 仓库，没有远端或待保留的源文件改动。取回 [awalol/DS5Dongle 上游提交](https://github.com/awalol/DS5Dongle/commit/3c4377489e31469c2d259f0f5487108f5bd864a3) 后建立本地 `codex/xbox-gip`，把用户的 [Rimliya/DS5Dongle](https://github.com/Rimliya/DS5Dongle) 设为 `origin`，上游保留为 `upstream`。复核时两边默认分支均为 `master`，左右差异为 0 / 0，均指向 `3c4377489e31469c2d259f0f5487108f5bd864a3`，提交时间 2026-12-17 16:56:42 +08:00，合并 #314。`git describe` 为 `v0.8.0-55-g3c43774`。本次原版基于该最新提交，和 `v0.8.0` 标签相隔 55 个提交。M1 为基线之上的本地工作区修改，文件名中的短 SHA 表示上游基线。

### 构建环境

按该提交的 [固件工作流](https://github.com/awalol/DS5Dongle/blob/3c4377489e31469c2d259f0f5487108f5bd864a3/.github/workflows/build-firmware.yml) 选取版本。Windows 上使用仓库忽略目录 `.deps`，没有全局替换开发工具。未以 README 中的旧频率改动当前 CMake 配置。

| 依赖 | 本次定位 |
| --- | --- |
| Pico SDK | `2.3.1` · `079c6f39023649b154152db30f1d781e884879bc` |
| TinyUSB | `98741b55959564746998d0453c32d87064629d7c`，按上游 CI 对 SDK 自带指针单独检出。SDK 子模块状态前的 `+` 由此产生 |
| BTstack / CYW43 | `eb0bb8b5ea6d234ccb940313b47f7a5c3b4e20ec` / `055d64274b014dd7b1c2fc94d26e8a18face7124` |
| WDL / Opus | `afc0f78dca4a1743a948839ac75f4d7059d739c3` / `2d862ea14b233e5a3f3afaf74d96050691af3cd5`，两个仓库子模块均与上游指针一致 |
| ARM / 主机编译器 | Arm GNU Toolchain 15.2.Rel1，GCC 15.2.1 / MinGW-w64 GCC 14.2.0 |
| 其余工具 | CMake 3.31.10、Ninja 1.13.0、Python 3.15.2、picotool 2.3.1（`2041936441b48a3cc53ae3da9e805229fe8f4e18`，仅文件处理） |

### 实际产物

| 配置与文件 | UF2 字节 | BIN 字节 | GNU size 的 text / data / bss |
| --- | ---: | ---: | --- |
| 原版 `DS5Dongle-pico2_w-standard-3c43774.uf2` | 1,593,856 | 796,456 | 800552 / 0 / 70712 |
| M1 `DS5Dongle-GIP-pico2_w-M1-3c43774.uf2` | 762,368 | 380,800 | 384896 / 0 / 13588 |

```text
76f51025a3020f1821d8e99c2731db051b9dfb6cfcfcec0292e73d6f2c6061f1  DS5Dongle-pico2_w-standard-3c43774.uf2
450d87cc89c3973f948f707d797a9a30c553923bd6be270154ac09fed82f70ae  DS5Dongle-GIP-pico2_w-M1-3c43774.uf2
```

UF2 是传输容器，BIN 为连续程序镜像。`size` 包含需要搬入 SRAM 的代码，不能据其 data 列为零推断 RAM 占用。两份 UF2 分别含 picotool 的一个 RP2350-E10 特殊块和 3,112 / 1,488 个程序块。已核对块头尾、编号、目标地址、家族 ID、向量表、重组字节和补零。应用结尾（不含）分别为 `0x100C2728`、`0x1005CF80`，均早于该板配置区 `0x103FC000`。配对、清配对和设置操作仍可能更新独立存储区。

原版首次构建 368/368，修改后默认构建 358/358，M1 构建 211/211。两次 standard 均有上游警告。Opus 浅检出无可描述标签，版本探测提示 `fatal: No names found` 后回退到版本 0，未中断编译。浮点转换退回 C 强转，`silk/decode_indices.c` 第 74、133 行各有一次 `-Wstringop-overflow`，另有 `bt.cpp` 和 `button_functions.cpp` 的 volatile 自增弃用警告。M1 仅见后一个文件的 volatile 警告。未改 Opus 及无线、音频参数以消除这些警告，溢出警告仍需单独审查。

## 2. M0 原生调用路径

| 位置 | 调用和约束 |
| --- | --- |
| [main.cpp](https://github.com/awalol/DS5Dongle/blob/3c4377489e31469c2d259f0f5487108f5bd864a3/src/main.cpp) · core 0 | 默认电压，加载配置与 TinyUSB，按 wake 设置选择先隐藏或仅键盘。初始化 CYW43、BTstack、音频和看门狗。主循环按 `cyw43_arch_poll → tud_task → wake_task → 快捷键与触摸鼠标 → audio_loop → interrupt_loop → 指示灯与 BOOTSEL` 工作 |
| [bt.cpp](https://github.com/awalol/DS5Dongle/blob/3c4377489e31469c2d259f0f5487108f5bd864a3/src/bt.cpp) · Bluetooth Classic | `bt_init` 设置 SSP、HCI、SDP、L2CAP 两个 HID 服务。由 EIR 名称和必要时的 SDP 识别设备，保存链路密钥，保留黑名单、AFH 设置与重连路径。Control 通道回复 `0xA3` 填充 Feature 缓存，`0x20` 判别 Edge 并交给唤醒状态机或 USB 重枚举。Interrupt 通道将原始帧送至 `bt_data_callback`，断线时送合成初始状态 |
| [main.cpp](https://github.com/awalol/DS5Dongle/blob/3c4377489e31469c2d259f0f5487108f5bd864a3/src/main.cpp#L54) · 输入 | `on_bt_data` 从 `0x31` 中按标志分离麦克风帧。普通输入跳过三字节头，校验剩余 63 字节，处理耳机、静音、底座、唤醒、玩家灯、快捷键和鼠标。`interrupt_loop` 检查 HID ready、仅键盘、重配置条件，复制快照后做触摸过滤和按键映射，经 `tud_hid_report(0x01, …)` 发送 |
| [usb_descriptors.cpp](https://github.com/awalol/DS5Dongle/blob/3c4377489e31469c2d259f0f5487108f5bd864a3/src/usb_descriptors.cpp#L525) 和 [usb.cpp](https://github.com/awalol/DS5Dongle/blob/3c4377489e31469c2d259f0f5487108f5bd864a3/src/usb.cpp) | 选择 DS5 / Edge 设备、配置、报告、字符串及 BOS 描述符，按配置加入键盘、Consumer、远程唤醒，原生使用自身 MS OS 2.0 路径。模式 0 / 1 / 2 / 3 的 HID IN、OUT 间隔依次为 4 / 2 / 1 / 1 ms。模式 3 只发新数据，入队失败恢复 dirty。原有重枚举含 300 ms 等待，M1 不调用它 |
| [main.cpp](https://github.com/awalol/DS5Dongle/blob/3c4377489e31469c2d259f0f5487108f5bd864a3/src/main.cpp#L252) → [bt.cpp](https://github.com/awalol/DS5Dongle/blob/3c4377489e31469c2d259f0f5487108f5bd864a3/src/bt.cpp) · 震动和灯效 | 中断 OUT 或控制 SET_REPORT 的 `0x02` 进入 `tud_hid_set_report_cb → forward_output_report`，带马达、扳机、灯和音量的 `SetStateData` 封装到蓝牙 `0x31`。本地 `update_state` 使用 `0x32`。`bt_write` 加 `0xA2` 和 CRC，`queue_try_add` 入队，CAN_SEND_NOW 再 `l2cap_send`。Feature 读写是另一路，有上游已有的同步等待 |
| [audio.cpp](https://github.com/awalol/DS5Dongle/blob/3c4377489e31469c2d259f0f5487108f5bd864a3/src/audio.cpp) · UAC1 和触觉 | USB 控制和接口切换通过 `usb.cpp`、`tud_audio_set_itf_cb` 处理。`audio_loop` 读取 48 kHz 四通道 16 位音频，每毫秒 384 字节。触觉和扬声器分流，WDL 重采样，core 1 处理扬声器 Opus 编码和麦克风解码。`audio_bt_task` 按静音及缓冲情况选纯触觉 `0x32` 或合包 `0x36 / 0x39`。麦克风经解码队列和弹性缓冲区按设备时钟回送 USB IN |

原生 `PICO_FLASH_ASSUME_CORE1_SAFE=0`、双核锁定、CYW43 PIO 分频 2、WDL 特化、Opus 选项、RAM 搬移、内存操作和主循环均保留。对 ELF 做了符号定位，原生输入、BT、TinyUSB、WDL、Opus、memcpy/memset 等选定热点仍在 SRAM。默认版没有新增模式判断或 GIP 定时器。`firmware-check.log` 记录了地址与逐字节比对结果。

## 3. M1 可行性、参考与边界

**结论**　Windows 11 PC 的 USB GIP 可以在不接外部认证设备的前提下验证。当前已完成可刷入的独立样机，实际 Windows 识别和输入仍为 **UNVERIFIED**。

- **PC 条件**　[微软 MS-GIPUSB 附录 B 注 1](https://learn.microsoft.com/en-us/openspecs/windows_protocols/ms-gipusb/bbdfaabf-e873-4b6b-a6ab-d4a1676f302f) 明确，Windows 10 21H2、Windows 11 及之后版本移除了 USB 端点的设备认证要求。此处 USB 端点是 Pico。DualSense 和 Pico 之间仍走正常的蓝牙配对与链路安全。
- **主机边界**　[GP2040-CE 主机兼容性说明](https://gp2040-ce.info/faq/faq-console-compatibility/) 将 Xbox One / Series 主机的认证单独处理。不能把 PC 的条件外推到这些主机。本轮没有 USB Host、中继、密钥、认证芯片、模拟认证成功或 Xbox 主机兼容性承诺。
- **PC 驱动**　本机 Windows 11 26H2，build 26300.10066。实读 `dc1-controller.inf` 版本 10.0.26100.9818，第 40 行将 `USB\MS_COMP_XGIP10` 匹配到 `XboxOneController`，类为 `XboxComposite`。安装段引用 `xboxgip.inf`，服务为 `dc1-controller`，上层筛选器为 `xboxgip`。驱动仓库已有 `dc1-controller.sys`，系统已有 `xboxgip.sys` 和 `xinput1_4.dll`。`Windows-driver-files.log` 为静态证据，`Windows-preflight.log` 为未接设备的实读结果，未找到测试 ID 或 XInput 槽位。其他系统构建需独立核对。
- **参考审查**　GP2040-CE 在 [XBOneDescriptors.h](https://github.com/OpenStickCommunity/GP2040-CE/blob/85fdca6860b700dce6859b3b3d824334f257f9c7/headers/drivers/xbone/XBOneDescriptors.h) 使用 FF/47/D0、64 字节中断端点、1 ms 间隔和特定设备身份。[XBOneDriver.cpp](https://github.com/OpenStickCommunity/GP2040-CE/blob/85fdca6860b700dce6859b3b3d824334f257f9c7/src/drivers/xbone/XBOneDriver.cpp) 注册 TinyUSB 类、响应 OS 兼容 ID，处理 500 ms 公告、35 ms 报文队列、2 s 确认超时、15 s 保活以及 14 字节输入体。[xgip_protocol.cpp](https://github.com/OpenStickCommunity/GP2040-CE/blob/85fdca6860b700dce6859b3b3d824334f257f9c7/src/drivers/shared/xgip_protocol.cpp) 处理变长字段、分片、ACK 和空完成包。其 `process` 在无认证对象时返回，在认证完成前只发一次中性报告。[XBOneAuth](https://github.com/OpenStickCommunity/GP2040-CE/blob/85fdca6860b700dce6859b3b3d824334f257f9c7/src/drivers/xbone/XBOneAuth.cpp) 和 [USB 监听器](https://github.com/OpenStickCommunity/GP2040-CE/blob/85fdca6860b700dce6859b3b3d824334f257f9c7/src/drivers/xbone/XBOneAuthUSBListener.cpp) 与外设认证有关，未移植。
- **其他参考**　[rittensus 的 xinput.cpp](https://github.com/rittensus/DS5Dongle/blob/bcb3db67ae34af464397766036f1fa31b16b907b/src/xinput.cpp) 是 Xbox 360 的 XUSB10 / xusb22 路线。XInput 是应用 API，可以由不同设备协议提供。[BL618 分支](https://github.com/sqlCRT/ds5dongle-bl618-opensource/blob/f7e36e1fb13151a7e9d376fe2f74f29cca104185/README.md) 使用 Bouffalo / Zephyr 和 CherryUSB 实现 DS5 HID，平台和协议目标都不同。均仅读取。见[来源与许可](GIP-THIRD-PARTY.md)。

## 4. M1 独立输出实现

`DS5_GIP_M1` 默认为 OFF，仅显式开启时换入独立入口、TinyUSB 配置及输出模块。M1 运行在 core 0，不启动原生音频 core 1。沿用 BTstack、CYW43、原配对存储、低电量灯和板上 BOOTSEL 手势。只有 M1 将 core 1 标记为空闲。未新增常驻 Windows 程序或第三方映射层。

1. **USB 枚举**　按 [数据接口](https://learn.microsoft.com/en-us/openspecs/windows_protocols/ms-gipusb/9c679e2d-9af0-433b-a43a-527b8976f166) 和 [Microsoft OS 描述符](https://learn.microsoft.com/en-us/openspecs/windows_protocols/ms-gipusb/1d965c3f-b367-4060-a15e-83e45550119e) 实现全速 FF/47/D0 单接口，EP0 64 B，OUT `01` / IN `81` 各 64 B，中断间隔 4 ms。索引 `EE` 返回 MSFT100，设备请求 `C0 90 0000 0004` 返回 40 字节扩展兼容 ID，含 `XGIP10`。支持只读请求头、正常短读及不支持请求 STALL。M1 无 HID、UAC、CDC 和 USB Host。
2. **身份**　使用 [pid.codes 的私有测试编号 1209:000E](https://pid.codes/1209/000E/)，产品串 `Pico 2 W GIP M1`，USB 与 Hello 中的 VID/PID 一致。GIP 设备 ID 高 32 位 `0000FFFB`，低 32 位每次上电随机，32 位十六进制 USB 序列号由板号及设备 ID 组成。此编号可冲突，仅限内部测试。对外使用前必须解决合规唯一的 VID/PID。切勿把测试编号当作自身分配的产品身份。
3. **初始化**　配置完成后发 `02` Hello，未获响应以 500 ms 为周期重发。支持主机缓存命中后直接 [START](https://learn.microsoft.com/en-us/openspecs/windows_protocols/ms-gipusb/8eaad00e-97e6-4ae0-86fa-471131649d70)，或收到 `04` 请求后返回 [Gamepad 元数据](https://learn.microsoft.com/en-us/openspecs/windows_protocols/ms-gipusb/405cbf7a-642f-4ae5-94a4-51b4dee057de)。FW 1.0 与元数据一致。178 字节按 58 + 58 + 58 + 4 分片，首末请求 [ACK](https://learn.microsoft.com/en-us/openspecs/windows_protocols/ms-gipusb/5a4be035-9e20-4350-b81a-a08627a985ca)，慢速传输追加确认。处理反馈偏移、剩余空间、重复请求、超时回到 Hello 和 [零载荷完成包](https://learn.microsoft.com/en-us/openspecs/windows_protocols/ms-gipusb/b7af910e-a999-40ad-a645-df110961477b)。仅在收到有效 START 后进入输入阶段，处理 STOP / OFF / RESET、USB 复位、挂起与恢复。
4. **输入**　START 后先报 `03` 状态，紧接第一份当前状态。前 10 秒每秒发状态，此后每 20 秒发送。用现有 BTstack 事件循环挂一次性定时器。GIP 仅报告 Pico 的 USB 供电状态，不映射 DS5 电池。蓝牙双通道就绪后异步发送 `43 05` 校准请求，保留原来的 `update_state`，跳过原生 Feature 读取、缓存、USB 重挂和麦克风启动。`A1 31` 普通帧按 `USBGetStateData` 的字节偏移转换成 [0x20 游戏手柄报告](https://learn.microsoft.com/en-us/openspecs/windows_protocols/ms-gipusb/ff8092de-b56e-4bbc-8e6e-71957afa9172) 的 14 字节载荷，含十字键、面键、肩键、摇杆按压、菜单、视图、两个 10 位扳机及四个有符号 16 位摇杆轴。Y 向上为正，原始 127 / 128 均居中。断线时显式提交全零，保持 USB 枚举。
5. **发送和限制**　单个固定 IN、OUT 缓冲区，传输期间另存最新快照。仅状态变化、协议事件、传输完成或到期时工作。在途 IN 保持不变，失败可重试。M1 的 4 ms 描述符给出名义 250 Hz 总线机会，状态包也占用时隙。短于一个发送窗口的变化可能合并。未增加每帧堆分配、阻塞延时、额外 SOF 回调或新的高频轮询。

### 风险和验收门槛

- **驱动已绑定仍可能没有输入。** 通用协议表仍列出安全命令，Windows 的 USB 认证例外不保证接受每种精简元数据。M1 不声明或回应 `06` 和 `1E` 认证相关流量，也不合成成功响应。若停在握手阶段，保留驱动与报文证据，按 Windows PC 的公开协议核对。当前还不能证明系统实际接受该描述和能力集。
- **缓存和身份。** 同一 VID/PID、bcdDevice 及固件主次版本可能命中 Windows 的 USB 或 GIP 缓存。换插口、重启或换一台从未用过该测试编号的 Windows 11 机器进行对照，记录两条路径。共享 PID 的冲突无法靠显示名排除。
- **无线与性能。** M1 只解析有效的完整 `0x31` 输入帧。冷配对能否进入完整报告模式、Edge 差异、摇杆噪声、断线到归零时间、长时间负载、功耗和挂起恢复全为 UNVERIFIED。实际回报率需测 USB 传输和输入变化，不能从描述符或脚本采样间隔推导。
- **模式边界。** M1 的 `09` 电机命令只接收、不驱动振动。Guide、额外按键、触摸、陀螺仪、配置 HID、重映射、音频、触觉、触发器反馈和 PC 远程唤醒不属于该实验镜像。原生能力保留在 standard 中。当前须手工刷入另一份 UF2 才能换模式。

## 5. 验证记录及复编

交付目录 `build/DS5Dongle-GIP-M0-M1/` 提供两个 UF2、SHA256SUMS、`source/DS5Dongle-GIP-M1.patch`、变更清单、Windows 脚本、说明及许可。`logs/` 中按下表区分验证范围。

| 日志 | 实际结果 |
| --- | --- |
| `Git-snapshot.log`、`M0-build.log` | 远端、版本、依赖和修改前的干净构建记录 |
| `standard-rebuild-build.log`、`M1-build.log`、`firmware-check.log` | 修改后默认与独立 M1 的全新构建、镜像检查、符号隔离。三个新增 ARM 对象未直接引用堆分配、sleep、busy-wait 或阻塞队列函数。另按独立的字段布局编码元数据，确认与 M1 BIN 一致 |
| `M1-tests.log`、`M1-ubsan.log` | GCC 编译实际 TinyUSB 的 usbd、tusb 和 FIFO，模拟 DCD 层。测试 EP0、兼容 ID、ACK 合包、超时和重发、输入映射、计时及序号回绕、暂停与恢复、端点失败和释放。轴和扳机各遍历 256 个输入值。60 秒模拟的 15,000 个 IN 时隙内，14,987 个输入、13 个状态包。开启 undefined 与 bounds-strict 检查也通过 |
| `M1-led-off-build.log`、`M1-guard.log` | 关闭电量灯仍可编译。M1 与 CDC 同时启用的负向测试按预期在配置时被拒绝。均未另交付镜像 |
| `M0-regression.log`、`M1-regression.log`、`wake-diagnostic.log` | 原始提交 `git archive` 副本 10 个方法，加入 M1 后共 11 个。相同的 `connected_suspend_wake_off`、`connected_suspend_wake_on` 两个场景在 [wake_state_test.cpp:159–162](https://github.com/awalol/DS5Dongle/blob/3c4377489e31469c2d259f0f5487108f5bd864a3/tests/wake_state_test.cpp#L159) 期望 3 秒断线，而 [wake.cpp:38](https://github.com/awalol/DS5Dongle/blob/3c4377489e31469c2d259f0f5487108f5bd864a3/src/wake.cpp#L38) 已为 7 秒。仅在隔离测试副本把 2,999,999 微秒改为 6,999,999 微秒后再加 1 微秒，wake 全部通过。仓库中的测试和实现保持不变，完整回归的退出码仍为 1 |
| `Windows-driver-files.log`、`Windows-preflight.log`、`Windows-synthetic.log` | 前两份来自真实系统静态检查和未接设备的 PowerShell 预检。最后一份仅为两种 PowerShell 下脚本统计和格式的合成输入测试，不算硬件验收 |

### 在本工作区复编

以下 PowerShell 命令使用此处已准备的 `.deps` 与已初始化的子模块。其他机器需按第 1 节准备同版本工具、`git submodule update --init --recursive`，并在 SDK 的 `lib/tinyusb` 检出指定提交。新的干净基线可在同一提交、无本地修改的独立克隆中使用 standard 命令复核。补丁仅用于将该提交的干净副本恢复为本轮工作区，在当前工作区不用重复应用。不同构建日期、环境和版本字符串可能改变最终散列。

```powershell
$d = (Resolve-Path .deps).Path
$env:Path = "$d\host-tools\cmake\data\bin;$d\host-tools\ninja-1.13.0.data\scripts;$d\arm15\bin;$d\mingw64\bin;$env:Path"
$env:PICO_SDK_PATH = "$d/pico-sdk".Replace('\','/')
$env:PICOTOOL_FETCH_FROM_GIT_PATH = "$d/pico-host".Replace('\','/')
$env:CC = 'gcc'
$env:CXX = 'g++'
cmake -S . -B build/check-standard -G Ninja -DCMAKE_BUILD_TYPE=Release "-DPICO_SDK_PATH=$env:PICO_SDK_PATH" -DVERSION=3c43774
cmake --build build/check-standard --target ds5-bridge --parallel 10
cmake -S . -B build/check-m1 -G Ninja -DCMAKE_BUILD_TYPE=Release "-DPICO_SDK_PATH=$env:PICO_SDK_PATH" -DVERSION=3c43774-gip-m1 -DDS5_GIP_M1=ON
cmake --build build/check-m1 --target ds5-bridge --parallel 10
Get-FileHash build/check-standard/ds5-bridge.uf2,build/check-m1/ds5-bridge.uf2 -Algorithm SHA256
python -B tests/test_gip.py -v
python -B -m unittest discover -s tests -p "test_*.py" -v
```

最后一行用于重现包含既有 wake 失败的全量结果。单独的 GIP 测试应显示运行成功，若显示 skipped，先核对 `PICO_SDK_PATH` 和 TinyUSB 源码，不能按通过计。

## 6. 修改文件清单

| 文件 | 变更 |
| --- | --- |
| `CMakeLists.txt` | 增加默认关闭的镜像选项与板型约束，隔离 USB、音频和单核配置 |
| `src/bt.cpp` | 仅在 M1 条件编译时避免原生重挂，异步请求完整输入 |
| `src/gip/main.cpp` | 独立启动、蓝牙回调、定时器及断线中性帧 |
| `src/gip/protocol.h`、`src/gip/protocol.cpp` | 标识、DS5 映射、GIP 报告和会话状态机 |
| `src/gip/gip_usb.h`、`src/gip/usb.cpp`、`src/gip/tusb_config.h` | TinyUSB 应用类、描述符、端点和事件调度 |
| `tests/gip_test.cpp`、`tests/test_gip.py` | 真实 TinyUSB 内核与模拟 DCD 的主机回归 |
| `tools/test-gip-windows.ps1` | 只读 PnP / XInput 诊断，可选定时采样 |
| `docs/GIP-M0-M1.md`、`docs/GIP-WINDOWS.md`、`docs/GIP-THIRD-PARTY.md` | 本记录、手工验收和授权来源 |

前两项为现有文件，其余为新增文件。`build/`、`.deps/` 均已由原仓库忽略。未调整上游 CI、配置格式、音频代码、默认描述符或子模块指针。

## 7. 后续建议，尚未实施

- **M2**　先以冷插、缓存重插、断线回中、手柄重连及 XInput 数据实测作为入口。若任一项失败，保留主机传输证据并修复对应层。通过后再抽出必要的 USB 输出选择点，保持原生直通，比较 SRAM、帧间隔及负载。
- **M3**　加入显式用户动作触发的动态切换。先发释放帧，停止排队，收尾音频与 USB 传输，非阻塞地断开、切描述符和重枚举。保留蓝牙连接，失败能回原生，检查无双手柄和粘键。
- **M4**　完善马达反馈、幅度限制和停止条件，再评估 Guide、灯效与可选持久化。验证原生扳机、触觉、麦克风、配置工具和唤醒不受干扰。
- **M5**　建立多版 Windows 11、多主控、普通版与 Edge 的冷启动、睡眠、长稳和切换测试。对照 M0 检查原生各回报率模式、尾延迟和音频丢帧。对外分发前另行核准身份、条款和署名。
