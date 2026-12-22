# DS5Dongle · Dual-mode DualSense adapter for Pico 2 W

[简体中文](README.md) · [Release notes](https://github.com/Rimliya/DS5Dongle/releases/tag/gip-m4-r1) · [Build M4](docs/GIP-BUILD.md) · [P4 protocol](docs/GIP-M4-协议.md)

Connect a DualSense wirelessly to a Windows 11 PC using a Raspberry Pi Pico 2 W. It starts in native DualSense mode. Hold **Create + Options** for about two seconds to switch to Xbox One mode on Windows. Repeat to return. This briefly disconnects USB input and audio. Switch before starting the game.

> [!IMPORTANT]
> The GIP implementation uses [shared test ID `1209:000E`](https://pid.codes/1209/000E/). This non-unique ID is for in-house testing only. It must not be used on devices that are sold, manufactured or redistributed. Xbox consoles are unsupported.

## M4 firmware for Pico 2 W

**[Download UF2](https://github.com/Rimliya/DS5Dongle/releases/download/gip-m4-r1/DS5Dongle-GIP-pico2_w-M4.uf2)** · [Full bundle](https://github.com/Rimliya/DS5Dongle/releases/download/gip-m4-r1/DS5Dongle-GIP-M4.zip) · [Firmware SHA-256](https://github.com/Rimliya/DS5Dongle/releases/download/gip-m4-r1/DS5Dongle-GIP-M4-SHA256SUMS.txt) · [Notices](docs/GIP-THIRD-PARTY.md)

Back up your settings. With the Pico unplugged, hold BOOTSEL and connect it to the PC. Release the button when the RP2350 drive appears. Copy only `DS5Dongle-GIP-pico2_w-M4.uf2` and wait for the drive to disappear. The bundle contains the same image, DS5Profiles, example profiles, notices and MPL audio source. Keep the notices with the firmware. If you already use this M4 image, no reflash is required.

## Windows console 0.4.3

[Installer](https://github.com/Rimliya/DS5Dongle/releases/download/gip-m4-r1/DS5Dongle-Console-0.4.3-win-x64.msi) · [Portable ZIP](https://github.com/Rimliya/DS5Dongle/releases/download/gip-m4-r1/DS5Dongle-Console-0.4.3-win-x64-portable.zip) · [SHA-256](https://github.com/Rimliya/DS5Dongle/releases/download/gip-m4-r1/DS5Dongle-Console-0.4.3-SHA256SUMS.txt) · [Freeware terms and notices](https://github.com/Rimliya/DS5Dongle/releases/download/gip-m4-r1/DS5Dongle-Console-0.4.3-LICENSES.txt)

The optional, Chinese-language console is free to use and closed source. It requires Windows 11 x64, the [.NET 10 Desktop Runtime x64](https://dotnet.microsoft.com/download/dotnet/10.0) and [WebView2](https://developer.microsoft.com/microsoft-edge/webview2/). The binaries are unsigned. Verify the checksum, exit any older copy from the tray, then install the MSI or extract the ZIP and run `DS5Dongle.exe`. It installs no drivers and does not flash firmware. If you already run M4, connect directly.

MSI upgrades preserve your current sign-in preference and leave existing shortcuts in place. If an earlier update already removed your startup shortcut, re-enable **开机自启动** in the tray menu.

![Windows console](docs/images/console-workbench.png)

## Xbox profiles

In native DualSense mode, back up all four profiles, edit a slot, apply it temporarily and make it active. Switch to Xbox mode to try trigger compensation, gyro aiming, remapping and adaptive trigger effects. Stick calibration works in both modes. If enabled, hold L3 + R3 and D-pad up, right, down or left for about 0.7 seconds to select slots 1–4.

Return to native mode to save the slot to flash. Unsaved changes are lost at power-off. Boot preferences are saved separately. The optional process matcher runs locally, defaults to off and requires the console or `DS5Profiles watch` to stay open. Normal input does not require a running app.

## Build from source

Clone with `git clone --recurse-submodules --branch gip-m4-r1 https://github.com/Rimliya/DS5Dongle.git`. GitHub source archives omit the submodules. With the [pinned Pico SDK and TinyUSB](docs/GIP-BUILD.md), Arm GNU toolchain, CMake, Ninja and Python available, run `python -B tools/build-gip-stages.py --stage m4`. The image is written to `build/m4-work/m4/ds5-bridge.uf2`. Omitting `--stage m4` runs the full Windows build and checks, which also require MinGW GCC/G++ and .NET 10 SDK.

The [DS5Profiles CLI](tools/DS5Profiles/) can be built independently with `dotnet publish tools/DS5Profiles/DS5Profiles.csproj -c Release --self-contained false -o build/cli`. Try `build/cli/DS5Profiles.exe show examples/02-auto.json` without connecting a device.

Based on [awalol/DS5Dongle](https://github.com/awalol/DS5Dongle). See the [MIT license](LICENSE), [MPL-covered audio source](src/audio.cpp), [MPL 2.0](licenses/MPL-2.0.txt) and [third-party notices](docs/GIP-THIRD-PARTY.md). The separate console has its own terms.
