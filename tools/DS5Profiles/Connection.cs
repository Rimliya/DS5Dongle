// SPDX-License-Identifier: MIT
using System.Buffers.Binary;
using System.ComponentModel;
using System.Runtime.InteropServices;
using System.Text;
using DS5Dongle;
using Microsoft.Win32.SafeHandles;

namespace DS5Profiles;

internal interface ITransport
{
    byte[] Read();
    void Send(byte[] body);
}

// One shared handle throughout each checked transaction. The GUI has its
// own allowlist. Nothing in this executable accepts arbitrary HID reports.
internal sealed class Native : ITransport, IDisposable
{
    [DllImport("hid.dll",SetLastError=true)]
    [return: MarshalAs(UnmanagedType.U1)]
    static extern bool HidD_SetFeature(SafeFileHandle h,byte[] data,int length);

    readonly SafeFileHandle handle;
    public Native(Endpoint endpoint,bool write)
    {
        if (endpoint.Mode!="native") throw new IOException("请用 Create + Options 切回原生模式");
        handle=DeviceIo.Open(endpoint.Path,write ? 0xc0000000u : 0x80000000u);
        try {
            if (DeviceIo.Identify(handle)!=endpoint.Version || !endpoint.Version.Contains("gip-m2",StringComparison.OrdinalIgnoreCase))
                throw new IOException("需要双模式固件");
            CheckLink();
            _=Reply.Parse(Read());
        } catch { handle.Dispose(); throw; }
    }
    void CheckLink()
    {
        var status=DeviceIo.Get(handle,0xf6);
        if (!status.AsSpan(1,5).SequenceEqual("GIP2\u0001"u8) || status[6]!=1 || status[7]!=0)
            throw new IOException("蓝牙未连接或设备正在切换模式");
    }
    public byte[] Read()=>DeviceIo.Get(handle,0xf9)[1..];
    public void Send(byte[] body)
    {
        if (body.Length!=63 || !body.AsSpan(0,3).SequenceEqual("P4\u0001"u8) || body[3]>6)
            throw new InvalidOperationException("仅支持增强档命令");
        CheckLink();
        if (!HidD_SetFeature(handle,[0xf6,..body],64)) throw new Win32Exception();
    }
    public void EnterXbox(Snapshot expected)
    {
        CheckLink();
        if (Reply.Parse(Read()).State!=expected)
            throw new IOException("当前档位发生变化，已取消 USB 模式切换");
        byte[] request=new byte[64];
        request[0]=0xf6;
        "GIP2\u0001"u8.CopyTo(request.AsSpan(1));
        if (!HidD_SetFeature(handle,request,64)) throw new Win32Exception();
    }
    public void Dispose()=>handle.Dispose();
}

internal sealed record Snapshot(bool Xbox,int Stage,int Active,int Flags,uint Revision)
{
    public string Label=>Stage switch { 2=>"M2 R4", 3=>"M3", 4=>"M4", _=>"未知" };
    public static Snapshot FromDiagnostic(byte[] b,bool xbox)
    {
        if (b.Length<20 || b[0] is <2 or >4 || b[1]>=4 || b[2]>=4)
            throw new InvalidDataException("增强档诊断版本不受支持");
        return new(xbox,b[0],b[1]+1,b[3]&3,BinaryPrimitives.ReadUInt32LittleEndian(b.AsSpan(12)));
    }
}

internal static class Xbox
{
    [DllImport("kernel32.dll", SetLastError=true)]
    static extern bool DeviceIoControl(SafeFileHandle handle, uint ioctl, byte[] query, int len,
        [Out] byte[] output, int capacity, out int used, nint ov);

