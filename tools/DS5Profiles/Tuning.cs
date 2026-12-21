// SPDX-License-Identifier: MIT
using System.Globalization;
using System.Text;
using System.Text.Encodings.Web;
using System.Text.Json;
using System.Text.Json.Serialization;
using System.Text.Unicode;

namespace DS5Profiles;

internal sealed record Field(string Name,int Offset,int Min,int Max,int Default,string[]? Choices=null,int Shift=-1)
{
    public int Get(byte[] bytes) => Shift<0 ? bytes[Offset] : (bytes[Offset]>>Shift)&15;
    public string Display(byte[] bytes) => Choices is null ? Get(bytes).ToString(CultureInfo.InvariantCulture) : Choices[Get(bytes)];
    public string Range => Choices is null ? $"{Min}..{Max}" : string.Join('|',Choices);
    public void Put(byte[] bytes,int value)
    {
        if (value<Min || value>Max) throw new InvalidDataException($"{Name} 需要 {Range}");
        bytes[Offset]=Shift<0 ? (byte)value : (byte)((bytes[Offset]&~(15<<Shift))|(value<<Shift));
    }
    public void Set(byte[] bytes,string text)
    {
        int value;
        if (Choices!=null) value=Array.FindIndex(Choices,c=>c.Equals(text,StringComparison.OrdinalIgnoreCase));
        else if (!int.TryParse(text,NumberStyles.None,CultureInfo.InvariantCulture,out value)) value=-1;
        Put(bytes,value);
    }
}

internal sealed record Preset(string Format,string Name,Dictionary<string,string> Values);
internal sealed record Backup(string Format,int Active,int Boot,bool Shortcuts,bool Colors,Preset[] Slots);

internal static class Tuning
{
    public const string Format="DS5-Pico2W-Profile/1", BankFormat="DS5-Pico2W-Bank/1";
    static readonly string[] Destinations=["options","create","a","b","x","y","up","down","left","right","lb","rb","ls","rs","off","keep"];
    static readonly string[] Sources=[..Destinations.Take(14),"pad","mute","lfn","rfn","lp","rp"];
    static readonly byte[][] Colors=[[0,192,36],[0,96,230],[255,126,0],[170,42,220]];
    public static readonly Field[] Fields=Schema().ToArray();
    static readonly Dictionary<string,Field> ByName=Fields.ToDictionary(f=>f.Name,StringComparer.OrdinalIgnoreCase);

