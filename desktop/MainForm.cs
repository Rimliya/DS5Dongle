// SPDX-License-Identifier: MIT
using System.Runtime.InteropServices;
using System.Text;
using System.Text.Json;
using Microsoft.Web.WebView2.Core;
using Microsoft.Web.WebView2.WinForms;

namespace DS5Dongle;

internal sealed class MainForm : Form
{
    internal const string Origin="https://ds5dongle.invalid/";
    readonly string folder;
    readonly bool test;
    readonly BatteryWidget widget;
    readonly NotifyIcon tray = new();
    readonly ContextMenuStrip menu = new();
    readonly ToolStripMenuItem alerts = new("连接与低电量提醒") { CheckOnClick=true, Checked=true };
    readonly ToolStripMenuItem toTray = new("关闭主窗口时收起到托盘") { CheckOnClick=true, Checked=true };
    readonly ToolStripMenuItem showWidget = new("显示电量浮窗");
    readonly ToolStripMenuItem summary = new() { Enabled=false };
    readonly Announcements alertsState = new();
    readonly System.Windows.Forms.Timer statusTick = new();
    readonly System.Windows.Forms.Timer deviceChange = new() { Interval=550 };
    readonly System.Windows.Forms.Timer settle = new() { Interval=2500 };
    readonly CancellationTokenSource lifetime = new();
    readonly SemaphoreSlim deviceLock=new(1,1);
    readonly WebView2 view;
    readonly List<nint> registrations=[];
    Icon? trayIcon;
    bool exiting, ready, closed, watch, learning, pulsing, checking, pendingCheck, started;
    int generation, transientErrors;
    DeviceState state=DeviceState.Missing();
    Endpoint? endpoint;
    CancellationTokenSource? samples, effect;
    bool sampleLearning;
    int sampleGeneration=-1;

    [StructLayout(LayoutKind.Sequential)]
    struct BroadcastFilter
    {
        internal int Size, Type, Reserved;
        internal Guid Class;
        internal ushort Name;
    }
    [DllImport("user32.dll",CharSet=CharSet.Unicode)]
    static extern nint RegisterDeviceNotification(nint hwnd,ref BroadcastFilter filter,int flags);
    [DllImport("user32.dll")]
    static extern bool UnregisterDeviceNotification(nint registration);
    [DllImport("user32.dll")]
    static extern nint GetForegroundWindow();
    [DllImport("dwmapi.dll")]
    static extern int DwmSetWindowAttribute(nint hwnd,int attribute,ref int value,int length);

    public MainForm(string dataFolder,bool testing=false)
    {
        folder=dataFolder; test=testing;
        Text=Program.Name;
        AutoScaleMode=AutoScaleMode.Dpi;
        BackColor=Color.FromArgb(10,11,15);
        Icon=Icon.ExtractAssociatedIcon(Application.ExecutablePath);
        StartPosition=FormStartPosition.CenterScreen;
        var area=Screen.FromPoint(Cursor.Position).WorkingArea;
        var minimum=LogicalToDeviceUnits(new Size(760,510));
        var preferred=LogicalToDeviceUnits(new Size(1350,930));
        MinimumSize=new Size(Math.Min(minimum.Width,area.Width-32),Math.Min(minimum.Height,area.Height-32));
        Size=new Size(Math.Min(area.Width-32,preferred.Width), Math.Min(area.Height-32,preferred.Height));
        widget=new BatteryWidget(ShowMain);
        widget.VisibleChanged+=(_,_)=>showWidget.Checked=widget.Visible;
        menu.Items.Add(summary);
        menu.Items.Add(new ToolStripSeparator());
        menu.Items.Add("打开控制台",null,(_,_)=>ShowMain());
        showWidget.Click+=(_,_)=>ToggleWidget();
        menu.Items.Add(showWidget);
        menu.Items.Add(alerts);
        menu.Items.Add(toTray);
        menu.Items.Add(new ToolStripSeparator());
        menu.Items.Add("退出 DS5Dongle",null,(_,_)=>{exiting=true;Close();});
        tray.ContextMenuStrip=menu;
        tray.MouseClick+=(_,e)=>{ if(e.Button==MouseButtons.Left) ToggleWidget(); };
        tray.MouseDoubleClick+=(_,e)=>{ if(e.Button==MouseButtons.Left) ShowMain(); };
        tray.BalloonTipClicked+=(_,_)=>ShowMain();
        LoadPreferences();
        alerts.CheckedChanged+=(_,_)=>SavePreferences();
        toTray.CheckedChanged+=(_,_)=>SavePreferences();
        statusTick.Tick+=async (_,_)=>await CheckAsync(false);
        deviceChange.Tick+=async (_,_)=>{deviceChange.Stop();await CheckAsync(true);};
        settle.Tick+=(_,_)=>{settle.Stop();Announce();};
        view=new WebView2 {
            Dock=DockStyle.Fill, DefaultBackgroundColor=BackColor,
            CreationProperties=new CoreWebView2CreationProperties {
                UserDataFolder=Path.Combine(folder,"View"),
                AdditionalBrowserArguments="--disable-background-networking --disable-extensions --disable-sync"
            }
        };
        Controls.Add(view);
        VisibleChanged+=(_,_)=>StreamWhenVisible();
        Resize+=(_,_)=>StreamWhenVisible();
        Activated+=(_,_)=>BeginInvoke(StreamWhenVisible);
        Deactivate+=(_,_)=>{CancelPulse();StreamWhenVisible();};
        if (test) {StartPosition=FormStartPosition.Manual; Location=new Point(-10000,-10000);ShowInTaskbar=false;}
    }

