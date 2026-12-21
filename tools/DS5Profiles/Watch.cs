// SPDX-License-Identifier: MIT
using System.ComponentModel;
using System.Diagnostics;
using DS5Dongle;

namespace DS5Profiles;

internal sealed record Rule(string Process,int Slot,bool Xbox=false);
internal sealed record Rules(string Format,Rule[] Games)
{
    public const string Version="DS5-Pico2W-Games/1";
    public void Validate()
    {
        if (Format!=Version || Games is not {Length:>=1 and <=128})
            throw new InvalidDataException("游戏规则文件格式错误，应含 1 至 128 项");
        HashSet<string> unique=new(StringComparer.OrdinalIgnoreCase);
        foreach (var rule in Games) {
            if (rule is null || string.IsNullOrWhiteSpace(rule.Process) || rule.Process.Length is <=4 or >180 ||
                !rule.Process.EndsWith(".exe",StringComparison.OrdinalIgnoreCase) ||
                rule.Process.IndexOfAny(Path.GetInvalidFileNameChars())>=0 || rule.Process!=rule.Process.Trim() ||
                !unique.Add(rule.Process))
                throw new InvalidDataException("请用不重复的游戏文件名，例如 Game.exe，不填路径、通配符或参数");
            Tuning.Slot(rule.Slot);
        }
    }
    public Rule? Match(IEnumerable<string> names)
    {
        var set=names.ToHashSet(StringComparer.OrdinalIgnoreCase);
        return Games.FirstOrDefault(x=>set.Contains(x.Process));
    }
    public Rule? Running()
    {
        // Only look at process base names. Never open a process for writing,
        // execute a path from JSON, inject code or inspect process memory.
        var processes=Process.GetProcesses();
        try {
            var names=new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            foreach (var p in processes) {
                try { names.Add(p.ProcessName+".exe"); }
                catch (Exception e) when (e is InvalidOperationException or Win32Exception) { }
            }
            return Match(names);
        } finally {
            foreach (var p in processes) p.Dispose();
        }
    }
}

// Wait for two equal samples before acting. During the transition, don't
// enter Xbox for a process that might just have exited.
internal sealed class Debounce
{
    Rule? candidate;
    bool seen;
    public bool Stable(Rule? current)
    {
        bool stable=seen && candidate==current;
        seen=true;
        candidate=current;
        return stable;
    }
}

// Own only changes we issued AND read back. A manual change (even away and
// back), a replaced device or reconnect releases ownership for this game.
internal sealed class Matcher
{
    Snapshot? own,waiting;
    Rule? previous;
    int baseline;
    bool paused,attempted;
    public bool Pending=>own!=null;
    public string Idle()
    {
        previous=null;
        waiting=null;
        paused=attempted=false;
        return "等待匹配游戏";
    }

    public string Step(Rule? rule,Snapshot state,Func<int,Snapshot> select,Action? enterXbox)
    {
        if (previous!=rule) { paused=attempted=false; previous=rule; waiting=null; }
        if ((own ?? waiting) is { } expected && (expected.Revision!=state.Revision || expected.Stage!=state.Stage ||
                                     expected.Active!=state.Active)) {
            own=waiting=null;
            paused=rule!=null;
        }
        if (paused) return "检测到手动变更或重连，已让出控制，等待当前游戏退出";
        if (own==null && rule==null) return "等待匹配游戏";
        int next=rule?.Slot ?? baseline;
        var what=rule==null ? "恢复" : rule.Process;
        if (next!=state.Active) {
            if (state.Xbox) {
                // No ownership, and hence no restore, until the request can
                // actually run. A physical choice while waiting wins too.
                waiting=state;
                string how=(state.Flags&1)!=0 ? $"L3 + R3 + {new[]{"上","右","下","左"}[next-1]} 长按 0.7 秒" : "档位快捷键未启用";
                return $"{what} · 当前 {state.Active}，待选 {next} · {how}，或切回原生后自动处理";
            }
            var applied=select(next);
            if (applied.Active!=next || applied.Stage!=state.Stage || applied.Revision!=unchecked(state.Revision+1))
                throw new IOException("档位选择未确认");
            if (own==null) baseline=state.Active;
            waiting=null;
            state=own=applied;
        }
        if (rule==null) {
            own=null;
            return $"已恢复档位 {next}";
        }
        if (own==null) { own=state; baseline=state.Active; }
        if (rule.Xbox && !state.Xbox && !attempted && enterXbox!=null) {
            attempted=true;
            enterXbox();
            return $"{what} · 档位 {next} · 已请求进入 Xbox，等待设备重新枚举";
        }
        string extra=rule.Xbox && !state.Xbox ? " · 如需 Xbox 请按 Create + Options" : "";
        return $"{what} · 档位 {next} · {(state.Xbox?"Xbox":"原生")}{extra}";
    }
}

internal static class Watch
{
    static string Tick(Matcher m,Rule? rule,bool allowXbox)
    {
        var ep=Endpoint.Detect() ?? throw new IOException("等待接收器");
        if (ep.Mode=="xbox")
            return m.Step(rule,Snapshot.FromDiagnostic(Xbox.Read(ep),true),_=>throw new InvalidOperationException(),null);
        using var handle=new Native(ep,true);
        var s=new Session(handle);
        return m.Step(rule,s.State,number=>{s.Select(number);return s.State;},allowXbox ? () => {
            handle.EnterXbox(s.State);
        } : null);
    }
    public static void Run(Rules rules,bool dry,bool allowXbox)
    {
        rules.Validate();
        if (dry) {
            var hit=rules.Running();
            Console.WriteLine(hit==null ? "未匹配，未访问接收器" : $"匹配 {hit.Process}，目标档位 {hit.Slot}，未访问接收器");
            return;
        }
        Console.WriteLine("按列表顺序匹配游戏，每 2 秒检查一次。按 Ctrl+C 停止。仅原生模式可以自动切档。");
        using var stop=new ManualResetEventSlim();
        ConsoleCancelEventHandler cancel=(_,e)=>{e.Cancel=true;stop.Set();};
        Console.CancelKeyPress+=cancel;
        Matcher m=new();
        string last="";
        Debounce samples=new();
        try {
            do {
                string message;
                try {
                    var seen=rules.Running();
                    if (!samples.Stable(seen)) continue;
                    message=seen==null && !m.Pending ? m.Idle() : Tick(m,seen,allowXbox);
                } catch (Exception e) when (e is Win32Exception or IOException or InvalidOperationException or InvalidDataException) {
                    message=e.Message;
                }
                if (message!=last) Console.WriteLine(message);
                last=message;
            } while (!stop.Wait(2000));
        } finally {
            Console.CancelKeyPress-=cancel;
            if (m.Pending) Console.WriteLine(Tick(m,null,false));
            if (m.Pending) Console.WriteLine("本次仍在 Xbox 模式，自动恢复未完成。可用手柄选回原档。");
        }
    }
}
