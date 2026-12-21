// SPDX-License-Identifier: MIT
namespace DS5Dongle;

// G2, R1 and P4 all encode 20 bytes as upper-case hex after a two-character ID.
internal static class DeviceState
{
    public static bool ValidTrace(string? s, string prefix) =>
        s is {Length:42} && s.StartsWith(prefix, StringComparison.Ordinal) && s.AsSpan(2).IndexOfAnyExcept("0123456789ABCDEF") < 0;

    public static bool XboxConnected(string trace)
    {
        if (!ValidTrace(trace, "G2")) throw new InvalidDataException("无法识别 GIP 诊断记录");
        var data = Convert.FromHexString(trace.AsSpan(2));
        return (data[18] & 1) != 0;
    }
}