    void LoadPreferences()
    {
        try {
            var settings=File.ReadAllBytes(Path.Combine(folder,"options.bin"));
            if (settings.Length==2) {alerts.Checked=settings[0]!=0; toTray.Checked=settings[1]!=0;}
        } catch (Exception e) when (e is UnauthorizedAccessException or IOException) {}
    }

    void SavePreferences()
    {
        if (test) return;
        try {
            File.WriteAllBytes(Path.Combine(folder,"options.bin"),[(byte)(alerts.Checked?1:0),(byte)(toTray.Checked?1:0)]);
        } catch (Exception e) when (e is UnauthorizedAccessException or IOException) {
            MessageBox.Show(this,"本次设置已生效，但无法保存偏好。",Text);
        }
    }

    void ToggleWidget()
    {
        if (widget.Visible) widget.Hide();
        else {widget.Place();widget.Show();}
    }

    void ShowMain()
    {
        if (closed) return;
        Show();
        if (WindowState==FormWindowState.Minimized) WindowState=FormWindowState.Normal;
        Activate();
        StreamWhenVisible();
        if (!test) _=CheckAsync(true);
    }

    protected override void OnHandleCreated(EventArgs e)
    {
        base.OnHandleCreated(e);
        int dark=1;
        _=DwmSetWindowAttribute(Handle,20,ref dark,4);
        if (test) return;
        foreach(var guid in new[]{DeviceIo.UsbDevice,DeviceIo.HidDevice}) {
            var f=new BroadcastFilter {Size=Marshal.SizeOf<BroadcastFilter>(),Type=5,Class=guid};
            var reg=RegisterDeviceNotification(Handle,ref f,0);
            if (reg!=0) registrations.Add(reg);
        }
    }
    protected override void OnHandleDestroyed(EventArgs e)
    {
        foreach(var h in registrations) UnregisterDeviceNotification(h);
        registrations.Clear();
        base.OnHandleDestroyed(e);
    }
    protected override void WndProc(ref Message m)
    {
        if (started && !closed && !test) {
            if (m.Msg==0x219 && m.WParam is 7 or 0x8000 or 0x8004 || m.Msg==0x218 && m.WParam is 7 or 18) {
                deviceChange.Stop();
                deviceChange.Start();
            }
            if (Program.ShowMessage!=0 && m.Msg==Program.ShowMessage) ShowMain();
        }
        base.WndProc(ref m);
    }
    void Announce()
    {
        var note=alertsState.Accept(state,Environment.TickCount64);
        if (alertsState.Pending && !settle.Enabled) settle.Start();
        if (!alertsState.Pending) settle.Stop();
        if (!test && alerts.Checked && note!=null && !closed)
            tray.ShowBalloonTip(3500,"DS5Dongle",note,ToolTipIcon.Info);
    }
    void Publish(DeviceState next,bool force=false)
    {
        if (closed) return;
        bool displayChanged=force || state.Summary!=next.Summary;
        state=next;
        if (displayChanged) {
            summary.Text=next.Summary;
            tray.Text=next.Summary[..Math.Min(next.Summary.Length,63)];
            var icon=BatteryWidget.TrayIcon(next);
            tray.Icon=icon;
            trayIcon?.Dispose();
            trayIcon=icon;
            widget.Present(next);
            Announce();
        }
        if (ready) {
            string description=next.Mode=="native" ? (endpoint?.Pid==0x0df2?"DualSense Edge":"DualSense") :
                next.Mode=="xbox"?"Pico 2 W GIP M2":"未连接";
            Post(new {
                @event="state", generation, mode=next.Mode, connected=next.Connected, description,
                pid=endpoint?.Pid, features=endpoint?.Mode=="native" ? new[]{246,247,248,249,250,251} : [],
                battery=next.Battery.Level, power=next.Battery.State, invalidPower=next.Battery.Invalid, issue=next.Issue,
                g2=next.Trace, r1=next.Motors, active=next.Active, canRumble=next.Active && next.Motors!=null
            });
        }
        StreamWhenVisible();
    }

