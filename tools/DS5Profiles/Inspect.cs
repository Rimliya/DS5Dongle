// SPDX-License-Identifier: MIT
using System.Buffers.Binary;
using DS5Dongle;

namespace DS5Profiles;

internal static class Inspect
{
    static ushort U16(byte[] b,int i) => BinaryPrimitives.ReadUInt16LittleEndian(b.AsSpan(i));
    public static string Axes(byte[] data,int offset) =>
        $"L({data[offset],3},{data[offset+1],3}) R({data[offset+2],3},{data[offset+3],3}) LT/RT {data[offset+4],3}/{data[offset+5],3}";
    public static void Status(Endpoint ep)
    {
        byte[] d;
        byte[]? motor=null;
        if (ep.Mode=="xbox") {
            d=Xbox.Read(ep);
            if ((d[19]&1)==0) {
                Thread.Sleep(130);
                d=Xbox.Read(ep);
            }
            string r=DeviceIo.ReadString(ep.Hub,ep.Port,0xf1);
            if (DeviceState.ValidTrace(r,"R1")) motor=Convert.FromHexString(r.AsSpan(2));
        } else {
            using var n=new Native(ep,true);
            var s=new Session(n);
            var report=s.Diagnostics();
            if (report.Db==null) {
                Thread.Sleep(130);
                report=s.Observe();
            }
            d=report.Data;
            Console.WriteLine($"输入   {Axes(d,20)}");
            Console.WriteLine($"输出   {Axes(d,26)}  （原生映射前）");
            Console.WriteLine($"启动   临时 {report.Boot}  已保存 {report.SavedBoot}  {(report.Stored ? "有闪存记录" : "默认值")}");
            var raw=ep.Read(0xf6);
            if (raw[35]=='R' && raw[36]=='1') motor=raw[37..57];
        }
        var snap=Snapshot.FromDiagnostic(d,ep.Mode=="xbox");
        int? signal=(d[19]&1)!=0 ? (sbyte)d[18] : null;
        Console.WriteLine($"蓝牙   {(signal switch { null=>"等待读数",0=>"正常范围内 · 0 dB",var db=>$"{db:+#;-#;0} dB" })}");
        static string On(bool value)=>value ? "开" : "关";
        Console.WriteLine($"{snap.Label} · {(snap.Xbox ? "Xbox（只读）" : "原生")} · 档位 {snap.Active}  快捷键 {On((snap.Flags&1)!=0)}  档位灯 {On((snap.Flags&2)!=0)}");
        Console.WriteLine($"体感   暂停 {On((d[3]&4)!=0)}  激活 {On((d[3]&8)!=0)}  已估偏 {On((d[3]&16)!=0)}");
        Console.WriteLine($"蓝牙帧 最近 {U16(d,4)} µs  最大 {U16(d,6)} µs  ≥8 ms {U16(d,8)} 次  总数低 16 位 {U16(d,10)}");
        if (motor!=null) {
            Console.WriteLine($"震动   命令 {U16(motor,0)}  入队 {U16(motor,2)}  错误 {motor[4]}");
            Console.WriteLine($"上一次非零命令 LT/RT/L/R {string.Join('/',motor[9..13])}  掩码 0x{motor[8]:X2}");
            Console.WriteLine($"最近入队 LT/RT/L/R      {string.Join('/',motor[16..20])}");
        }
        static string Sides(int mask)=> (mask&3) switch { 1=>"左",2=>"右",3=>"双侧",_=>"无" };
        string[] effects=["关","阻力","突破","后坐","短行程"];
        string Fx(int code)=>code<5 ? effects[code] : "未知";
        Console.WriteLine($"扳机   游戏接管 {Sides(d[16])}  最近补偿 {Sides(d[17])}  当前补偿 {Sides(d[17]>>2)}  效果 {Fx((d[16]>>2)&7)}/{Fx(d[16]>>5)}");
    }

    public static byte[] Trim(byte[] slot,IReadOnlyList<byte[]> samples)
    {
        if (samples.Count<60) throw new InvalidDataException("有效样本不足，请检查手柄连接");
        var result=(byte[])slot.Clone();
        for (int i=0;i<4;++i) {
            var axis=samples.Select(p=>p[i]).Order().ToArray();
            byte median=axis[axis.Length/2];
            if (median is <96 or >160 || axis[^1]-axis[0]>12)
                throw new InvalidDataException("中心偏差过大或采样时摇杆在移动，已取消校准");
            result[10+i/2*5+i%2]=median;
        }
        Tuning.Validate(result);
        return result;
    }
    public static byte[] Measure(Session s,int slot,bool trim)
    {
        var old=s.Get(slot);
        if (s.State.Stage<3) throw new InvalidDataException("摇杆校准需要 M3 或更新固件");
        if (trim) {
            Console.WriteLine("请松开左右摇杆，静置 1 秒后开始采样。");
            Thread.Sleep(1000);
        } else Console.WriteLine("约 10 秒，可移动摇杆与扳机。下方为实际生效档的输入与修正值。");
        List<byte[]> samples=[];
        var first=s.Diagnostics();
        int frame=U16(first.Data,10);
        for (int i=0;i<(trim?100:200);++i) {
            Thread.Sleep(trim ? 12 : 50);
            var d=s.Observe().Data;
            if (frame==U16(d,10)) continue;
            frame=U16(d,10);
            samples.Add(d[20..24]);
            if (!trim) Console.Write($"\r{Axes(d,20)} → {Axes(d,26)}    ");
        }
        Console.WriteLine($"\n有效样本 {samples.Count}");
        if (!trim && samples.Count==0) throw new IOException("没有收到新的手柄输入");
        if (samples.Count>0) {
            for (int i=0;i<4;++i)
                Console.Write($"  {new[]{"LX","LY","RX","RY"}[i]} {samples.Min(x=>x[i])}..{samples.Max(x=>x[i])}");
            Console.WriteLine();
        }
        return trim ? Trim(old,samples) : old;
    }
}
