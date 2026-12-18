// SPDX-License-Identifier: MIT
using System.Text.Json;
using DS5Dongle;
using Microsoft.Web.WebView2.Core;

internal static class DesktopChecks
{
    static void Check(bool ok,string message)
    {
        if (!ok) throw new Exception(message);
    }
    static string Trace(bool connected,int code)
    {
        var b=new byte[20];
        b[0]=4;
        b[18]=(byte)(6|(connected?1:0)|(code<<3));
        return "G2"+Convert.ToHexString(b);
    }
    const string Motors="R119000C00000130060F00320000FF00EB00000000";
    static void CoreChecks()
    {
        for (int n=0;n<256;n++) {
            var r=new byte[64]; r[0]=1;r[53]=(byte)n;
            var s=DeviceState.Native(r,true);
            var b=s.Battery;
            if (n<32 && (n&15)<=10)
                Check(b.Level==(n&15)*10 && b.State==n/16,"native level");
            else if (n/16==2) Check(b.Level==100 && b.State==2,"native complete");
            else Check(!b.Level.HasValue,"invalid battery");
            Check(DeviceState.Native(r,false).Battery==default,"stale level after disconnect");
        }
        for(int c=0;c<32;c++) {
            var t=DeviceState.Xbox(Trace(true,c),Motors);
            Check(t.Active && t.Connected && t.Motors==Motors,"R1 parser");
            if(c is >=1 and <=11) Check(t.Battery==new Battery((c-1)*10,0),"xbox level");
            else if(c is >=12 and <=22) Check(t.Battery==new Battery((c-12)*10,1),"xbox charging");
            else if(c==23) Check(t.Battery==new Battery(100,2),"xbox complete");
            else Check(!t.Battery.Level.HasValue,"xbox unknown");
            Check(t.Battery.Invalid==(c>26),"unknown R3 sample vs. legacy firmware");
            Check(DeviceState.Xbox(Trace(false,c),null).Battery==default,"stale G2");
        }
        var r2=DeviceState.Xbox("G20420010102C20101003621C209002D0919920700",Motors);
        Check(r2.Connected && r2.Active && r2.Battery==default,"real G2 R2 battery must be unknown");
        foreach(var bad in new[]{"","G2","G2"+new string('Z',40),"R1"+new string('0',40)}) {
            Check(!DeviceState.ValidTrace(bad,"G2"),"trace bounds");
        }
        Console.WriteLine("PASS 256 native battery bytes, 32 GIP battery codes, disconnect and real R2 trace");
        var normal=DeviceState.Xbox(Trace(true,7),Motors);
        var low=DeviceState.Xbox(Trace(true,2),Motors);
        var offline=DeviceState.Missing();
        var a=new Announcements();
        Check(a.Accept(offline,1)==null,"silent launch");
        Check(a.Accept(normal,2)?.Contains("已连接")==true,"arrival");
        Check(a.Accept(low,4)?.Contains("较低")==true && a.Accept(low,5)==null,"low once");
        Check(a.Accept(offline,1000)==null && a.Pending,"grace");
        Check(a.Accept(DeviceState.Native(null,true),2000)?.Contains("已切换")==true && !a.Pending,"mode change");
        Check(a.Accept(offline,4000)==null && a.Accept(offline,6310)?.Contains("断开")==true,"removal");
        Check(a.Accept(offline,12000)==null,"no duplicate");
        Check(a.Accept(low,12010)?.Contains("电量较低")==true && a.Accept(low,12011)==null,"low on arrival");
        Check(a.Accept(DeviceState.Xbox(Trace(true,14),Motors),12150)==null &&
            a.Accept(low,13010)?.Contains("电量较低")==true,"recharge arms warning");
        Console.WriteLine("PASS connection, disconnect, notification debounce and single low-battery warning");
        for(int cmd=0;cmd<=255;cmd++) {
            var f=new byte[63]; f[0]=(byte)cmd;
            Check(DeviceIo.Allowed(0xf6,f,true)==(cmd is 2 or 3),"command guard "+cmd);
            Check(!DeviceIo.Allowed(0xf7,f,true),"GET bank");
        }
        var x=new byte[63]; "GIP2\u0001"u8.CopyTo(x);
        Check(!DeviceIo.Allowed(0xf6,x,false) && DeviceIo.Allowed(0xf6,x,true),"M2 only");
        x[62]=1;
        Check(!DeviceIo.Allowed(0xf6,x,true) && !DeviceIo.Allowed(0xfb,new byte[64],true),"length/garbage");
        Check(!MainForm.Page().Contains("<script src=") && !MainForm.Page().Contains("<link rel="),"embedded page");
        Console.WriteLine("PASS scoped HID envelopes, bootloader denied, self-contained resources");
    }