    async Task CheckAsync(bool rescan)
    {
        if (test || closed) return;
        if (checking) {pendingCheck|=rescan;return;}
        checking=true;
        statusTick.Stop();
        var token=lifetime.Token;
        try {
            await deviceLock.WaitAsync(token);
            try {
                var old=endpoint;
                var detected=(rescan || old==null) ? await Task.Run(Endpoint.Detect,token) : old;
                bool changed=detected!=old;
                var current=detected==null ? DeviceState.Missing() :
                    await Task.Run(()=>detected.Status(changed || rescan,token),token);
                if (closed) return;
                if (!changed && !rescan && current.Mode=="xbox")
                    current=current with {Motors=state.Motors};
                if (changed) { ++generation; CancelPulse(); }
                else if (!current.Connected || !current.Active) CancelPulse();
                endpoint=detected;
                transientErrors=0;
                Publish(current,changed);
            } finally {deviceLock.Release();}
        } catch(OperationCanceledException) when (closed) {}
        catch(Exception e) {
            if (closed) return;
            if (endpoint!=null) { ++generation; endpoint=null; CancelPulse(); }
            transientErrors++;
            Publish(DeviceState.Missing(e.Message));
            if (transientErrors<=2) {deviceChange.Stop();deviceChange.Start();}
        } finally {
            checking=false;
            if (!closed && endpoint!=null) {
                statusTick.Interval=endpoint.Mode=="xbox" ? 2000 : 15000;
                statusTick.Start();
            }
            if (pendingCheck && !closed) {
                pendingCheck=false;
                deviceChange.Stop();deviceChange.Start();
            }
        }
    }
    void StreamWhenVisible()
    {
        bool run=!test && ready && started && !closed && watch && Visible &&
            WindowState!=FormWindowState.Minimized && GetForegroundWindow()==Handle && endpoint!=null && state.Connected;
        if (run && samples!=null && sampleGeneration==generation && sampleLearning==learning) return;
        samples?.Cancel();
        samples=null;
        if (!run) return;
        sampleGeneration=generation;
        sampleLearning=learning;
        samples=CancellationTokenSource.CreateLinkedTokenSource(lifetime.Token);
        _=StreamAsync(endpoint!,generation,samples,learning);
    }

