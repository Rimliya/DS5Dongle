# SPDX-License-Identifier: MIT
# Read-only Windows 11 check for the private GIP builds. No pairing, writes,
# driver changes or background process. Disconnect other controllers first.
[CmdletBinding()]
param(
    [ValidateRange(0, 120)] [int] $Seconds = 0,
    [ValidateRange(-1, 3)] [int] $Slot = -1
)

$ErrorActionPreference = 'Stop'
if ($env:OS -ne 'Windows_NT') { throw 'This test requires Windows.' }
$os = Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion'
"Windows $($os.DisplayVersion) build $($os.CurrentBuildNumber).$($os.UBR)"
$inf = Join-Path $env:windir 'INF\dc1-controller.inf'
$match = (Test-Path -LiteralPath $inf) -and
    (Select-String -LiteralPath $inf -SimpleMatch 'USB\MS_COMP_XGIP10' -Quiet)
"Local dc1-controller.inf contains XGIP10 = $match"
$devices = @(Get-PnpDevice -PresentOnly | Where-Object { $_.InstanceId -like 'USB\VID_1209&PID_000E\*' })
"Present devices with the shared private test ID = $($devices.Count)"
foreach ($device in $devices) {
    $props = @{}
    Get-PnpDeviceProperty -InstanceId $device.InstanceId -KeyName @(
        'DEVPKEY_Device_BusReportedDeviceDesc', 'DEVPKEY_Device_Service',
        'DEVPKEY_Device_CompatibleIds', 'DEVPKEY_Device_MatchingDeviceId',
        'DEVPKEY_Device_DriverInfPath', 'DEVPKEY_Device_DriverVersion',
        'DEVPKEY_Device_ProblemCode', 'DEVPKEY_Device_UpperFilters'
    ) -ErrorAction SilentlyContinue | ForEach-Object { $props[$_.KeyName] = $_.Data }
    "Product = $($props.DEVPKEY_Device_BusReportedDeviceDesc)"
    "PnP status = $($device.Status)   class = $($device.Class)   problem = $($props.DEVPKEY_Device_ProblemCode)"
    "Driver = $($props.DEVPKEY_Device_DriverInfPath)   version = $($props.DEVPKEY_Device_DriverVersion)"
    "Service = $($props.DEVPKEY_Device_Service)   upper filters = $($props.DEVPKEY_Device_UpperFilters -join ', ')"
    "Matched ID = $($props.DEVPKEY_Device_MatchingDeviceId)"
    "Compatible IDs = $($props.DEVPKEY_Device_CompatibleIds -join ', ')"
}
if ($devices.Count -ne 1) {
    'UNVERIFIED - expected exactly one GIP USB device during testing. Zero is normal before plugging it in.'
}

if (-not ('DS5DongleM1.XInput' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
namespace DS5DongleM1 {
    [StructLayout(LayoutKind.Sequential)]
    public struct Pad {
        public UInt32 Packet;
        public UInt16 Buttons;
        public Byte LT, RT;
        public Int16 LX, LY, RX, RY;
    }
    public static class XInput {
        [DllImport("xinput1_4.dll", ExactSpelling = true)]
        [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
        public static extern UInt32 XInputGetState(UInt32 index, out Pad state);
    }
}
'@
}
function Read-GipSample([int] $Index) {
    $pad = New-Object DS5DongleM1.Pad
    $code = [DS5DongleM1.XInput]::XInputGetState($Index, [ref] $pad)
    if ($code -eq 1167) { return }
    if ($code -ne 0) { throw "XInputGetState($Index) failed with $code" }
    $pad
}
function Format-GipSample([int] $Index, $Pad) {
    'slot {0}  packet {1}  buttons 0x{2:X4}  LT {3,3} RT {4,3}  LX {5,6} LY {6,6}  RX {7,6} RY {8,6}' -f
        $Index, $Pad.Packet, $Pad.Buttons, $Pad.LT, $Pad.RT, $Pad.LX, $Pad.LY, $Pad.RX, $Pad.RY
}

$connected = @()
foreach ($i in 0..3) {
    $pad = Read-GipSample $i
    if ($null -ne $pad) {
        $connected += $i
        Format-GipSample $i $pad
    }
}
if (!$connected.Count) {
    'UNVERIFIED - no XInput slot. Check enumeration and START if GIP is plugged in.'
    return
}
'XInput slots do not identify the USB source. Compare with the unplugged baseline.'
if (!$Seconds) { return }
if ($Slot -eq -1) {
    if ($connected.Count -ne 1) { throw 'Multiple slots. Isolate GIP or specify -Slot 0..3.' }
    $Slot = $connected[0]
}
if ($Slot -notin $connected) { throw "Slot $Slot is disconnected." }

"Sampling slot $Slot for $Seconds seconds. Move all controls, then release them."
$watch = [Diagnostics.Stopwatch]::StartNew()
$last = $null
$seen = 0
$peakLT = 0
$peakRT = 0
$min = @(32767,32767,32767,32767)
$max = @(-32768,-32768,-32768,-32768)
$printed = -250
while ($watch.Elapsed.TotalSeconds -lt $Seconds) {
    $pad = Read-GipSample $Slot
    if ($null -eq $pad) { "UNVERIFIED - slot $Slot disconnected during sampling."; return }
    $seen = $seen -bor $pad.Buttons
    $peakLT = [Math]::Max($peakLT, [int]$pad.LT)
    $peakRT = [Math]::Max($peakRT, [int]$pad.RT)
    $axes = @($pad.LX, $pad.LY, $pad.RX, $pad.RY)
    for ($i = 0; $i -lt 4; $i++) {
        $min[$i] = [Math]::Min($min[$i], [int]$axes[$i])
        $max[$i] = [Math]::Max($max[$i], [int]$axes[$i])
    }
    if ($null -eq $last -or $last.Buttons -ne $pad.Buttons -or
        ($watch.ElapsedMilliseconds - $printed -ge 250 -and $pad.Packet -ne $last.Packet)) {
        Format-GipSample $Slot $pad
        $printed = $watch.ElapsedMilliseconds
        $last = $pad
    }
    Start-Sleep -Milliseconds 20
}
'Observed button mask 0x{0:X4}   peak LT {1} RT {2}' -f $seen, $peakLT, $peakRT
"Axis minima LX LY RX RY = $($min -join ' ')"
"Axis maxima LX LY RX RY = $($max -join ' ')"
'Last sample'
Format-GipSample $Slot $pad
