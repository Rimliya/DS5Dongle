// SPDX-License-Identifier: MIT
namespace DS5Dongle;

internal readonly record struct Battery(int? Level, int? State, bool Invalid=false)
{
    public static Battery Native(int state, int level) => state switch
    {
        0 or 1 when level is >= 0 and <= 10 => new(level * 10, state),
        2 => new(100, 2),
        10 or 11 or 15 => new(null, state),
        _ => default
    };

    public static Battery Xbox(int code) => code switch
    {
        >= 1 and <= 11 => Native(0, code - 1),
        >= 12 and <= 22 => Native(1, code - 12),
        23 => Native(2, 10),
        24 => Native(10, 0),
        25 => Native(11, 0),
        26 => Native(15, 0),
        0 => default, // M2 / R2 did not include a power sample
        _ => new(null,null,true)
    };

    public bool Low => Level is <= 20 && State == 0;

    public string Caption => State switch
    {
        1 => $"充电中 · {Level}%",
        2 => "已充满 · 100%",
        10 => "电压异常",
        11 => "温度异常",
        15 => "充电异常",
        _ => Level.HasValue ? $"电量约 {Level}%" : "电量未知"
    };
}

internal sealed record DeviceState(string Mode, bool Connected, Battery Battery, bool Active = false,
    string? Trace = null, string? Motors = null, string? Issue = null)
{
    public static DeviceState Missing(string? reason = null) => new("offline", false, default, Issue: reason);
    public string ModeName => Mode switch { "native" => "DualSense", "xbox" => "Xbox One", _ => "DS5Dongle" };
    public string Caption => Issue ?? (Connected ? Battery.Caption : Mode == "offline" ? "未检测到设备" : "手柄未连接");
    public string Summary => ModeName + " · " + (Connected ? "已连接 · " : "") + Caption;

    public static bool ValidTrace(string? s, string prefix) =>
        s is {Length:42} && s.StartsWith(prefix, StringComparison.Ordinal) && s.AsSpan(2).IndexOfAnyExcept("0123456789ABCDEF") < 0;

    public static DeviceState Xbox(string trace, string? motors)
    {
        if (!ValidTrace(trace, "G2")) throw new InvalidDataException("无法识别 GIP 诊断记录");
        var data = Convert.FromHexString(trace.AsSpan(2));
        bool connected = (data[18] & 1) != 0;
        return new("xbox", connected, connected ? Battery.Xbox(data[18] >> 3) : default,
            data[0] == 4, trace, ValidTrace(motors, "R1") ? motors : null);
    }

    public static DeviceState Native(byte[]? input, bool linked)
    {
        if (!linked) return new("native",false,default);
        if (input is not {Length:64} || input[0] != 1) return new("native",true,default);
        var b = input[53];
        return new("native", true, Battery.Native(b >> 4, b & 15));
    }
}

// Suppress the short USB disconnect/reconnect during a profile change.
// Announce one low-battery warning until recharged or another link starts.
internal sealed class Announcements
{
    DeviceState? previous;
    bool warned;
    long? lost;
    public string? Accept(DeviceState next, long now)
    {
        var old = previous;
        if (old?.Connected == true && !next.Connected)
        {
            lost ??= now;
            if (now - lost < 2300) return null;
        }
        lost = null;
        previous = next;
        if (!next.Connected || next.Battery.Level > 20 || next.Battery.State is 1 or 2) warned = false;
        bool low = next.Connected && next.Battery.Low && !warned;
        warned |= low;
        if (old?.Connected == true && !next.Connected) return "手柄连接已断开";
        var warning=low ? " · 电量较低 · " + next.Battery.Caption : "";
        if (old?.Connected == false && next.Connected)
            return "手柄已连接 · " + next.ModeName + (low ? warning : " · " + next.Caption);
        if (old?.Connected == true && next.Connected && old.Mode != next.Mode)
            return "已切换到 " + next.ModeName + warning;
        if (low) return "手柄电量较低 · " + next.Battery.Caption;
        return null;
    }
    public bool Pending => lost.HasValue;
}