    async Task StreamAsync(Endpoint device,int start,CancellationTokenSource owner,bool capture)
    {
        var token=owner.Token;
        try {
            using var stream=device.Mode=="native" ? DeviceIo.InputStream(device.Path) : null;
            Windows.Gaming.Input.Gamepad? pad=null;
            while(!token.IsCancellationRequested && start==generation) {
                if (stream!=null) {
                    var input=await DeviceIo.Input(stream,token);
                    if (token.IsCancellationRequested || start!=generation) break;
                    if (input!=null) {
                        var battery=DeviceState.Native(input,true);
                        if (battery.Battery!=state.Battery) Publish(battery);
                        Post(new { @event="input",generation,bytes=input.Skip(1).Select(b=>(int)b).ToArray() });
                    }
                } else {
                    pad??=XboxPad.Find();
                    var report=XboxPad.Sample(pad);
                    if (report!=null) Post(report);
                    else {await Task.Delay(750,token); continue;}
                }
                await Task.Delay(capture ? 8 : 33,token);
            }
        } catch(OperationCanceledException) when(token.IsCancellationRequested) {}
        catch(Exception) {
            // A hot unplug can race a read. The PnP event and status timer
            // own reconnect. Do not spin or re-open in a failed read loop.
            if (!closed && !token.IsCancellationRequested && !deviceChange.Enabled) deviceChange.Start();
        } finally {
            if (samples==owner) samples=null;
            owner.Dispose();
        }
    }

    internal static string Page()
    {
        static string Source(string name)
        {
            var resources=typeof(MainForm).Assembly;
            using var data=resources.GetManifestResourceStream(name) ?? throw new FileNotFoundException(name);
            using var reader=new StreamReader(data,Encoding.UTF8,true);
            return reader.ReadToEnd();
        }
        string page=Source("index.html").Replace("<head>","""
            <head>
            <meta http-equiv="Content-Security-Policy" content="default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; img-src data:; object-src 'none'; base-uri 'none'; frame-src 'none'; connect-src 'none'">
            """).Replace("<link rel=\"stylesheet\" href=\"style.css\">","<style>"+Source("style.css")+"</style>")
            .Replace("<!-- desktop-bridge -->","<script src=\"bridge.js\"></script>");
        foreach(string file in new[]{"protocol.js","controller.js","bridge.js","app.js"})
            page=page.Replace($"<script src=\"{file}\"></script>","<script>"+Source(file)+"</script>");
        return page;
    }

    internal TaskCompletionSource<bool> Loaded {get;}=new(TaskCreationOptions.RunContinuationsAsynchronously);
    internal CoreWebView2 Browser => view.CoreWebView2;
    internal void FakeState(DeviceState s)
    {
        if (!test) throw new InvalidOperationException();
        if (s.Mode!=state.Mode) generation++;
        Publish(s,true);
    }

    protected override async void OnShown(EventArgs e)
    {
        base.OnShown(e);
        if (started) return;
        started=true;
        Publish(state,true);
        if (!test) {tray.Visible=true;_=CheckAsync(true);}
        try {
            await view.EnsureCoreWebView2Async();
            if (closed) return;
            var web=view.CoreWebView2;
            var settings=web.Settings;
            settings.AreHostObjectsAllowed=false;
            settings.AreDefaultContextMenusEnabled=false;
            settings.AreDevToolsEnabled=false;
            settings.IsStatusBarEnabled=false;
            settings.IsWebMessageEnabled=true;
            settings.IsGeneralAutofillEnabled=false;
            settings.IsPasswordAutosaveEnabled=false;
            settings.AreBrowserAcceleratorKeysEnabled=false;
            web.NewWindowRequested+=(_,args)=>args.Handled=true;
            web.PermissionRequested+=(_,args)=>args.State=CoreWebView2PermissionState.Deny;
            web.DownloadStarting+=(_,args)=>args.Cancel=true;
            // Serve exactly one in-memory document. No local server, writes
            // to the installation directory, DNS resolution or remote assets.
            byte[] content=Encoding.UTF8.GetBytes(Page());
            web.AddWebResourceRequestedFilter("*",CoreWebView2WebResourceContext.All);
            web.WebResourceRequested+=(_,args)=>{
                bool local=args.Request.Uri==Origin && args.Request.Method=="GET" &&
                    args.ResourceContext==CoreWebView2WebResourceContext.Document;
                args.Response=web.Environment.CreateWebResourceResponse(
                    new MemoryStream(local?content:[],false),local?200:403,local?"OK":"Forbidden",
                    "Content-Type: text/html; charset=utf-8\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff");
            };
            web.NavigationStarting+=(_,args)=>{ if (args.Uri!=Origin || ready) args.Cancel=true; };
            web.FrameNavigationStarting+=(_,args)=>args.Cancel=true;
            web.WebMessageReceived+=MessageReceived;
            web.ProcessFailed+=(_,args)=>{
                if (closed || args.ProcessFailedKind is not (CoreWebView2ProcessFailedKind.BrowserProcessExited
                    or CoreWebView2ProcessFailedKind.RenderProcessExited)) return;
                ready=false; CancelPulse(); StreamWhenVisible();
                if (!test) MessageBox.Show(this,"界面进程已退出。请退出并重新打开控制台。",Text);
            };
            web.Navigate(Origin);
        } catch(Exception err) {
            if (closed) return;
            Loaded.TrySetException(err);
            if (!test) MessageBox.Show(this,"界面加载失败，请检查 WebView2。\n"+err.Message,Text);
            exiting=true;
            Close();
        }
    }

