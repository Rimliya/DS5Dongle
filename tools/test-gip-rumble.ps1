# SPDX-License-Identifier: MIT
# One-shot, local Windows test. No driver installation. Use powershell.exe (5.1)
# for Windows.Gaming.Input. Close games and disconnect all other pads first.
[CmdletBinding()]
param([ValidateSet('All','Main','Triggers','Check')] [string]$Part='All')
$ErrorActionPreference = 'Stop'
if ($env:OS -ne 'Windows_NT') { throw 'Requires Windows.' }
if ($Part -in 'All','Triggers' -and $PSVersionTable.PSEdition -ne 'Desktop') {
    throw 'Use Windows PowerShell 5.1 (powershell.exe) for the WinRT trigger test.'
}
if (-not ('M2Rumble.XInput' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
namespace M2Rumble {
    public static class XInput {
        [DllImport("xinput1_4.dll", ExactSpelling = true)]
        [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
        static extern uint XInputGetState(uint index, out State state);
        [DllImport("xinput1_4.dll", ExactSpelling = true)]
        [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
        static extern uint XInputSetState(uint index, ref Vibration v);
        [StructLayout(LayoutKind.Sequential,Size=16)]
        struct State { public uint Packet; }
        [StructLayout(LayoutKind.Sequential)]
        struct Vibration { public ushort Left, Right; }
        public static bool Connected(uint slot) {
            State s;
            return XInputGetState(slot,out s) == 0;
        }
        public static void Set(uint slot, ushort l, ushort r) {
            var v = new Vibration { Left = l, Right = r };
            uint result = XInputSetState(slot, ref v);
            if (result != 0) throw new InvalidOperationException("XInputSetState: " + result);
        }
    }
}
'@
}

function Get-GipSlot {
    $slots = @(0..3 | Where-Object { [M2Rumble.XInput]::Connected($_) })
    if ($slots.Count -ne 1) { throw 'Expected exactly one XInput slot. Disconnect any other pads.' }
    $slots[0]
}
function Read-GipMotor {
    $trace = @(& "$PSScriptRoot\read-gip-status.ps1" -Motor)
    $raw = $trace[0]
    if ($raw -cnotmatch '^Raw = R1([0-9A-F]{40})$') { throw 'M2 R2 motor diagnostics not available.' }
    $hex = $Matches[1]
    $b = foreach ($i in 0..19) { [Convert]::ToInt32($hex.Substring(2*$i, 2), 16) }
    [pscustomobject]@{
        Trace=$trace; Commands=($b[0]+256*$b[1]); Writes=($b[2]+256*$b[3])
        Errors=$b[4]; Moving=($b[16]+$b[17]+$b[18]+$b[19])
    }
}
$info = @(& "$PSScriptRoot\test-gip-windows.ps1")
if ($info -cnotcontains 'Product = Pico 2 W GIP M2' -or
    !($info -match '^Service = (?:xboxgip\s|dc1-controller\s+upper filters = .*\bxboxgip\b)') -or
    !($info -match '^PnP status = OK .+problem = 0$')) {
    throw 'No healthy Pico 2 W GIP M2 with the inbox xboxgip driver.'
}
$active = @(& "$PSScriptRoot\read-gip-status.ps1")
if (!($active -match '^State = Active ') -or !($active -match '^DS5 input seen since link down = True ')) {
    throw 'Switch to Xbox mode and connect the controller before this test.'
}
$before = Read-GipMotor
$before.Trace
if ($before.Moving) { throw 'Close games and wait for the pad to stop first.' }
$slot = Get-GipSlot
"XInput slot $slot"
if ($Part -eq 'Check') { 'Read-only check complete.'; return }
if ($Part -in 'All','Main') {
    try {
        'XInput left motor 45%'
        [M2Rumble.XInput]::Set($slot,29491,0)
        Start-Sleep -Milliseconds 500
        [M2Rumble.XInput]::Set($slot,0,0)
        Start-Sleep -Milliseconds 500
        if ((Get-GipSlot) -ne $slot) { throw 'Controller changed.' }
        'XInput right motor 45%'
        [M2Rumble.XInput]::Set($slot,0,29491)
        Start-Sleep -Milliseconds 500
    } finally {
        [M2Rumble.XInput]::Set($slot,0,0)
    }
    Start-Sleep -Milliseconds 600
}
if ($Part -in 'All','Triggers') {
    [Windows.Gaming.Input.GamepadVibration,Windows.Gaming.Input,ContentType=WindowsRuntime] | Out-Null
    $gamepad = [Windows.Gaming.Input.Gamepad,Windows.Gaming.Input,ContentType=WindowsRuntime]
    $pads = @($gamepad::Gamepads)
    if (!$pads.Count) {
        # Windows.Gaming.Input discovers already-connected pads asynchronously.
        Start-Sleep -Milliseconds 900
        $pads = @($gamepad::Gamepads)
    }
    if ($pads.Count -ne 1 -or (Get-GipSlot) -ne $slot) { throw 'Need exactly one Windows.Gaming.Input gamepad.' }
    $pad = $pads[0]
    $raw = [Windows.Gaming.Input.RawGameController,Windows.Gaming.Input,ContentType=WindowsRuntime]::FromGameController($pad)
    if ($raw.HardwareVendorId -ne 0x1209 -or $raw.HardwareProductId -ne 0x000e) {
        throw 'Windows.Gaming.Input is targeting another device.'
    }
    $stop = New-Object Windows.Gaming.Input.GamepadVibration
    # Some Windows builds drop WGI output from a background console.
    # This short-lived focus window also tells the tester which side is active.
    Add-Type -AssemblyName System.Windows.Forms
    $form = New-Object System.Windows.Forms.Form
    $form.Text = 'DS5Dongle  /  Xbox One GIP'
    $form.StartPosition = 'CenterScreen'
    $form.ClientSize = New-Object System.Drawing.Size(440,148)
    $form.BackColor = [System.Drawing.Color]::FromArgb(18,20,28)
    $form.ForeColor = [System.Drawing.Color]::FromArgb(82,233,143)
    $label = New-Object System.Windows.Forms.Label
    $label.AutoSize = $false
    $label.Dock = 'Fill'
    $label.TextAlign = 'MiddleCenter'
    $label.Font = New-Object System.Drawing.Font('Segoe UI',16)
    $label.Text = 'Click here to focus  /  L2 + R2 test'
    $form.Controls.Add($label)
    $clock = [Diagnostics.Stopwatch]::StartNew()
    $timer = New-Object System.Windows.Forms.Timer
    $timer.Interval = 500
    $progress = @{step=0; fail=''; log=@()}
    $timer.Add_Tick({
        try {
            if (!$form.ContainsFocus) {
                if (!$progress.step -and $clock.Elapsed.TotalSeconds -lt 25) { return }
                throw 'This test requires foreground focus.'
            }
            if ($progress.step -in 2,4) {
                if ((Get-GipSlot) -ne $slot) { throw 'Controller changed.' }
                $motor = if ($progress.step -eq 2) { 'LeftTrigger' } else { 'RightTrigger' }
                $v = New-Object Windows.Gaming.Input.GamepadVibration
                $v.$motor = 0.5
                $label.Text = "$motor   /   50%"
                $pad.Vibration = $v
                $progress.log += "Windows.Gaming.Input $motor 50%, readback $($pad.Vibration.$motor)"
            } elseif ($progress.step -in 3,5) {
                $pad.Vibration = $stop
                $label.Text = 'Stop'
            } else {
                $label.Text = 'Ready    L2    /    R2'
            }
            if ($progress.step -ge 6) { $form.Close() }
            $progress.step++
        } catch {
            $progress.fail = $_.Exception.Message
            $form.Close()
        }
    })
    try {
        $timer.Start()
        [void]$form.ShowDialog()
        $progress.log
        if ($progress.fail) { throw $progress.fail }
        if ($progress.step -lt 7) { throw 'Test cancelled.' }
    } finally {
        $timer.Dispose()
        $form.Dispose()
        $pad.Vibration = $stop
    }
}
$after = Read-GipMotor
$after.Trace
$cmd = ($after.Commands - $before.Commands) -band 65535
$writes = ($after.Writes - $before.Writes) -band 65535
"Observed delta: $cmd GIP commands, $writes BT packets queued."
if (!$cmd -or !$writes -or $after.Moving -or $before.Errors -ne $after.Errors) {
    throw 'Inconclusive motor trace or output error. Check the controller and repeat separately.'
}
'Physical vibration and release UNVERIFIED until confirmed by the tester.'
