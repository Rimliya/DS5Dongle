# DS5Dongle-GIP M1 R2 · Windows 11 复测

**新固件硬件状态 UNVERIFIED。** 仅供 Pico 2 W 本地测试。交付目录中唯一的 UF2 是 `DS5Dongle-GIP-pico2_w-M1-R2.uf2`。SHA256 为 `3fea879cbd81b1b85caf755e5b7308a24b894140a421ca78412231ada9f29e2a`。

## 本次依据

上次实机 M1 成功绑定 `USB\MS_COMP_XGIP10`，服务 `dc1-controller` 和 `xboxgip` 运行，问题码 0。两次检查都没有 XInput 槽位，下级设备数为 0。用户报告手柄已连，首版没有设备侧记录可确认是否收到蓝牙输入。切回 standard 后看到 USB 复合设备、HID 游戏控制器和扬声器、麦克风。原版的 HID / UAC 不参与 Windows GIP 元数据交换。动态切换仍留待后续。

- 初版漏掉 [MS-GIPUSB 5.1](https://learn.microsoft.com/en-us/openspecs/windows_protocols/ms-gipusb/a9992580-283a-4aeb-94ed-dd9d7c9e7359) 建议 Windows USB 设备在 SupportedInterfaces 中声明的 GUID `7a34ce77-7de2-45c6-8ca4-0042c08bd94a`。R2 按微软规定的 PC 路径加上第四项。Windows 主机决定如何处理该声明。无主机认证转发、成功应答或外部授权设备，不支持 Xbox 主机。参见[适用系统](https://learn.microsoft.com/en-us/openspecs/windows_protocols/ms-gipusb/bbdfaabf-e873-4b6b-a6ab-d4a1676f302f)。
- [元数据](https://learn.microsoft.com/en-us/openspecs/windows_protocols/ms-gipusb/405cbf7a-642f-4ae5-94a4-51b4dee057de)从 178 增到 194 字节，分片为 58 + 58 + 58 + 20，终止包标明 194 字节。Hello 和支持的固件版本同步升为 1.1，USB bcdDevice 升为 0101，以区分旧缓存。保留单接口、4 ms 端点、原 VID/PID。`1209:000E` 是[共享的内部测试编号](https://pid.codes/1209/000E/)，勿用于设备分发、销售或量产。
- 针对微软[硬件资料](https://learn.microsoft.com/en-us/windows/win32/api/_xinput/)中 Original GIP Spec 的旧元数据请求示例，兼容请求序号 0，回复改用 1。其他命令仍要求非零序号。尚未抓到首版的总线报文，不确定此前停在哪一步。
- 增加按需读取的 USB 字符串 `0xF0`。不增加接口、轮询或串口。计数和最后一个 OUT 的四字节头保存在 RAM 内，无按键内容、配对密钥或认证数据。USB 重新配置会重置会话计数。原 M1 文档和压缩包是首版快照，R2 以本页为准。

## 操作

1. Pico 保持通电，连续短按三次 BOOTSEL。出现 RP2350 卷后只复制上面的 R2 文件。若原固件无响应，可先拔线，按住 BOOTSEL 插入，出现卷后松开。运行时持续按住约 1.5 秒会清配对。
2. 重启后保持连接，先验 USB，再让手柄连接 Pico。可以在仓库根目录或交付包的 `support` 目录用 PowerShell 执行以下命令。两项检查都只读，不安装程序。

```powershell
.\tools\read-gip-status.ps1
.\tools\test-gip-windows.ps1 -Seconds 20
```

3. 检查产品串 `Pico 2 W GIP M1 R2`。操作 ×、○、方向键、双摇杆和双扳机，松开后复查。真实通过需要出现相应的 XInput 槽位，实际按键和轴响应正确且能释放。若没有槽位，先保留当前设备状态和诊断输出，不要急着刷回原版。
4. 诊断使用 Windows [USB 集线器的字符串描述符读取](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/usbioctl/ns-usbioctl-_usb_descriptor_request)。`Hello` 计数由 IN 完成触发。若只有 Hello，先排查主机是否回应。`WaitAck` 时看 cursor、ACK 数及超时。`Idle` 且 complete 已增加但 START 为零时，检查主机是否接受元数据。缓存命中可能直接 START。`Active` 时看 completed GIP input、decoded BT、XInput 三者。蓝牙计数是已解码的完整帧，不能据零值单独判断物理链路。计数会回绕。诊断读取失败也不能直接推断 GIP 失败。
5. 回滚时手工刷回已保存的 `DS5Dongle-pico2_w-standard-3c43774.uf2`。R2 未修改 standard 代码和板上配置布局。无运行时切换、音频或 Xbox 振动输出。

## 软件验证

- Release，Pico SDK 2.3.1，150 MHz。基于上次环境选择 `-DVERSION=3c43774-gip-m1-r2 -DDS5_GIP_M1=ON`。UF2 765,440 字节，BIN 382,232 字节。旧版交付包所有文件散列保持一致。
- TinyUSB 内存模拟通过，含 ACK 58 / 194、超时与重试、START、状态读取和 15,000 次模拟 IN。独立验证 BIN 中的四项 GUID 和 UF2 有效载荷。两种 PowerShell 均通过当前 standard 设备读到了产品串，R2 专用诊断格式仅做了模拟检查。
- 完整回归 11 个方法，10 个通过。原有两个 wake 子场景仍因 3 秒与 7 秒预期差异失败。编译保留既有 `button_functions.cpp` 的 volatile 警告。