    static async Task Probe()
    {
        Console.WriteLine(DateTimeOffset.Now.ToString("O"));
        // Check the OS device tree separately from any physical transfer.
        // Use one present node, never print identifiers or open its device.
        var path=DeviceIo.Interfaces(DeviceIo.UsbDevice)
            .FirstOrDefault(p=>p.Contains("#vid_",StringComparison.OrdinalIgnoreCase));
        if (path!=null) {
            var id=DeviceIo.InstanceId(path);
            Check(id.StartsWith(@"USB\VID_",StringComparison.OrdinalIgnoreCase),"USB instance id");
            var (hub,port)=DeviceIo.ResolvePort(id);
            Check(hub.Length>4 && port is >=1 and <=255,"USB topology");
            Console.WriteLine("PASS Windows interface, instance, USB port, parent and hub lookup (PnP only)");
        }
        var target=Endpoint.Detect();
        if (target==null) { Console.WriteLine("UNVERIFIED no Pico present. No writes attempted."); return; }
        Console.WriteLine($"Hardware {target.Mode} PID={target.Pid:X4} {target.Version}");
        var s=await target.Status(true,CancellationToken.None);
        Console.WriteLine($"{s.Summary} active={s.Active} {s.Trace} {s.Motors}");
        if(target.Mode=="native") {
            foreach(int report in new[]{0xf8,0xf7,0xfa,0xfb,0xf9}) {
                var data=target.Read(report);
                Check(data.Length==64 && data[0]==report,"GET feature failed");
                Console.WriteLine($"PASS GET 0x{report:X2} count={data.Length}");
            }
        } else {
            var pad=XboxPad.Find();
            if(pad==null) {await Task.Delay(850);pad=XboxPad.Find();}
            Console.WriteLine("Windows.Gaming.Input exact Pico match: "+(XboxPad.Sample(pad)!=null));
        }
        Console.WriteLine("PASS read-only probe. No configuration, rumble or flash writes.");
    }

    static void WidgetChecks(string output)
    {
        using var widget=new BatteryWidget(()=>{});
        _=widget.Handle;
        foreach(var (tag,code) in new[]{("battery",8),("low",2),("charging",15),("r2",0),("full",23),("offline",-1)}) {
            var s=code<0?DeviceState.Missing():DeviceState.Xbox(Trace(true,code),Motors);
            widget.Present(s);
            using var image=new Bitmap(widget.Width,widget.Height);
            widget.DrawToBitmap(image,widget.ClientRectangle);
            image.Save(Path.Combine(output,"widget-"+tag+".png"));
            using var icon=BatteryWidget.TrayIcon(s);
            using var png=icon.ToBitmap();
            png.Save(Path.Combine(output,"tray-"+tag+".png"));
        }
        Console.WriteLine("PASS status widget and tray icon rendering across six states");
    }