    void Post(object value)
    {
        if (!ready || closed) return;
        try {view.CoreWebView2.PostWebMessageAsJson(JsonSerializer.Serialize(value));}
        catch (Exception ex) when (ex is InvalidOperationException or COMException) {
            ready=false;
            StreamWhenVisible();
        }
    }

    async void MessageReceived(object? sender,CoreWebView2WebMessageReceivedEventArgs e)
    {
        if (closed || e.Source!=Origin || view.CoreWebView2.Source!=Origin) return;
        int id=0;
        try {
            var message=e.WebMessageAsJson;
            if (message.Length>32768) return;
            using var doc=JsonDocument.Parse(message);
            var root=doc.RootElement;
            string? op=root.GetProperty("op").GetString();
            if (op=="ready") {
                if (!ready) {ready=true; Publish(state,true); Loaded.TrySetResult(true);}
                return;
            }
            if (!ready) return;
            if (op=="watch") {
                watch=root.GetProperty("active").GetBoolean();
                learning=root.GetProperty("learning").GetBoolean();
                StreamWhenVisible(); return;
            }
            id=root.GetProperty("id").GetInt32();
            if (test && op!="widget") throw new InvalidOperationException("模拟设备不可写入");
            object? value=null;
            switch (op) {
                case "scan": await CheckAsync(true); break;
                case "widget": ToggleWidget(); break;
                case "export":
                    var json=root.GetProperty("text").GetString();
                    if (json is null || json.Length>16384) throw new InvalidDataException();
                    using (var verify=JsonDocument.Parse(json))
                        if (verify.RootElement.GetProperty("format").GetString()!="DS5Dongle-Pico2W-v5")
                            throw new InvalidDataException();
                    // Do not open a modal file dialog reentrantly in a WebView event.
                    await Task.Yield();
                    if (closed) return;
                    using (var dialog=new SaveFileDialog { Filter="DS5Dongle 配置 (*.json)|*.json",
                        DefaultExt="json",AddExtension=true,FileName="DS5Dongle-v5.json",OverwritePrompt=true })
                        if (dialog.ShowDialog(this)==DialogResult.OK) {
                            if (!string.Equals(Path.GetExtension(dialog.FileName),".json",StringComparison.OrdinalIgnoreCase))
                                throw new IOException("请保存为 JSON 文件");
                            await File.WriteAllTextAsync(dialog.FileName,json);
                        }
                    break;
                case "pulse": await Vibrate(root.GetProperty("triggers").GetBoolean()); break;
                case "get":
                case "set":
                    var epoch=root.GetProperty("generation").GetInt32();
                    var report=root.GetProperty("report").GetInt32();
                    var token=lifetime.Token;
                    await deviceLock.WaitAsync(token);
                    try {
                        var device=endpoint;
                        if (epoch!=generation || device?.Mode!="native")
                            throw new IOException("设备已切换，请重新读取");
                        if (op=="get") {
                            var bytes=await Task.Run(()=>device.Read(report),token);
                            value=bytes.Select(x=>(int)x).ToArray();
                        } else {
                            var b=root.GetProperty("bytes");
                            if (b.GetArrayLength()!=63) throw new InvalidDataException();
                            var body=b.EnumerateArray().Select(x=>x.GetByte()).ToArray();
                            await Task.Run(()=>DeviceIo.Set(device.Path,device.Version,report,body),token);
                        }
                    } finally { deviceLock.Release(); }
                    break;
                default: throw new InvalidOperationException("不支持的操作");
            }
            Post(new {id,value});
        } catch(Exception err) {
            if (id!=0 && !closed) Post(new {id,error=err.Message});
        }
    }