    static IEnumerable<Field> Schema()
    {
        for (int i=0;i<2;++i) {
            string key=i==0 ? "l." : "r.";
            int v=i*5,s=10+i*5,e=27+i*5;
            yield return new(key+"source",v,0,4,0,["off","auto","heavy","light","max"]);
            yield return new(key+"gain",v+1,0,100,35);
            yield return new(key+"hz",v+2,1,80,30);
            yield return new(key+"press",v+3,0,100,20);
            yield return new(key+"direct",v+4,0,100,100);
            yield return new(key+"x",s,96,160,128);
            yield return new(key+"y",s+1,96,160,128);
            yield return new(key+"inner",s+2,0,45,0);
            yield return new(key+"outer",s+3,0,30,0);
            yield return new(key+"curve",s+4,0,2,0,["linear","fine","fast"]);
            yield return new(key+"effect",e,0,4,0,["off","resistance","weapon","recoil","hair"]);
            yield return new(key+"start",e+1,2,7,3);
            yield return new(key+"end",e+2,3,8,6);
            yield return new(key+"force",e+3,1,8,3);
            yield return new(key+"opposite",e+4,0,100,0);
        }
        yield return new("gyro.gate",20,0,3,0,["off","l2","touch","always"]);
        yield return new("gyro.x",21,0,200,50);
        yield return new("gyro.y",22,0,200,50);
        yield return new("gyro.noise",23,0,100,20);
        yield return new("gyro.filter",24,0,95,40);
        yield return new("gyro.mix",25,0,100,100);
        yield return new("gyro.invert",26,0,3,0,["none","x","y","both"]);
        for (int i=0;i<Sources.Length;++i)
            yield return new("map."+Sources[i],37+i/2,0,15,15,Destinations,4*(i%2));
        yield return new("red",47,0,255,0);
        yield return new("green",48,0,255,192);
        yield return new("blue",49,0,255,36);
    }
    public static int Slot(int number) => number is >=1 and <=4 ? number-1 : throw new InvalidDataException("档位应为 1 到 4");
    public static byte[] Default(int number)
    {
        byte[] bytes=new byte[50];
        foreach (var field in Fields) field.Put(bytes,field.Default);
        Colors[Slot(number)].CopyTo(bytes,47);
        return bytes;
    }
    public static void Validate(byte[] bytes)
    {
        if (bytes.Length!=50) throw new InvalidDataException("增强档长度应为 50 字节");
        foreach (var f in Fields) {
            int val=f.Get(bytes);
            if (val<f.Min || val>f.Max) throw new InvalidDataException($"{f.Name} 需要 {f.Range}");
        }
        if (bytes[28]>=bytes[29] || bytes[33]>=bytes[34]) throw new InvalidDataException("突破结束位置必须大于起点");
    }
    public static byte[] Edit(byte[] source,IEnumerable<string> edits)
    {
        Validate(source);
        byte[] result=[..source];
        HashSet<string> seen=new(StringComparer.OrdinalIgnoreCase);
        foreach (var edit in edits) {
            string[] pair=edit.Split('=',2);
            if (pair.Length!=2 || !ByName.TryGetValue(pair[0],out var field) || !seen.Add(pair[0]))
                throw new InvalidDataException($"无效或重复的字段 {pair[0]}");
            field.Set(result,pair[1]);
        }
        Validate(result);
        return result;
    }
    public static Preset Export(byte[] bytes,string name)
    {
        Validate(bytes);
        if (string.IsNullOrWhiteSpace(name) || name.Length>80 || name.Any(char.IsControl))
            throw new InvalidDataException("需要 1 至 80 字符的配置名");
        return new(Format,name,Fields.ToDictionary(f=>f.Name,f=>f.Display(bytes)));
    }
    public static byte[] Import(Preset preset)
    {
        if (preset is null || preset.Format!=Format || preset.Values==null || preset.Values.Count!=Fields.Length ||
            Fields.Any(f=>!preset.Values.ContainsKey(f.Name)) || preset.Values.Any(x=>x.Value==null))
            throw new InvalidDataException("必须使用完整的增强档 JSON，不能混用 v5 全局配置");
        byte[] bytes=Edit(Default(1),preset.Values.Select(kv=>kv.Key+"="+kv.Value));
        _=Export(bytes,preset.Name);
        return bytes;
    }
    public static byte[][] Import(Backup b)
    {
        if (b.Format!=BankFormat || b.Slots is not {Length:4}) throw new InvalidDataException("需要完整的四档备份");
        Slot(b.Active);
        Slot(b.Boot);
        return b.Slots.Select(Import).ToArray();
    }
    public static string Describe(byte[] b)
    {
        Validate(b);
        string Value(string key)=>ByName[key].Display(b);
        var s=new StringBuilder();
        foreach (var side in new[]{"l.","r."}) {
            string V(string key)=>Value(side+key);
            string label=side=="l." ? "L" : "R";
            s.AppendLine($"{label} 摇杆   中心 {V("x")},{V("y")}  内圈 {V("inner")}%  外圈 {V("outer")}%  {V("curve")}");
            s.AppendLine($"{label}2 震动  直通 {V("direct")}%  {V("hz")} Hz  补偿 {V("source")} × {V("gain")}%  按下 {V("press")}%");
            var bar=Enumerable.Repeat('·',10).ToArray();
            int start=int.Parse(V("start")),end=int.Parse(V("end"));
            var effect=V("effect");
            int first=effect=="recoil" ? 0 : start;
            if (effect!="off") Array.Fill(bar,'━',first,(effect=="weapon" ? end : 10)-first);
            string detail=effect switch {
                "resistance"=>$"从第 {start} 区起阻力",
                "weapon"=>$"第 {start}–{end} 区突破",
                "hair"=>$"约 {start*10}% 后满行程",
                "recoil"=>"主震动上升沿触发，最长 60 ms",
                _=>""
            };
            if (effect!="off") detail+=$"  力度 {V("force")}/8  对侧 {V("opposite")}%";
            s.AppendLine($"{label}2 效果  [{new string(bar)}] {effect}  {detail}".TrimEnd());
            if (V("effect")!="off" && V("source")!="off") s.AppendLine("         此侧自定义效果优先，停用模拟补偿");
        }
        s.AppendLine($"体感     {Value("gyro.gate")}  X/Y {b[21]}/{b[22]}  降噪 {b[23]}  滤波 {b[24]}  混合 {b[25]}%  反向 {Value("gyro.invert")}");
        var changes=Fields.Where(f=>f.Shift>=0 && f.Get(b)!=15).Select(f=>f.Name[4..]+"→"+f.Display(b));
        s.AppendLine("映射     "+string.Join("  ",changes.DefaultIfEmpty("默认")));
        return s.Append($"档位灯   #{Convert.ToHexString(b,47,3)}").ToString();
    }
}

internal static class Files
{
    static readonly JsonSerializerOptions Options=new() {
        AllowDuplicateProperties=false, UnmappedMemberHandling=JsonUnmappedMemberHandling.Disallow,
        RespectRequiredConstructorParameters=true, RespectNullableAnnotations=true,
        Encoder=JavaScriptEncoder.Create(UnicodeRanges.BasicLatin,UnicodeRanges.CjkUnifiedIdeographs),
        WriteIndented=true, MaxDepth=8
    };
    public static T Read<T>(string name) where T:class
    {
        using var input=new FileStream(name,FileMode.Open,FileAccess.Read,FileShare.Read);
        if (input.Length is <=0 or >65536) throw new InvalidDataException("JSON 大小应在 1 到 65536 字节之间");
        return JsonSerializer.Deserialize<T>(input,Options) ?? throw new InvalidDataException("JSON 不能为空");
    }
    public static void Write<T>(string name,T content)
    {
        using var output=new FileStream(name,FileMode.CreateNew,FileAccess.Write,FileShare.None);
        JsonSerializer.Serialize(output,content,Options);
        output.Flush(true);
    }
}