    public static byte[] Read(Endpoint endpoint)
    {
        if (endpoint.Mode!="xbox" || endpoint.Port is <1 or >255 ||
            DeviceIo.ReadString(endpoint.Hub,endpoint.Port,2)!="Pico 2 W GIP M2")
            throw new IOException("未识别到 Pico 2 W GIP");
        var trace=DeviceIo.ReadString(endpoint.Hub,endpoint.Port,0xf0);
        if (!DeviceState.XboxConnected(trace)) throw new IOException("蓝牙未连接");
        using var hub=DeviceIo.Open(endpoint.Hub,0);
        byte[] query=[(byte)endpoint.Port,0,0,0,0x80,6,0xf2,3,9,4,255,0];
        byte[] reply=new byte[267];
        if (!DeviceIoControl(hub,0x220410,query,query.Length,reply,reply.Length,out int used,0))
            throw new IOException("无法读取档位诊断，请确认固件为 R4 或更新版",new Win32Exception());
        if (used<12 || used>reply.Length) throw new InvalidDataException("集线器诊断长度异常");
        return Decode(reply.AsSpan(12,used-12));
    }
    internal static byte[] Decode(ReadOnlySpan<byte> descriptor)
    {
        if (descriptor.Length<86 || descriptor[0]!=86 || descriptor[1]!=3)
            throw new InvalidDataException("档位诊断长度异常");
        var raw=Encoding.Unicode.GetString(descriptor.Slice(2,84));
        if (!DeviceState.ValidTrace(raw,"P4")) throw new InvalidDataException("旧版或无效的档位诊断");
        return Convert.FromHexString(raw.AsSpan(2));
    }
}

internal sealed record Reply(Snapshot State,int Page,int Result,int Boot,int SavedBoot,int SavedFlags,bool Stored,
                             int? Db,byte[] Data)
{
    public static Reply Parse(byte[] b)
    {
        if (b.Length!=63 || (b[1]&0xc0)!=0xc0 || b[2]!='P' || b[3]!='4' || b[4] is <2 or >4 ||
            b[5] is >11 or (>=5 and <8) || b[6]>4 || b[11]>=64 || b[12]>=32)
            throw new InvalidDataException("需要支持增强档的 M2 R4、M3 或 M4 固件");
        var state=new Snapshot(false,b[4],(b[11]&3)+1,b[12]&3,BinaryPrimitives.ReadUInt32LittleEndian(b.AsSpan(7)));
        return new(state,b[5],b[6],((b[11]>>2)&3)+1,((b[11]>>4)&3)+1,(b[12]>>2)&3,(b[12]&16)!=0,
            (b[1]&32)!=0 ? (sbyte)b[0] : null,b[13..]);
    }
}

internal sealed class Session
{
    readonly ITransport wire;
    public Reply Info {get;private set;}
    public Snapshot State=>Info.State;
    public Session(ITransport wire)
    {
        this.wire=wire;
        Info=Reply.Parse(wire.Read());
    }