    static int BrowserChecks(string output)
    {
        WidgetChecks(output);
        int result=1;
        using var window=new MainForm(output,true);
        window.Shown+=async (_,_)=>{
            try {
                try { await window.Loaded.Task.WaitAsync(TimeSpan.FromSeconds(12)); }
                catch (TimeoutException) {
                    Console.Error.WriteLine("Timeout. Page "+window.Browser.Source);
                    Console.Error.WriteLine(await window.Browser.ExecuteScriptAsync(
                        "[document.title,document.body?.innerText?.slice(0,180),typeof Dongle,typeof padIcon,typeof window.dongleHost]"));
                    throw;
                }
                var browser=window.Browser;
                Console.WriteLine($"DPI={window.DeviceDpi} Client={window.ClientSize} Screen={Screen.PrimaryScreen?.WorkingArea} "+
                    await browser.ExecuteScriptAsync("[innerWidth,innerHeight,devicePixelRatio]"));
                async Task Verify(string expression) {
                    string json=await browser.ExecuteScriptAsync("Boolean("+expression+")");
                    Check(json=="true",expression+" got "+json);
                }
                async Task Capture(string file) {
                    await Task.Delay(220);
                    await using var stream=File.Create(Path.Combine(output,file+".png"));
                    await browser.CapturePreviewAsync(CoreWebView2CapturePreviewImageFormat.Png,stream);
                }
                await Verify("document.querySelector('#widget').hidden===false && !!window.dongleHost");
                await Verify("document.querySelector('#save').disabled");
                window.FakeState(DeviceState.Xbox(Trace(true,8),Motors));
                await Task.Delay(180);
                await Verify("document.querySelector('#battery').textContent==='70%' && document.querySelector('#xb').ariaPressed==='true'");
                await Verify("!document.querySelector('#impulse').disabled && document.querySelector('#apply').disabled");
                await Capture("xbox");
                await browser.ExecuteScriptAsync("document.querySelector('[data-page=diag]').click()");
                await Verify("document.querySelector('#diag-body').textContent.includes('0 / 50 / 0 / 0')");
                await Capture("diagnostics");
                window.FakeState(DeviceState.Xbox(Trace(false,8),Motors));
                await Task.Delay(110);
                await Verify("document.querySelector('#battery').textContent==='—' && document.querySelector('#pulses').hidden");
                window.FakeState(DeviceState.Xbox(Trace(true,0),Motors));
                await Task.Delay(110);
                await Verify("document.querySelector('#power-hint').textContent.includes('R3')");
                await Verify("document.querySelector('#power-percent').textContent==='—' && !document.querySelectorAll('#battery-bars i.on').length");
                await browser.ExecuteScriptAsync("document.querySelector('[data-page=home]').click()");
                await Capture("xbox-r2");
                window.FakeState(DeviceState.Xbox(Trace(true,31),Motors));
                await Task.Delay(110);
                await Verify("document.querySelector('#power-hint').textContent.includes('报告无效') && document.querySelector('#battery').textContent==='—'");
                window.FakeState(DeviceState.Missing());
                await Task.Delay(130);
                await Verify("document.querySelector('#hero-name').textContent==='DualSense' && !document.querySelector('#home').hidden");
                await Capture("offline");
                await Verify("document.querySelector('#save').disabled && document.documentElement.scrollWidth<=innerWidth");
                bool blocked=false;
                browser.NavigationStarting+=(_,args)=>{if(args.Uri.StartsWith("https://example.invalid"))blocked=args.Cancel;};
                browser.Navigate("https://example.invalid/");
                await Task.Delay(200);
                Check(blocked && browser.Source==MainForm.Origin,"external navigation should be blocked");
                Console.WriteLine("PASS WebView2 embedded page, mocked R3/R2, disconnect, diagnostics and blocked navigation");
                result=0;
            } catch(Exception e) {Console.Error.WriteLine(e);}
            finally {window.Close();}
        };
        Application.Run(window);
        return result;
    }
    [STAThread]
    static int Main(string[] args)
    {
        try {
            Application.SetHighDpiMode(HighDpiMode.PerMonitorV2);
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            CoreChecks();
            if (args.Length==1 && args[0]=="--probe") Probe().GetAwaiter().GetResult();
            if (args.Length==2 && args[0]=="--ui") {
                string output=Path.GetFullPath(args[1]);
                Directory.CreateDirectory(output);
                return BrowserChecks(output);
            }
            return 0;
        } catch (Exception e) {Console.Error.WriteLine(e);return 1;}
    }
}
