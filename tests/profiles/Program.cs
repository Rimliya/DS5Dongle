// SPDX-License-Identifier: MIT
using System.Diagnostics;
using System.Text.Json;
using DS5Profiles;

sealed class Host : ITransport,IDisposable
{
    readonly Process child;
    public Host(int stage)
    {
        string path=Path.GetFullPath($"build/m4-work/stage{stage}-host.exe");
        child=Process.Start(new ProcessStartInfo(path,"--bridge") {
            CreateNoWindow=true,UseShellExecute=false,RedirectStandardInput=true,RedirectStandardOutput=true
        })!;
        if (Line()!="P4READY") throw new IOException("TinyUSB fixture failed");
    }
    string Line()=>child.StandardOutput.ReadLineAsync().WaitAsync(TimeSpan.FromSeconds(5)).GetAwaiter().GetResult()
        ?? throw new IOException("host stopped");
    void Call(string request)
    {
        child.StandardInput.WriteLine(request);
        if (Line()!="OK") throw new IOException("pipe error");
    }
    public void Send(byte[] data)=>Call("S"+Convert.ToHexString(data));
    public void Reset()=>Call("B");
    public byte[] XboxStatus()
    {
        child.StandardInput.WriteLine("X");
        return Convert.FromHexString(Line());
    }
    public void ReturnNative()=>Call("N");
    public string[] Flash()
    {
        string[] pages=new string[2];
        for (int side=0;side<2;side++) {
            child.StandardInput.WriteLine($"D{side}");
            pages[side]=Line();
            if (pages[side].Length!=512) throw new IOException("invalid flash page");
        }
        return pages;
    }
    public void Load(string[] pages)
    {
        for (int side=0;side<2;side++) Call($"L{side}"+pages[side]);
        Reset();
    }
    public byte[] Read()
    {
        child.StandardInput.WriteLine("G");
        return Convert.FromHexString(Line());
    }
    public void Dispose()
    {
        if (!child.HasExited) child.StandardInput.WriteLine("Q");
        if (!child.WaitForExit(5000) || child.ExitCode!=0) throw new IOException("host exit failed");
        child.Dispose();
    }
}

static class Checks
{
    static void Want(bool condition)
    {
        if (!condition) throw new InvalidOperationException("expected assertion to hold");
    }
    static void Throws<T>(Action fn) where T:Exception
    {
        try { fn(); } catch (T) {return;}
        throw new InvalidOperationException("expected "+typeof(T).Name);
    }

