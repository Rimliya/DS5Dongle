# DS5Dongle-GIP 来源与许可

## M4 固件与公开源码

本分支继承 [awalol/DS5Dongle](https://github.com/awalol/DS5Dongle) 的 [MIT 许可](../LICENSE)。新增 GIP、P4 和 DS5Profiles 代码按 MIT 许可发布。Windows 命令行工具的 HID 和 USB 集线器查询来自[公开的 R3 版本](https://github.com/Rimliya/DS5Dongle/tree/gip-m2-r3/desktop)。控制台 0.4.1 是单独分发的应用，其专有部分适用安装包随附的[免费使用许可](https://github.com/Rimliya/DS5Dongle/releases/download/gip-m4-r1/DS5Dongle-Console-0.4.1-LICENSES.txt)。旧版本按开源许可授予的权利继续有效。

- [src/audio.cpp](../src/audio.cpp) 在双模式版本中已有修改，该文件及其修改继续按 [MPL 2.0](../licenses/MPL-2.0.txt) 提供。若分发含有该文件的可执行版本，应保留声明并告知接收者如何取得相应版本的该文件源码。
- [M4 完整包](https://github.com/Rimliya/DS5Dongle/releases/download/gip-m4-r1/DS5Dongle-GIP-M4.zip) 内含与单独下载相同的 UF2、`NOTICE.md`、`src/audio.cpp` 及 `licenses/` 下的 20 份声明。请随固件保留这些材料。固件构建自[公开标签 gip-m4-r1](https://github.com/Rimliya/DS5Dongle/tree/gip-m4-r1)。各依赖保留自身许可。
- 官方 Pico 2 W 使用下列 Raspberry Pi 的 BTstack 和 CYW43 条款。无线资源随所列 SDK 驱动原样编入，仅用于板载芯片。另见 [CYW43439 资源说明](https://github.com/embassy-rs/embassy/tree/main/cyw43-firmware)与 [Infineon Permissive Binary License](https://github.com/embassy-rs/embassy/blob/main/cyw43-firmware/LICENSE-permissive-binary-license-1.0.txt)。
- [1209:000E](https://pid.codes/1209/000E/) 是非唯一的内部测试 PID，不能用于生产、销售、转交或分发的设备。项目未经 Sony、Microsoft 或 Raspberry Pi 背书。商标分别归各自权利人所有。

## M0 / M1 历史记录

以下内容对应早期测试包及当时的依赖版本。

本轮固件用于 Raspberry Pi Pico 2 W 本地验证。M1 使用[共享内部测试 PID](https://pid.codes/1209/000E/)，不能用它生产、销售或分发设备。下列资料用于追溯本次实现与二进制的来源。交付包中 `licenses/` 保留依赖原文，`source/src/audio.cpp` 是原版固件使用的未改动源文件。

## 固件及依赖

- [awalol/DS5Dongle](https://github.com/awalol/DS5Dongle/blob/3c4377489e31469c2d259f0f5487108f5bd864a3/LICENSE) 为基线，MIT，Copyright (c) 2026 awalol。保留仓库根目录 LICENSE。原版 [audio.cpp](https://github.com/awalol/DS5Dongle/blob/3c4377489e31469c2d259f0f5487108f5bd864a3/src/audio.cpp) 的文件头另列 [MPL 2.0](https://mozilla.org/MPL/2.0/)，文件未改动。原版 USB 描述符与 TinyUSB 配置分别保留 HiFiPhile、Ha Thach 的 MIT 声明。
- [Pico SDK 2.3.1](https://github.com/raspberrypi/pico-sdk/blob/079c6f39023649b154152db30f1d781e884879bc/LICENSE.TXT) 使用 BSD-3-Clause，组件另有条款。包中另附 pico_printf、CMSIS stub 许可。[TinyUSB](https://github.com/hathach/tinyusb/blob/98741b55959564746998d0453c32d87064629d7c/LICENSE) 为 MIT，Ha Thach 及贡献者。
- 随附 [Newlib 声明](https://sourceware.org/newlib/COPYING.NEWLIB)、GCC 15.2 的 [Runtime Library Exception](https://github.com/gcc-mirror/gcc/blob/releases/gcc-15.2.0/COPYING.RUNTIME) 与配套 [GPLv3 文本](https://github.com/gcc-mirror/gcc/blob/releases/gcc-15.2.0/COPYING3)。这些文件用于记录工具链运行库条款。包中不包含编译器。
- [BlueKitchen BTstack](https://github.com/bluekitchen/btstack/blob/eb0bb8b5ea6d234ccb940313b47f7a5c3b4e20ec/LICENSE) 与 [Raspberry Pi 的 BTstack 许可](https://github.com/raspberrypi/pico-sdk/blob/079c6f39023649b154152db30f1d781e884879bc/src/rp2_common/pico_btstack/LICENSE.RP) 一并保留，后者列明 Pico 2 W。George Robotics 的 [CYW43 驱动](https://github.com/georgerobotics/cyw43-driver/blob/055d64274b014dd7b1c2fc94d26e8a18face7124/LICENSE.RP) 随附 LICENSE、LICENSE.RP。板载无线固件的条款也须单独核实后再考虑对外分发。
- 原版音频使用 [Xiph.Org Opus](https://github.com/xiph/opus/blob/2d862ea14b233e5a3f3afaf74d96050691af3cd5/COPYING) 和 [Cockos WDL Resampler](https://github.com/justinfrankel/WDL/blob/afc0f78dca4a1743a948839ac75f4d7059d739c3/WDL/resample.cpp)。保留 COPYING 和 resample.cpp 文件头。本轮沿用上游的本地重采样特化，未改子模块。
- M1 的报文、命令号、GUID 和 USB 字段依据 Microsoft 的 [MS-GIPUSB](https://learn.microsoft.com/en-us/openspecs/windows_protocols/ms-gipusb/e7c90904-5e21-426e-b9ad-d82adeee0dbc) 及 [XInput 硬件开发资料](https://learn.microsoft.com/en-us/windows/win32/api/_xinput/)。测试包未包含 Microsoft 文档、元数据编译器、驱动或系统 DLL。产品名称用于说明互操作目标，不表示取得认证或商标许可。

## 只读参考

- [OpenStickCommunity/GP2040-CE](https://github.com/OpenStickCommunity/GP2040-CE/blob/85fdca6860b700dce6859b3b3d824334f257f9c7/src/drivers/xbone/XBOneDriver.cpp) 的 XBOneDriver、XBOneDescriptors、XGIPProtocol 和认证模块用于比对枚举与状态管理。M1 单独实现 PC 侧的 USB 类驱动和协议，未合入其队列、认证或 USB Host 实现。下面保留项目的[署名和 MIT 原文](https://github.com/OpenStickCommunity/GP2040-CE/blob/85fdca6860b700dce6859b3b3d824334f257f9c7/LICENSE)。
- [rittensus/DS5Dongle](https://github.com/rittensus/DS5Dongle/blob/bcb3db67ae34af464397766036f1fa31b16b907b/src/xinput.cpp) 的 Xbox 360 路线仅用于区别 XUSB 和 GIP。该快照 [LICENSE](https://github.com/rittensus/DS5Dongle/blob/bcb3db67ae34af464397766036f1fa31b16b907b/LICENSE) 保留 awalol 的 MIT 署名。
- [sqlCRT/ds5dongle-bl618-opensource](https://github.com/sqlCRT/ds5dongle-bl618-opensource/blob/f7e36e1fb13151a7e9d376fe2f74f29cca104185/NOTICE) 为 GPL-3.0 的另一平台移植。未复制、编译或链接其源码、库或固件。

## GP2040-CE

```text
MIT License

Copyright (c) 2024 OpenStickCommunity (gp2040-ce.info)
Copyright (c) 2021 Jason Skuby (mytechtoybox.com)

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```
