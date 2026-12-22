# DS5Dongle · M4 使用指南

适用 Raspberry Pi Pico 2 W 和 Windows 11 x64，仅供内部测试。**先用默认设置确认原有功能，再逐项开启增强。** 初次使用空白增强档时，开机进入原生模式，体感、摇杆修正、按键改动、震动补偿、自定义扳机和档位快捷键都关闭。刷过本系列后，已保存的配置会保留。

| 固件 | 本阶段新增能力 | 建议用途 |
| --- | --- | --- |
| M2 R4 | 经典蓝牙信号读数、四路诊断、独立扳机增益和补偿 | 只试震动改动 |
| M3 | 摇杆校准、体感瞄准、Xbox 映射、实体切档和档位灯 | 试输入改动，关闭 M4 效果 |
| M4 | 阻力、突破、后坐、短行程 | 完整体验，含前两阶段 |

**Xbox 增强档**主要用于 Windows 上的 Xbox One 模式。请在 DualSense 原生模式读取设备、应用和保存配置，再切换模式体验扳机反馈、体感瞄准或 Xbox 映射。摇杆校准在两种模式下都有效。游戏联动由电脑上的控制台或命令行工具执行。

[直接下载 UF2](https://github.com/Rimliya/DS5Dongle/releases/download/gip-m4-r1/DS5Dongle-GIP-pico2_w-M4.uf2) · [完整包](https://github.com/Rimliya/DS5Dongle/releases/download/gip-m4-r1/DS5Dongle-GIP-M4.zip) · [自行编译](GIP-BUILD.md)。已刷入 M4 的用户无需重刷。图形界面可选[免费闭源控制台 0.4.3](https://github.com/Rimliya/DS5Dongle/releases/tag/gip-m4-r1)。下面用开源的 DS5Profiles 0.4.0 演示。两者可以交换单档、四档与进程规则 JSON。配置同一台设备时，先退出另一个工具。

## 先离线看配置

使用完整包时，解压后在含 UF2 的目录打开 PowerShell，设置 `$p = ".\tools\DS5Profiles.exe"`，然后从 `& $p help` 开始执行。需要 .NET 10 x64 运行时，不需要 SDK。

使用源码时，在仓库根目录用 PowerShell 从第一行执行，需要 Windows x64 和 .NET 10 SDK。以下示例无需连接设备。

```powershell
dotnet publish tools/DS5Profiles/DS5Profiles.csproj -c Release --self-contained false -o build/cli
$p = ".\build\cli\DS5Profiles.exe"
& $p help
& $p fields
& $p show .\examples\01-default.json
& $p new "轻震动" .\mine.json l.source=auto r.source=auto r.gain=25
& $p import 2 .\mine.json
& $p watch .\examples\games.example.json --dry-run
```

`new`、`export`、`backup` 会拒绝覆盖已有文件。命名配置保存在电脑的 JSON 中，接收器只存四个编号档和选项。默认档、赛车补偿、体感瞄准、枪械突破等样例按固件能力收录，均未预载，也没有真机调校结论。

## 刷入与首次确认

1. 仅用于 Pico 2 W。先保存现有 v5 备份，留好可用的 R3 或 R2 固件。若当前已刷 R4 或更新版，另用 `& $p backup .\before.json` 备份当前四档。
2. 关闭游戏和设备配置工具。先断电，按住板上 BOOTSEL 再接入 USB，出现 RP2350 存储盘后松手。只复制下载的 `DS5Dongle-GIP-pico2_w-M4.uf2` 或自己编译的 `build/m4-work/m4/ds5-bridge.uf2`。等盘符自动消失和设备重新出现。**运行中长按 BOOTSEL 约 1.5 秒会清掉配对**。原有固件也支持运行中连续短按三次进入刷写模式。
3. 连接手柄，保持原生模式。执行 `& $p status`，确认固件、模式、档号。一次只接一个接收器。测摇杆和扳机全行程、触摸、按键、原生音频与游戏触觉。
4. 手柄上同时按住 **Create + Options 约 2 秒**，松开两键。USB 会重新枚举，Xbox 会话开始后默认亮绿灯。再按同一组合可返回。主机在切换时可能重新选择音频设备，建议在游戏启动前操作。
5. Xbox 模式只提供单一 GIP 接口，支持读状态。编辑、校准、备份和保存请切回原生。切换 USB 模式不会重启 Pico。拔电会丢失临时改动，每次上电从原生 USB 模式和已保存的启动档开始。

## 先试用，再确认保存

```powershell
& $p status
& $p backup .\original-bank.json
& $p read 2
& $p edit 2 l.source=auto r.source=auto l.gain=25 r.gain=25
& $p select 2
```

在 Xbox 双电机游戏中按住扳机试震感，松开后确认停止。切回原生再选以下命令。`select` 只切当前档，`edit` 和 `copy` 只改目标档。修改当前档会立即生效。`revert` 放弃单档临时改动，`reset` 载入该档出厂值，`save` 只保存指定的一个档位。增强档和原生 v5 设置分别保存。

```powershell
& $p save 2
& $p export 2 .\double-motor.json "双电机轻补偿"
& $p copy 2 3
& $p revert 3
& $p reset 3
```

导入分为预览、临时应用、持久保存三个动作。`--save` 会触发写入并核对保存页，操作期间保持供电，建议暂停游戏和音频。没变化的已保存数据会跳过擦写。整组恢复按顺序处理，发生中断时部分临时改动可能已生效，可复查后重试。一次恢复不会重写四个闪存档。

```powershell
& $p import 2 .\double-motor.json
& $p import 2 .\double-motor.json --apply
& $p save 2
& $p restore .\original-bank.json
& $p restore .\original-bank.json --apply
```

`backup` 记录四个运行档、当前档、启动档和快捷键、灯色选项，不含蓝牙配对、原生 v5 设置和 PC 进程列表。需长期保留时，对要保留的档逐个 `save`，启动档与两项开关用 `options` 单独保存。旧固件拒绝增强命令，旧 v5 JSON 继续交给原来的工作台。

### M2 R4 · 震动和信号

- `l.`、`r.` 分别对应左、右。`source=off` 关闭主电机补偿。`auto` 从较强的主电机取值，检测到任一独立扳机命令即让给游戏。`heavy`、`light`、`max` 手动选取重、轻或较强通道，仍为同侧游戏扳机让路。游戏有时会用四通道并填零，自动判断可能与游戏意图不同。
- `gain` 是补偿强度百分比，`press` 是本侧按压阈值百分比，填 0 可免按压。`direct` 缩放游戏本身的扳机震动，默认 100%。`hz` 控制扳机震动频率，默认 30 Hz。主电机原通道不受这些增益影响。
- `status` 能看到上次非零游戏命令、入队值、游戏接管和补偿侧。入队成功只表示数据交给了发送队列。补偿和自定义效果在约 160 ms 没有新手柄输入时停止，真实游戏指令仍按其持续时间执行。切档、USB 挂起、断开或全停会清理相应状态。
- 经典蓝牙 RSSI 使用有符号相对 dB，0 表示在控制器设定范围内，正负值表示高出或低于范围。首次读取有可能尚未就绪。帧间隔是接收器看到的蓝牙数据时间差，不能直接换算成端到端延迟或丢包率。

### M3 · 摇杆、体感与实体切档

```powershell
& $p select 3
& $p meter
& $p calibrate 3
& $p calibrate 3 --apply
& $p edit 3 l.inner=4 r.inner=4 r.outer=3 r.curve=fine
& $p edit 3 gyro.gate=l2 gyro.x=45 gyro.y=35 gyro.filter=40
& $p options 1 on on
```

- `meter` 显示生效档约十秒的原始与修正值，位于原生 v5 映射之前。`calibrate` 采样时双手离开摇杆，默认只预览中位数。第二次带 `--apply` 会重新采样。有效样本少于 60，或中心超出 96–160，或任一轴极差大于 12 时拒绝。这里修正接收器上的输入，不写手柄出厂数据。
- 左右中心、内外死区和曲线在两种模式生效。`linear` 线性，`fine` 压低小幅输入，`fast` 提高中小幅响应。开启径向死区或曲线后对角线限制为单位圆。切回各轴 128、内外死区 0、线性曲线即恢复默认。
- 体感只在 Xbox 混入右摇杆。切换后先松开 L2 和触摸板，静置约一秒。`gyro.gate` 可用 `off`、`l2`、`touch`、`always`。L2 从原始 64/255 激活，触摸只需接触。`gyro.noise` 控制噪声门限，`filter` 越大越平滑，`mix` 控制附加量。方向不合习惯可填 `gyro.invert=x`、`y` 或 `both`。
- Xbox 独立映射示例 `& $p edit 3 map.a=b map.b=a map.lp=lb map.rp=rb`。`a/b/x/y` 分别对应叉、圈、方、三角。`keep` 保留，`off` 禁用。保留实体模式切换。Edge 的 Fn 和背键是否实际送达依赖手柄设置。
- `options 1 on on` 的三个参数依次为启动档、是否启用快捷键、是否在 Xbox 用档位颜色。加 `--save` 才能在下次上电保持。启动档和当前档可不同。R4 只支持 `off off`。

| 开启快捷键后，同时按住约 0.7 秒 | 操作 |
| --- | --- |
| L3 + R3 + 上 / 右 / 下 / 左 | 选择 1 / 2 / 3 / 4 档 |
| L3 + R3 + 三角 | 在 Xbox 且此档启用体感时暂停或恢复 |

松开两个摇杆按键后才能再触发。开启后组合键会由固件接管，游戏中需要这些组合时应关闭快捷键。默认四个档位的灯色为绿、蓝、橙、紫。复制整个档位时会带上颜色。原生灯色仍由原生设置和游戏决定。

### M4 · 自适应扳机

在原生模式编辑，在 Xbox 模式体验。下面依次演示不同设置，选一种试即可。`fields` 列出 60 个字段的取值范围。建议从较小力度开始。

```powershell
& $p edit 4 l.effect=resistance l.start=4 l.force=2
& $p edit 4 r.effect=weapon r.start=3 r.end=6 r.force=2 r.opposite=25
& $p select 4
```

| `effect` | 行为 |
| --- | --- |
| `off` | 停用自定义，允许本档的主电机补偿 |
| `resistance` | 从 `start` 分区起提供阻力 |
| `weapon` | 在 `start` 与 `end` 之间提供突破感 |
| `recoil` | 按住本侧时，主震动从低到高触发短脉冲，最长 60 ms，起始间隔至少 140 ms，频率取 `hz` |
| `hair` | 提早输出满行程，同时提供阻力，例如起点 3 对应约 30% 行程。会改变游戏收到的模拟量 |

`force` 为 1–8，`opposite` 为另一侧原始按压百分比门槛，0 关闭该条件。`start` 取 2–7，`end` 取 3–8 且必须大于起点。只有突破模式使用终点，后坐模式不使用起点。手柄原生游戏反馈继续透传。Xbox 游戏本身的独立扳机震动优先于同侧自定义反馈，自定义反馈又优先于主电机补偿。短行程的模拟量调整独立生效。全停后如仍按着，先松开再按。

## 游戏进程联动

复制 `examples\games.example.json` 到自己的目录，换成任务管理器“详细信息”中的实际文件名和已配置的目标档。规则只比较进程名，忽略大小写，同名进程无法按路径区分。不要写路径、通配符或启动参数。

```json
{
  "Format": "DS5-Pico2W-Games/1",
  "Games": [
    { "Process": "YourGame.exe", "Slot": 2, "Xbox": false }
  ]
}
```

```powershell
& $p watch .\games.json --dry-run
& $p watch .\games.json
```

每两秒检查一次，连续两次一致才行动。多个进程命中时按文件内顺序选第一条。前台运行，Ctrl+C 停止。工具退出后板载功能继续工作，进程联动随之停止。不会启动游戏、向游戏注入程序、联网或自动保存闪存。

- 默认仅在原生模式临时选档。若明确希望匹配后进入 Xbox，同时设置规则 `"Xbox": true` 并运行 `& $p watch .\games.json --allow-xbox`。选档回读成功后才请求切入 Xbox，每次匹配最多请求一次。重新枚举有可能使已启动的游戏丢失手柄，优先推荐先选档再启动游戏。
- **纯 Xbox 模式没有写档接口。** 待切档或退出恢复时会提示实体快捷键。保持工具运行，用 Create + Options 回原生后可自动处理。工具不会强行从 Xbox 切回原生。Ctrl+C 时若仍在 Xbox，可能需要手动选回原档。
- 游戏退出时，仅在接收器和修订号仍对应本次会话时恢复先前档位。手动切档、编辑或重连后，工具让出控制。进程联动不会改启动档或永久保存。

## 回退与边界

- 想停用新功能，先停掉 `watch`，在 M4 原生模式选择一个空白档，或备份后执行 `& $p reset 1`、`& $p select 1`、`& $p options 1 off off`。这三条只改 RAM。
- 可直接刷回 M3、R4 或原先的 R3。R4、M3 会忽略超出本版能力的字段，也会拒绝通过整档导入、重置或复制覆盖这些字段。需清除完整增强设置时请在 M4 操作。R3 不识别增强档，刷回 M4 后旧增强设置可能再度生效。
- 反复重连、发热、扳机不释放、异常音频或严重漂移时停止测试，松开按键并断开供电，保留原配置与诊断信息。[首轮实机记录](GIP-BUILD.md#验证范围)仅覆盖 M4、Windows PC 和普通 DualSense。
- 本系列供 Windows PC 内部试用，未实现 Xbox 主机认证。`1209:000E` 是共享内部测试标识，不用于对外发售或分发设备。详见 [许可与来源](GIP-THIRD-PARTY.md)、[协议](GIP-M4-协议.md)、[构建和验证范围](GIP-BUILD.md)。
