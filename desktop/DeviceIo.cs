// SPDX-License-Identifier: MIT
using System.ComponentModel;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.RegularExpressions;
using Microsoft.Win32.SafeHandles;

namespace DS5Dongle;

// Windows inbox HID and hub interfaces only. No filter, exclusive access,
// device installation or raw USB driver. A GIP handle can only read strings.
internal static class DeviceIo
{
    public static readonly Guid UsbDevice = new("a5dcbf10-6530-11d2-901f-00c04fb951ed");
    public static readonly Guid HidDevice = new("4d1e55b2-f16f-11cf-88cb-001111000030");
    static readonly Guid UsbHub = new("f18a0e88-c30c-11d0-8815-00a0c906bed8");

    [DllImport("cfgmgr32.dll", CharSet=CharSet.Unicode,ExactSpelling=true)]
    static extern int CM_Get_Device_Interface_List_SizeW(out int count, ref Guid type, string? id, int flags);
    [DllImport("cfgmgr32.dll", CharSet=CharSet.Unicode,ExactSpelling=true)]
    static extern int CM_Get_Device_Interface_ListW(ref Guid type, string? id, [Out] char[] data, int count, int flags);
    [DllImport("cfgmgr32.dll", CharSet=CharSet.Unicode,ExactSpelling=true)]
    static extern int CM_Get_Device_Interface_PropertyW(string path, ref PropertyKey key, out uint type,
        [Out] byte[] buffer, ref uint size, uint flags);
    [DllImport("cfgmgr32.dll", CharSet=CharSet.Unicode,ExactSpelling=true)]
    static extern int CM_Locate_DevNodeW(out uint dev, string id, uint flags);
    [DllImport("cfgmgr32.dll", CharSet=CharSet.Unicode,ExactSpelling=true)]
    static extern int CM_Get_DevNode_Registry_PropertyW(uint dev,uint prop,out uint kind,out uint value,ref uint size,uint flags);
    [DllImport("cfgmgr32.dll")]
    static extern int CM_Get_Parent(out uint parent,uint dev,uint flags);
    [DllImport("cfgmgr32.dll", CharSet=CharSet.Unicode,ExactSpelling=true)]
    static extern int CM_Get_Device_IDW(uint dev, StringBuilder id, int size, uint flags);
    [DllImport("kernel32.dll", CharSet=CharSet.Unicode,ExactSpelling=true,SetLastError=true)]
    static extern SafeFileHandle CreateFileW(string path,uint access,uint share,nint sa,uint mode,uint attr,nint template);
    [DllImport("kernel32.dll", SetLastError=true)]
    static extern bool DeviceIoControl(SafeFileHandle handle, uint ioctl, byte[] query, int len,
        [Out] byte[] output, int capacity, out int used, nint ov);
    [DllImport("hid.dll",SetLastError=true)]
    [return: MarshalAs(UnmanagedType.U1)]
    static extern bool HidD_GetFeature(SafeFileHandle h,[In,Out] byte[] data,int length);
    [DllImport("hid.dll",SetLastError=true)]
    [return: MarshalAs(UnmanagedType.U1)]
    static extern bool HidD_SetFeature(SafeFileHandle h,byte[] data,int length);
    [DllImport("hid.dll")]
    [return: MarshalAs(UnmanagedType.U1)]
    static extern bool HidD_GetPreparsedData(SafeFileHandle h,out nint data);
    [DllImport("hid.dll")]
    [return: MarshalAs(UnmanagedType.U1)]
    static extern bool HidD_FreePreparsedData(nint data);
    [DllImport("hid.dll")]
    static extern int HidP_GetCaps(nint data,[Out] ushort[] caps);
    [DllImport("hid.dll")]
    static extern int HidP_GetValueCaps(int reportType,[Out] ValueCap[] values,ref ushort count,nint data);
    [DllImport("hid.dll")]
    [return: MarshalAs(UnmanagedType.U1)]
    static extern bool HidD_FlushQueue(SafeFileHandle h);

