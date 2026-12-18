# SPDX-License-Identifier: MIT
# One read-only USB string request via the parent hub. No driver changes.
[CmdletBinding()]
param([switch]$CheckStandard, [switch]$Motor)
$ErrorActionPreference = 'Stop'
if ($CheckStandard -and $Motor) { throw 'Choose either -CheckStandard or -Motor.' }

function Show-GipMotor([string] $Value) {
    if ($Value -cnotmatch '^R1[0-9A-F]{40}$') { throw 'No M2 R2 motor data.' }
    $b = foreach ($i in 0..19) { [Convert]::ToInt32($Value.Substring(2 + 2*$i, 2), 16) }
    "Raw = $Value"
    "Commands = $($b[0]+256*$b[1])   BT queued = $($b[2]+256*$b[3])   output errors = $($b[4])"
    "Improved rumble = $([bool]$b[5])   controller firmware = 0x$('{0:X4}' -f ($b[6]+256*$b[7]))"
    "Last nonzero mask = 0x$('{0:X2}' -f $b[8])   LT RT L R = $($b[9..12] -join ' ')"
    "Duration = $($b[13]*10) ms   delay = $($b[14]*10) ms   repeat = $($b[15])"
    "Current queued LT RT L R = $($b[16..19] -join ' ')"
    'Output counts describe firmware activity only. Physical movement needs hands-on verification.'
}

function Show-GipTrace([string] $Value) {
    if ($Value -cnotmatch '^G2[0-9A-F]{40}$') { throw 'Unexpected M1 R2 diagnostic format.' }
    $b = foreach ($i in 0..19) { [Convert]::ToInt32($Value.Substring(2 + 2*$i, 2), 16) }
    $states = 'Arrival','Metadata','WaitAck','Idle','Active','PowerDown','ResetDelay','Off'
    if ($b[0] -ge $states.Count) { throw 'Unknown GIP state.' }
    "Raw = $Value"
    "State = $($states[$b[0]])   pending IN = 0x$('{0:X2}' -f $b[1])   cursor = $($b[11])/194"
    "Hello = $($b[2])   metadata requests = $($b[3])   ACKs = $($b[4])   last ACK offset = $($b[5])"
    "Metadata complete = $($b[6])   START = $($b[7])   ACK timeouts = $($b[8])"
    "Last OUT header = $($Value.Substring(26,8))   USB errors = $($b[19])"
    "USB opened = $([bool]($b[18] -band 4))   OUT armed = $([bool]($b[18] -band 2))"
    "DS5 input seen since link down = $([bool]($b[18] -band 1))   decoded BT = $($b[16] + 256*$b[17])   completed GIP input = $($b[9] + 256*$b[10])"
    $battery = $b[18] -shr 3
    if (!($b[18] -band 1)) { 'Battery unavailable (no controller)' }
    elseif ($battery -in 1..11) { "Discharging, approx. $(10*($battery-1))%" }
    elseif ($battery -in 12..22) { "Charging, approx. $(10*($battery-12))%" }
    elseif ($battery -eq 23) { 'Fully charged' }
    elseif ($battery -in 24..26) { "Battery error code $battery" }
    else { 'Battery unavailable (M2 R2 or unknown state)' }
    'Counters wrap (reports 16-bit, other counters 8-bit). Verify game input separately with test-gip-windows.ps1.'
}

$matchId = if ($CheckStandard) { '^USB\\VID_054C&PID_(0CE6|0DF2)\\' } else { '^USB\\VID_1209&PID_000E\\' }
$devices = @(Get-PnpDevice -PresentOnly | Where-Object { $_.InstanceId -match $matchId })
if ($devices.Count -ne 1) { throw "Expected one matching USB device, found $($devices.Count)." }
$deviceId = $devices[0].InstanceId
$props = @{}
Get-PnpDeviceProperty -InstanceId $deviceId -KeyName 'DEVPKEY_Device_Parent','DEVPKEY_Device_Address','DEVPKEY_Device_BusReportedDeviceDesc' |
    ForEach-Object { $props[$_.KeyName] = $_.Data }
$hub = $props.DEVPKEY_Device_Parent
$port = [int]$props.DEVPKEY_Device_Address
if (!$hub -or $port -notin 1..255) { throw 'Unable to identify USB hub port.' }
if (!$CheckStandard -and $props.DEVPKEY_Device_BusReportedDeviceDesc -cnotin @('Pico 2 W GIP M1 R2','Pico 2 W GIP M2')) {
    throw 'Unrecognized GIP product. No diagnostic request sent.'
}
if ($Motor -and $props.DEVPKEY_Device_BusReportedDeviceDesc -cne 'Pico 2 W GIP M2') {
    throw 'Motor diagnostics require M2 R2.'
}

if (-not ('DS5DongleM2.Hub' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.ComponentModel;
using System.Runtime.InteropServices;
using System.Text;
using Microsoft.Win32.SafeHandles;
namespace DS5DongleM2 {
    public static class Hub {
        [DllImport("cfgmgr32.dll", CharSet = CharSet.Unicode)]
        static extern int CM_Get_Device_Interface_ListW(ref Guid cls, string id,
            [Out] char[] buffer, int count, int flags);
        [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
        static extern SafeFileHandle CreateFileW(string path, uint access, uint share,
            IntPtr sec, uint disposition, uint flags, IntPtr template);
        [DllImport("kernel32.dll", SetLastError = true)]
        static extern bool DeviceIoControl(SafeFileHandle hub, uint code, byte[] input, int length,
            [Out] byte[] output, int capacity, out int returned, IntPtr overlapped);

        public static string Read(string hub, int port, byte index) {
            var cls = new Guid("f18a0e88-c30c-11d0-8815-00a0c906bed8");
            var paths = new char[4096];
            int cr = CM_Get_Device_Interface_ListW(ref cls, hub, paths, paths.Length, 0);
            if (cr != 0 || paths[0] == 0) throw new InvalidOperationException("Cannot locate USB hub: " + cr);
            string path = new string(paths, 0, Array.IndexOf(paths, '\0'));
            using (var h = CreateFileW(path, 0, 3, IntPtr.Zero, 3, 0, IntPtr.Zero)) {
                if (h.IsInvalid) throw new Win32Exception(Marshal.GetLastWin32Error());
                // USB_DESCRIPTOR_REQUEST. Only GET_DESCRIPTOR(STRING), en-US.
                byte[] request = { (byte)port,0,0,0, 0x80,6,index,3,9,4,255,0 };
                var reply = new byte[12 + 255];
                int used;
                // IOCTL_USB_GET_DESCRIPTOR_FROM_NODE_CONNECTION (usbioctl.h)
                if (!DeviceIoControl(h,0x220410,request,request.Length,reply,reply.Length,out used,IntPtr.Zero))
                    throw new Win32Exception(Marshal.GetLastWin32Error());
                if (used < 14 || reply[13] != 3 || reply[12] < 2 ||
                    (reply[12] & 1) != 0 || 12 + reply[12] > used)
                    throw new InvalidOperationException("Incomplete USB string response.");
                return Encoding.Unicode.GetString(reply,14,reply[12]-2);
            }
        }
    }
}
'@
}
$index = if ($CheckStandard) { 2 } elseif ($Motor) { 0xf1 } else { 0xf0 }
$value = [DS5DongleM2.Hub]::Read($hub, $port, $index)
if ($CheckStandard) { "Standard USB product string = $value" }
elseif ($Motor) { Show-GipMotor $value }
else { Show-GipTrace $value }