    void CancelPulse()
    {
        effect?.Cancel();
        XboxPad.Stop();
    }

    async Task<byte[]> ReadMotors(Endpoint target,int epoch,CancellationToken token)
    {
        // Use the same gate as the periodic status reader. A rescan request
        // may be coalesced and is not an acknowledgement of a motor command.
        await deviceLock.WaitAsync(token);
        try {
            if (epoch!=generation || endpoint!=target) throw new IOException("设备已切换");
            var current=await Task.Run(()=>target.Status(true,token),token);
            token.ThrowIfCancellationRequested();
            if (epoch!=generation || endpoint!=target || !current.Connected || !current.Active || current.Motors==null)
                throw new IOException("未读取到当前手柄的震动状态");
            Publish(current);
            return Convert.FromHexString(current.Motors.AsSpan(2));
        } finally { deviceLock.Release(); }
    }

    async Task Vibrate(bool triggers)
    {
        if (pulsing || endpoint?.Mode!="xbox" || !state.Connected || !state.Active || state.Motors==null)
            throw new IOException("请确认已连接支持震动的 M2 手柄");
        int epoch=generation;
        var target=endpoint;
        bool Focused() => !closed && Visible && generation==epoch && GetForegroundWindow()==Handle;
        if (!Focused()) throw new IOException("请先将控制台切到前台");
        pulsing=true;
        using var stop=CancellationTokenSource.CreateLinkedTokenSource(lifetime.Token);
        effect=stop;
        try {
            var before=await ReadMotors(target,epoch,stop.Token);
            if (!Focused()) throw new IOException("手柄连接或焦点已更改");
            if (before.AsSpan(16).IndexOfAnyExcept((byte)0)>=0) throw new IOException("请先暂停其他震动输出");
            await XboxPad.Pulse(triggers,Focused,stop.Token);
            await Task.Delay(160,stop.Token);
            var after=await ReadMotors(target,epoch,stop.Token);
            if (before.AsSpan(0,2).SequenceEqual(after.AsSpan(0,2)) ||
                before.AsSpan(2,2).SequenceEqual(after.AsSpan(2,2)) || after[4]!=before[4] ||
                after.AsSpan(16).IndexOfAnyExcept((byte)0)>=0)
                throw new IOException("未确认蓝牙输出或停振，请检查设备状态");
        } catch(OperationCanceledException) when (stop.IsCancellationRequested) {
            throw new IOException("连接或前台焦点改变，测试已停止");
        } finally { effect=null; pulsing=false; }
    }

    protected override void OnFormClosing(FormClosingEventArgs e)
    {
        CancelPulse();
        if (!test && !exiting && toTray.Checked && e.CloseReason==CloseReason.UserClosing) {
            e.Cancel=true; Hide(); return;
        }
        closed=true; lifetime.Cancel();
        statusTick.Stop(); deviceChange.Stop(); settle.Stop();
        tray.Visible=false;
        base.OnFormClosing(e);
    }
    protected override void Dispose(bool disposing)
    {
        if (disposing && !lifetime.IsCancellationRequested) {closed=true;CancelPulse();lifetime.Cancel();}
        if (disposing) {
            tray.Dispose(); trayIcon?.Dispose(); trayIcon=null;
            statusTick.Dispose(); deviceChange.Dispose(); settle.Dispose(); widget.Dispose(); menu.Dispose();
        }
        base.Dispose(disposing);
    }
}