    [StructLayout(LayoutKind.Sequential)]
    struct PropertyKey { public Guid Format; public uint Index; }

    [StructLayout(LayoutKind.Explicit,Size=72)]
    struct ValueCap
    {
        [FieldOffset(2)] public byte Id;
        [FieldOffset(18)] public ushort Size;
        [FieldOffset(20)] public ushort Count;
    }

    public static string[] Interfaces(Guid type, string? id = null)
    {
        for (int attempt = 0; attempt < 2; ++attempt)
        {
            if (CM_Get_Device_Interface_List_SizeW(out var n,ref type,id,0) != 0 || n is < 1 or > 4_194_304)
                throw new IOException("无法读取 USB 接口列表");
            var data = new char[n];
            if (CM_Get_Device_Interface_ListW(ref type,id,data,n,0) == 0)
                return new string(data).Split('\0',StringSplitOptions.RemoveEmptyEntries);
        }
        throw new IOException("USB 设备正在重新枚举");
    }

    internal static string InstanceId(string path)
    {
        // DEVPKEY_Device_InstanceId avoids relying on a serial number or
        // converting the opaque device-interface symbolic link to a path.
        var key = new PropertyKey { Format = new("78c34fc8-104a-4aca-9ea4-524d52996e57"), Index = 256 };
        var buf = new byte[1024];
        uint length=(uint)buf.Length;
        if (CM_Get_Device_Interface_PropertyW(path,ref key,out uint kind,buf,ref length,0)!=0 ||
            kind!=18 || length<4 || length>buf.Length) throw new IOException("找不到 USB 实例");
        return Encoding.Unicode.GetString(buf,0,(int)length).TrimEnd('\0');
    }
    public static (string hub, int port) FindHub(string path)
    {
        var id=InstanceId(path);
        if (!id.StartsWith(@"USB\VID_1209&PID_000E\",StringComparison.OrdinalIgnoreCase))
            throw new IOException("设备标识与 Pico 不符");
        return ResolvePort(id);
    }
    internal static (string hub,int port) ResolvePort(string id)
    {
        uint size=4;
        if (CM_Locate_DevNodeW(out uint node,id,0)!=0 ||
            CM_Get_DevNode_Registry_PropertyW(node,0x1d,out _,out uint port,ref size,0)!=0 ||
            port is < 1 or > 255 || CM_Get_Parent(out uint parent,node,0)!=0)
            throw new IOException("无法识别 Pico 所在的 USB 端口");
        var hub=new StringBuilder(512);
        if (CM_Get_Device_IDW(parent,hub,hub.Capacity,0)!=0) throw new IOException("找不到 USB 集线器");
        return (Interfaces(UsbHub,hub.ToString()).Single(),(int)port);
    }

    public static SafeFileHandle Open(string path,uint access=0x80000000,bool asyncRead=false)
    {
        var h=CreateFileW(path,access,3,0,3,asyncRead?0x40000000u:0,0);
        if (!h.IsInvalid) return h;
        var error = new Win32Exception();
        h.Dispose();
        throw error;
    }
    public static string ReadString(string hub,int port,byte index)
    {
        if (port is < 1 or > 255 || index is not (2 or 0xf0 or 0xf1)) throw new InvalidOperationException();
        using var h=Open(hub,0);
        byte[] query=[(byte)port,0,0,0, 0x80,6,index,3,9,4,255,0];
        byte[] reply=new byte[267];
        if (!DeviceIoControl(h,0x220410,query,query.Length,reply,reply.Length,out int used,0))
            throw new Win32Exception();
        if (used<14 || reply[13]!=3 || reply[12]<2 || (reply[12]&1)!=0 || 12+reply[12]>used)
            throw new IOException("USB 状态报告无效");
        return Encoding.Unicode.GetString(reply,14,reply[12]-2);
    }

    public static byte[] Get(SafeFileHandle handle,int report)
    {
        if (report is <0xf6 or >0xfb) throw new ArgumentOutOfRangeException(nameof(report));
        var data = new byte[64];
        data[0]=(byte)report;
        if (!HidD_GetFeature(handle,data,data.Length)) throw new Win32Exception();
        if (data[0]!=report) throw new IOException("HID 返回了错误的报告编号");
        return data;
    }

    public static bool DescriptorMatches(SafeFileHandle h)
    {
        if (!HidD_GetPreparsedData(h,out var data)) return false;
        try {
            // HIDP_CAPS, then only the six dongle-specific 63-byte Feature
            // reports. A physical DualSense shares the VID and PID.
            var caps = new ushort[32];
            if (HidP_GetCaps(data,caps)!=0x110000 || caps[0]!=5 || caps[1]!=1 ||
                caps[2]!=64 || caps[4]!=64 || caps[30] is < 6 or > 256) return false;
            ushort count=caps[30];
            var fields = new ValueCap[count];
            if (HidP_GetValueCaps(2,fields,ref count,data)!=0x110000) return false;
            for (int id=0xf6;id<=0xfb;++id)
                if (!fields.Any(v=>v.Id==id && v.Size==8 && v.Count==63)) return false;
            return true;
        } finally { HidD_FreePreparsedData(data); }
    }

    public static string Identify(SafeFileHandle h)
    {
        if (!DescriptorMatches(h)) throw new IOException("不支持的手柄接口");
        var raw=Get(h,0xf8);
        var version=Encoding.ASCII.GetString(raw,1,63).Split('\0')[0];
        var c=Get(h,0xf7);
        var m=Get(h,0xfa);
        if (!Regex.IsMatch(version,@"^[ -~]{1,63}$") || c[1]!=5 || c[37]!=1 || c[39]!=1 ||
            c[41]!=1 || m[37]!=0xa1 || m[55]!=0xa2)
            throw new IOException("需要 DS5Dongle 新版 v5 配置协议");
        return version;
    }

    public static bool Allowed(int report,byte[] b, bool m2)
    {
        if (b.Length!=63) return false;
        if (report==0xfa) return b[36]==0xa1 && b[54]==0xa2 && b.AsSpan(55).IndexOfAnyExcept((byte)0)<0;
        if (report==0xfb) return true; // nine complete slots, validated by the page and firmware
        if (report!=0xf6) return false;
        return b[0] switch {
            1 => b[1]==5 && b[37]==1 && b[39]==1 && b[41]==1 && b.AsSpan(42).IndexOfAnyExcept((byte)0)<0,
            2 or 3 => b.AsSpan(1).IndexOfAnyExcept((byte)0)<0,
            5 => b[1]==1 && b.AsSpan(2).IndexOfAnyExcept((byte)0)<0,
            71 => m2 && b.AsSpan(0,5).SequenceEqual("GIP2\u0001"u8) && b.AsSpan(5).IndexOfAnyExcept((byte)0)<0,
            _ => false // in particular, never reboot to BOOTSEL
        };
    }
    public static void Set(string path,string version,int report,byte[] body)
    {
        using var handle=Open(path,0xc0000000);
        if (Identify(handle)!=version) throw new IOException("手柄已更换，请重新读取");
        bool m2 = version.Contains("gip-m2",StringComparison.OrdinalIgnoreCase);
        if (!Allowed(report,body,m2)) throw new InvalidDataException("不支持的配置操作");
        if (m2) {
            var status=Get(handle,0xf6);
            if (!status.AsSpan(1,5).SequenceEqual("GIP2\u0001"u8) || status[6]!=1 || status[7]!=0)
                throw new IOException("当前未处于原生连接状态");
        }
        byte[] data=[(byte)report,..body];
        if (!HidD_SetFeature(handle,data,data.Length)) throw new Win32Exception();
    }
    public static FileStream InputStream(string path)
    {
        var handle=Open(path,asyncRead:true);
        try { return new FileStream(handle,FileAccess.Read,1,true); }
        catch {handle.Dispose();throw;}
    }
    public static async Task<byte[]?> Input(FileStream stream,CancellationToken stop)
    {
        // Flush only our shared handle, never another application's queue.
        // The screen samples at a display rate, not the firmware's 1000 Hz.
        _ = HidD_FlushQueue(stream.SafeFileHandle);
        var data=new byte[64];
        using var timer=CancellationTokenSource.CreateLinkedTokenSource(stop);
        timer.CancelAfter(350);
        try {
            var count=await stream.ReadAsync(data,timer.Token).ConfigureAwait(false);
            return count==64 && data[0]==1 ? data : null;
        }
        catch (OperationCanceledException) when (!stop.IsCancellationRequested) { return null; }
    }
}

internal sealed record Endpoint(string Path, string Mode, int Pid, string Version, string Hub="", int Port=0)
{
    public static Endpoint? Detect()
    {
        var pads = new List<Endpoint>();
        Exception? failed=null;
        foreach (string path in DeviceIo.Interfaces(DeviceIo.HidDevice))
        {
            if (!Regex.IsMatch(path,@"#vid_054c&pid_(0ce6|0df2)&mi_03(?:&col01)?#",RegexOptions.IgnoreCase)) continue;
            try {
                using var h=DeviceIo.Open(path);
                if (!DeviceIo.DescriptorMatches(h)) continue;
                var version=DeviceIo.Identify(h);
                pads.Add(new(path,"native",path.Contains("0df2",StringComparison.OrdinalIgnoreCase)?0x0df2:0x0ce6,version));
            } catch(Exception error) when (error is IOException or Win32Exception) {failed=error;}
        }
        foreach (var path in DeviceIo.Interfaces(DeviceIo.UsbDevice))
        {
            if (!path.Contains(@"#vid_1209&pid_000e#",StringComparison.OrdinalIgnoreCase)) continue;
            try {
                var (hub,port)=DeviceIo.FindHub(path);
                if (DeviceIo.ReadString(hub,port,2)!="Pico 2 W GIP M2") continue;
                pads.Add(new(path,"xbox",0x000e,"",hub,port));
            } catch(Exception error) when (error is IOException or Win32Exception or InvalidOperationException) {
                failed=error;
            }
        }
        if (pads.Count>1) throw new IOException("检测到多个转接器，请仅保留一个");
        if (pads.Count==0 && failed!=null) throw new IOException("接口不可用 · "+failed.Message, failed);
        return pads.FirstOrDefault();
    }

    public byte[] Read(int report)
    {
        if (Mode!="native") throw new IOException("请先切回原生模式");
        using var h=DeviceIo.Open(Path);
        if (!DeviceIo.DescriptorMatches(h)) throw new IOException("HID 设备已更换");
        return DeviceIo.Get(h,report);
    }

    public async Task<DeviceState> Status(bool diagnostics,CancellationToken token)
    {
        if (Mode=="xbox") {
            var trace=DeviceIo.ReadString(Hub,Port,0xf0);
            string? motor=null;
            if (diagnostics) {
                try { motor=DeviceIo.ReadString(Hub,Port,0xf1); }
                catch (Exception e) when (e is Win32Exception or IOException) { /* M2 without R1 */ }
            }
            return DeviceState.Xbox(trace,motor);
        }
        bool linked=true;
        if (Version.Contains("gip-m2",StringComparison.OrdinalIgnoreCase)) {
            var status=Read(0xf6);
            if (!status.AsSpan(1,5).SequenceEqual("GIP2\u0001"u8)) throw new IOException("M2 状态报告无效");
            linked=status[6]!=0;
        }
        if (!linked) return DeviceState.Native(null,false);
        using var stream=DeviceIo.InputStream(Path);
        return DeviceState.Native(await DeviceIo.Input(stream,token).ConfigureAwait(false),true);
    }
}