    // F9 page selection is shared with other clients. Verify the returned
    // selector, result and revision, including on reads and idempotent saves.
    Reply Request(int op,int index,byte[]? payload=null,int flags=0)
    {
        byte[] cmd=new byte[63];
        cmd[0]=(byte)'P';
        cmd[1]=(byte)'4';
        cmd[2]=1;
        cmd[3]=(byte)op;
        cmd[4]=(byte)index;
        var old=State;
        if (op!=0) BinaryPrimitives.WriteUInt32LittleEndian(cmd.AsSpan(5),old.Revision);
        if (op is 3 or 5) "SAVE"u8.CopyTo(cmd.AsSpan(9));
        if (payload!=null) payload.CopyTo(cmd,13);
        else cmd[13]=(byte)flags;
        wire.Send(cmd);
        var result=Reply.Parse(wire.Read());
        if (result.Result!=0) throw new IOException(result.Result switch {
            2=>"档位已被其他操作更改，请重新读取",
            3=>"闪存校验未通过，临时设置可能仍有效，请重新核对",
            4=>"设备正在切换或蓝牙已断开",
            _=>"固件拒绝该设置，请核对版本和参数"
        });
        var diff=unchecked(result.State.Revision-old.Revision);
        bool revisionOk=op switch {
            0=>diff==0,
            2=>diff==(old.Active==index+1 ? 0u : 1u),
            3 or 5=>diff<=1,
            _=>diff==1
        };
        if (result.Page!=index || result.State.Stage!=old.Stage || !revisionOk ||
            result.State.Active!=(op==2 ? index+1 : old.Active))
            throw new IOException("读回冲突或设备已更换，请重新读取");
        Info=result;
        return result;
    }
    public byte[] Get(int number,bool saved=false)
    {
        var data=Request(0,Tuning.Slot(number)+(saved ? 8 : 0)).Data;
        Tuning.Validate(data);
        return data;
    }
    public Reply Diagnostics()
    {
        var reply=Request(0,4);
        if (Snapshot.FromDiagnostic(reply.Data,false)!=reply.State) throw new IOException("诊断会话不一致");
        return reply;
    }
    public Reply Observe()
    {
        var r=Reply.Parse(wire.Read());
        if (r.Page!=4 || r.Result!=0 || r.State!=State || Snapshot.FromDiagnostic(r.Data,false)!=State)
            throw new IOException("档位或诊断页已切换，采样中止");
        return r;
    }
    public void Select(int number) => Request(2,Tuning.Slot(number));
    public void CheckEdit(byte[] old,byte[] next)
    {
        Tuning.Validate(next);
        if (State.Stage<3 && !old.AsSpan(10,37).SequenceEqual(next.AsSpan(10,37)))
            throw new InvalidDataException("R4 只支持震动参数，其他输入功能需要 M3 或 M4");
        if (State.Stage==3 && !old.AsSpan(27,10).SequenceEqual(next.AsSpan(27,10)))
            throw new InvalidDataException("自适应扳机需要 M4");
    }
    public void Edit(int number,byte[] next,bool save=false)
    {
        var old=Get(number);
        CheckEdit(old,next);
        if (!old.SequenceEqual(next) && !Request(1,Tuning.Slot(number),next).Data.SequenceEqual(next))
            throw new IOException("临时应用读回不一致");
        if (save) Save(number);
    }
    public void Save(int number)
    {
        var expected=Get(number);
        var reply=Request(3,Tuning.Slot(number));
        if (!reply.Stored || !Get(number,true).SequenceEqual(expected)) throw new IOException("保存读回不一致");
    }
    public void Revert(int number)
    {
        var expected=Get(number,true);
        if (!Request(6,Tuning.Slot(number)).Data.SequenceEqual(expected)) throw new IOException("恢复读回不一致");
    }
    public void Options(int boot,int flags,bool save)
    {
        int slot=Tuning.Slot(boot);
        if (flags is <0 or >3 || (State.Stage<3 && flags!=0)) throw new InvalidDataException("档位快捷键与灯色需要 M3");
        if (Info.Boot!=boot || State.Flags!=flags) {
            var temp=Request(4,slot,flags:flags);
            if (temp.Boot!=boot || State.Flags!=flags) throw new IOException("档位选项读回不一致");
        }
        if (save) {
            var result=Request(5,slot);
            if (!result.Stored || result.SavedBoot!=boot || result.SavedFlags!=flags)
                throw new IOException("档位选项保存未验证");
        }
    }
    public Backup Backup()
    {
        var slots=Enumerable.Range(1,4).Select(i=>Tuning.Export(Get(i),"Slot "+i)).ToArray();
        return new(Tuning.BankFormat,State.Active,Info.Boot,(State.Flags&1)!=0,(State.Flags&2)!=0,slots);
    }
    public void Restore(Backup b)
    {
        var slots=Tuning.Import(b);
        int flags=(b.Shortcuts?1:0)|(b.Colors?2:0);
        if (State.Stage<3 && flags!=0) throw new InvalidDataException("此备份需要 M3 或更新固件");
        for (int i=0;i<4;++i) CheckEdit(Get(i+1),slots[i]);
        for (int i=0;i<4;++i) Edit(i+1,slots[i]);
        Options(b.Boot,flags,false);
        Select(b.Active);
    }
}