    static void TestFormat()
    {
        var d=Tuning.Default(1);
        Want(Tuning.Fields.Length==60);
        foreach (var field in Tuning.Fields) {
            foreach (int edge in new[]{field.Min,field.Max}) {
                byte[] clone=[..d];
                field.Put(clone,edge);
                Want(field.Get(clone)==edge);
                field.Set(clone,field.Display(clone));
                Want(field.Get(clone)==edge);
            }
            Throws<InvalidDataException>(()=>field.Put(d,field.Min-1));
            Throws<InvalidDataException>(()=>field.Put(d,field.Max+1));
        }
        Throws<InvalidDataException>(()=>Tuning.Edit(d,["r.hz=0"]));
        Throws<InvalidDataException>(()=>Tuning.Edit(d,["l.start=6"]));
        Throws<InvalidDataException>(()=>Tuning.Edit(d,["l.x=110","L.X=120"]));
        Throws<InvalidDataException>(()=>Tuning.Edit(d,["map.a=script"]));
        Throws<InvalidDataException>(()=>Tuning.Edit(d,["r.source=100"]));
        var full=Tuning.Edit(d,["gyro.gate=touch","map.lfn=rb","r.gain=0","map.ls=off","l.effect=hair"]);
        Want(Tuning.Describe(full).Contains("30% 后满行程"));
        Want(Tuning.Describe(Tuning.Edit(d,["r.effect=recoil"])).Contains("━━━━━━━━━━"));
        var preset=Tuning.Export(full,"配置");
        Want(Tuning.Import(preset).SequenceEqual(full));
        Throws<InvalidDataException>(()=>Tuning.Import(preset with {Format="bad"}));
        var folder=Path.Combine("build","m4-work","checks-"+Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(folder);
        string path=Path.Combine(folder,"file.json");
        Files.Write(path,preset);
        Throws<IOException>(()=>Files.Write(path,preset));
        Want(Tuning.Import(Files.Read<Preset>(path)).SequenceEqual(full));
        foreach(string text in new[]{"{\"Format\":1}","{\"Name\":\"a\",\"Name\":\"b\"}","{\"other\":0}","[]"}) {
            File.WriteAllText(path,text);
            Throws<JsonException>(()=>Files.Read<Preset>(path));
        }
        File.WriteAllText(path,new string('a',65537));
        Throws<InvalidDataException>(()=>Files.Read<Preset>(path));
        byte[] old=new byte[63];
        old[1]=128;
        Throws<InvalidDataException>(()=>Reply.Parse(old));
        old[1]=224;
        old[2]=80; old[3]=52; old[4]=4;
        Want(Reply.Parse(old).Db==0);
        old[1]=192;
        Want(Reply.Parse(old).Db==null);
        old[1]=224;old[0]=244;
        Want(Reply.Parse(old).Db==-12);
        byte[][] samples=Enumerable.Range(0,80).Select(i=>new byte[]{(byte)(120+i%2),130,129,128}).ToArray();
        var trimmed=Inspect.Trim(d,samples);
        Want(trimmed[10]==121 && trimmed[11]==130 && trimmed[15]==129 && trimmed[16]==128);
        samples[10][3]=150;
        Throws<InvalidDataException>(()=>Inspect.Trim(d,samples));
        Throws<InvalidDataException>(()=>Inspect.Trim(d,samples[..50]));
        Console.WriteLine("PASS profile format: 60 fields, bounds, conflicts, JSON, no overwrite, legacy rejection, RSSI and trim");
    }

    static void TestGames()
    {
        var a=new Rule("Game-A.exe",3,true);
        var b=new Rule("Game-B.exe",4);
        var list=new Rules(Rules.Version,[a,b]);
        list.Validate();
        var samples=new Debounce();
        Want(!samples.Stable(a) && samples.Stable(a) && !samples.Stable(b));
        Want(!samples.Stable(null) && samples.Stable(null) && !samples.Stable(a));
        Want(list.Match(["Game-b.exe","GAME-a.exe"])==a && list.Match(["Game-B.exe"])==b);
        foreach (string bad in new[]{"*.exe","../x.exe","c:\\x.exe","x.exe -run","GAME-B.exe"})
            Throws<InvalidDataException>(()=>new Rules(Rules.Version,[b,new Rule(bad,2)]).Validate());
        Throws<InvalidDataException>(()=>new Rules(Rules.Version,[a with {Slot=5}]).Validate());
        var m=new Matcher();
        Snapshot state=new(false,4,1,3,100);
        int writes=0,switches=0;
        Snapshot Select(int slot) {Want(!state.Xbox);++writes;return state=state with {Active=slot,Revision=state.Revision+1};}
        string Tick(Rule? r)=>m.Step(r,state,Select,()=>++switches);
        Tick(a);Tick(a);Tick(a);
        Want(writes==1 && state.Active==3 && switches==1);
        state=state with {Xbox=true};
        Tick(b); Tick(null);
        Want(m.Pending && writes==1);
        state=state with {Xbox=false};
        Tick(null);
        Want(!m.Pending && state.Active==1 && writes==2);
        Tick(b); Tick(a); Tick(b); Tick(null);
        Want(state.Active==1 && writes==6);
        state=state with {Active=4};
        Tick(b);Tick(a);Tick(null);
        Want(state.Active==4);
        Tick(a);
        Select(2);
        Tick(a);Tick(null);
        Want(state.Active==2 && !m.Pending);
        Tick(b);
        state=state with {Revision=555};
        Tick(b);Tick(null);
        Want(state.Active==4 && !m.Pending);
        state=state with {Xbox=true};
        Want(Tick(a).Contains("待选") && !m.Pending);
        state=state with {Xbox=false,Active=2,Revision=state.Revision+1};
        Want(Tick(a).Contains("让出") && state.Active==2 && !m.Pending);
        m.Idle();
        state=state with {Xbox=true};
        Tick(a);
        state=state with {Xbox=false};
        Tick(a);
        Want(state.Active==3 && m.Pending);
        Tick(null);
        Want(state.Active==2 && !m.Pending);
        var here=Process.GetCurrentProcess();
        Want(new Rules(Rules.Version,[a with {Process=here.ProcessName+".exe"}]).Running()!=null);
        Console.WriteLine("PASS rules: process enumeration, priority, once, overlap, manual control, replug, deferred GIP restore");
    }

    static void TestFirmware(int stage)
    {
        using var h=new Host(stage);
        Session s=new(h);
        Want(s.State.Stage==stage && s.State.Active==1 && !s.Info.Stored && s.Info.Db==-53);
        var original=s.Backup();
        var m=new Matcher();
        var game=new Rule("Test.exe",3,true);
        byte[]? descriptor=null;
        m.Step(game,s.State,n=>{s.Select(n);return s.State;},()=>descriptor=h.XboxStatus());
        Want(descriptor is {Length:86});
        var diag=Xbox.Decode(descriptor!);
        var xbox=Snapshot.FromDiagnostic(diag,true);
        Want(xbox.Xbox && xbox.Active==3 && xbox.Stage==stage && xbox.Revision==s.State.Revision);
        Want(diag[18]==203 && diag[19]==1);
        Throws<InvalidDataException>(()=>Xbox.Decode(descriptor![..85]));
        descriptor![2]=(byte)'G';
        Throws<InvalidDataException>(()=>Xbox.Decode(descriptor));
        Want(m.Step(null,xbox,_=>throw new Exception("write in Xbox"),null).Contains("待选"));
        h.ReturnNative();
        s=new Session(h);
        m.Step(null,s.State,n=>{s.Select(n);return s.State;},null);
        Want(!m.Pending && s.State.Active==1 && !s.Info.Stored);
        Console.WriteLine($"PASS game ↔ TinyUSB level {stage}: select, Xbox START, P4 descriptor, no GIP writes, return, restore");
        for (int i=1;i<=4;++i) Want(s.Get(i).SequenceEqual(Tuning.Default(i)));
        var other=new Session(h);
        s.Select(2);
        Throws<IOException>(()=>other.Select(3));
        var p=Tuning.Edit(s.Get(1),["l.source=auto","r.source=light","r.press=0","l.hz=80","l.direct=90"]);
        s.Edit(1,p,true);s.Save(1);
        s.Edit(1,Tuning.Default(1));
        s.Revert(1);
        Want(s.Get(1).SequenceEqual(p));
        if (stage<4) Throws<InvalidDataException>(()=>s.Edit(2,Tuning.Edit(s.Get(2),["r.effect=weapon"])));
        if (stage<3) Throws<InvalidDataException>(()=>s.Edit(2,Tuning.Edit(s.Get(2),["gyro.gate=l2"])));
        if (stage>=3) {
            s.Edit(3,Tuning.Edit(s.Get(3),["gyro.gate=l2","r.inner=5","map.lp=a","map.rp=x","l.curve=fine"]),true);
            s.Options(3,3,true);
        }
        if (stage==4) {
            var r=Tuning.Edit(s.Get(4),["l.start=7","l.end=8","l.effect=hair","r.effect=recoil","r.force=1","r.opposite=35"]);
            s.Edit(4,r,true);
            var random=new Random(252);
            for(int test=0;test<64;++test) {
                var buf=Tuning.Default(2);
                foreach (var f in Tuning.Fields) f.Put(buf,random.Next(f.Min,f.Max+1));
                buf[29]=(byte)random.Next(buf[28]+1,9);
                buf[34]=(byte)random.Next(buf[33]+1,9);
                s.Edit(2,buf);
                Want(s.Get(2).SequenceEqual(buf));
            }
        }
        var checkpoint=s.Backup();
        s.Restore(original);
        Want(s.State.Active==1 && s.Get(1).SequenceEqual(Tuning.Default(1)));
        s.Restore(checkpoint);
        Want(s.State.Active==2 && s.Get(1).SequenceEqual(p));
        var stats=s.Diagnostics();
        Want(s.Observe().Data[10]!=stats.Data[10]);
        h.Reset();
        s=new Session(h);
        Want(s.State.Active==(stage>=3?3:1) && s.Info.Stored && s.Get(1).SequenceEqual(p));
        Want(s.Get(2).SequenceEqual(Tuning.Default(2)));
        if (stage>=3) Want(s.State.Flags==3 && s.Get(3)[20]==1);
        if (stage==4) Want(s.Get(4)[32]==3);
        Console.WriteLine($"PASS C# ↔ TinyUSB level {stage}: schema, stale guard, settings, RAM, save/revert, diagnostics, backup, restart");
    }
    static void Rollback()
    {
        string[] flash;
        var expected=Tuning.Edit(Tuning.Default(3),["l.source=auto","r.effect=weapon","map.mute=rb","gyro.gate=touch"]);
        using (var m4=new Host(4)) {
            var s=new Session(m4);
            s.Edit(3,expected,true);
            s.Options(3,3,true);
            flash=m4.Flash();
        }
        foreach (int stage in new[]{2,3,4}) {
            using var h=new Host(stage);
            h.Load(flash);
            var s=new Session(h);
            Want(s.Get(3).SequenceEqual(expected) && s.State.Active==3 && s.Info.Stored);
            Want(s.Info.SavedFlags==3 && s.State.Flags==(stage==2 ? 0 : 3));
            if (stage<4) {
                var next=Tuning.Edit(expected,stage==2 ? ["l.gain=26"] : ["gyro.mix=75"]);
                s.Edit(3,next,true);
                expected=next;
                flash=h.Flash();
            }
        }
        Console.WriteLine("PASS M4 → R4 → M3 → M4: persistent pages, boot, flags, per-stage edits and preservation of unsupported fields");
    }
    public static void Main()
    {
        byte[] trace=new byte[20];
        for (int state=0;state<256;state++) {
            trace[18]=(byte)state;
            string raw="G2"+Convert.ToHexString(trace);
            Want(DS5Dongle.DeviceState.XboxConnected(raw)==((state&1)!=0));
            Want(!DS5Dongle.DeviceState.ValidTrace(raw, "P4"));
            Want(!DS5Dongle.DeviceState.ValidTrace(raw[..^1], "G2"));
            Want(!DS5Dongle.DeviceState.ValidTrace(raw[..^1]+"g", "G2"));
        }
        Console.WriteLine("PASS G2 state byte and trace validation");
        TestFormat();
        TestGames();
        foreach(var stage in new[]{2,3,4}) TestFirmware(stage);
        Rollback();
    }
}
