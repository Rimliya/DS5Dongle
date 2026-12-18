// SPDX-License-Identifier: MIT
using Windows.Gaming.Input;

namespace DS5Dongle;

// The GIP device is still owned by xboxgip. Read game input and request
// short, user-initiated effects using the public Windows gamepad interface.
internal static class XboxPad
{
    // All effects run on the UI thread. Only reset our own active pulse,
    // including when the message loop exits before an await can resume.
    static Gamepad? activePad;
    internal static void Stop()
    {
        if (activePad is not { } pad) return;
        try { pad.Vibration=default; }
        catch (Exception) { /* Removed while stopping. */ }
        finally { activePad=null; }
    }

    static readonly GamepadButtons[] Order = [
        GamepadButtons.A,GamepadButtons.B,GamepadButtons.X,GamepadButtons.Y,
        GamepadButtons.LeftShoulder,GamepadButtons.RightShoulder,0,0,
        GamepadButtons.View,GamepadButtons.Menu,GamepadButtons.LeftThumbstick,GamepadButtons.RightThumbstick,
        GamepadButtons.DPadUp,GamepadButtons.DPadDown,GamepadButtons.DPadLeft,GamepadButtons.DPadRight
    ];

    internal static Gamepad? Find()
    {
        Gamepad? result=null;
        foreach (var pad in Gamepad.Gamepads) {
            var raw=RawGameController.FromGameController(pad);
            if (raw?.HardwareVendorId!=0x1209 || raw.HardwareProductId!=0x000e) continue;
            if (result!=null) return null;
            result=pad;
        }
        return result;
    }

    internal static object? Sample(Gamepad? pad)
    {
        if (pad==null) return null;
        var b=pad.GetCurrentReading();
        double[] axes=[b.LeftThumbstickX,-b.LeftThumbstickY,b.RightThumbstickX,-b.RightThumbstickY];
        var buttons=new double[16];
        for(int i=0;i<buttons.Length;i++) buttons[i]=(b.Buttons & Order[i])!=0 ? 1 : 0;
        buttons[6]=b.LeftTrigger; buttons[7]=b.RightTrigger;
        return new { @event="gamepad", axes, buttons };
    }

    internal static async Task Pulse(bool triggers, Func<bool> valid, CancellationToken stop)
    {
        var pad=Find() ?? throw new IOException("未定位到唯一的 Pico Xbox 手柄");
        var active=pad.Vibration;
        if (active.LeftMotor+active.RightMotor+active.LeftTrigger+active.RightTrigger>0)
            throw new IOException("其他程序正在发送震动，请先停止");
        try {
            foreach (var left in new[]{true,false}) {
                if (!valid()) throw new IOException("连接或前台焦点已改变，已停测");
                stop.ThrowIfCancellationRequested();
                activePad=pad;
                pad.Vibration = triggers ?
                    new GamepadVibration { LeftTrigger=left ? .5 : 0, RightTrigger=left ? 0 : .5 } :
                    new GamepadVibration { LeftMotor=left ? .45 : 0, RightMotor=left ? 0 : .45 };
                await Task.Delay(450,stop);
                stop.ThrowIfCancellationRequested();
                pad.Vibration=default;
                activePad=null;
                if (left) await Task.Delay(350,stop);
            }
        } finally { Stop(); }
    }
}
