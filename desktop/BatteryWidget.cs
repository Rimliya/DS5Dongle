// SPDX-License-Identifier: MIT
using System.Drawing.Drawing2D;
using System.Runtime.InteropServices;

namespace DS5Dongle;

internal sealed class BatteryWidget : Form
{
    static readonly Color Blue = Color.FromArgb(98,212,255), Green = Color.FromArgb(82,233,143),
        Muted = Color.FromArgb(169,182,200), Warning = Color.FromArgb(255,173,96);
    DeviceState status = DeviceState.Missing();
    bool placed;
    readonly Action open;
    Point? origin;
    Point from;

    [DllImport("user32.dll")] static extern bool DestroyIcon(nint icon);

    public BatteryWidget(Action open)
    {
        this.open=open;
        FormBorderStyle=FormBorderStyle.None;
        Text="DS5Dongle 电量";
        StartPosition=FormStartPosition.Manual;
        ShowInTaskbar=false;
        AutoScaleMode=AutoScaleMode.None;
        TopMost=true;
        BackColor=Color.FromArgb(18,21,30);
        DoubleBuffered=true;
        KeyPreview=true;
        AccessibleName="手柄电量与连接状态";
        MouseDoubleClick+=(_,_)=>open();
        KeyDown+=(_,e)=>{ if(e.KeyCode==Keys.Escape) Hide(); else if(e.KeyCode==Keys.Enter) open(); };
        DpiChanged+=(_,e)=>SizeForDpi(e.DeviceDpiNew);
        SizeForDpi(DeviceDpi);
    }
    protected override bool ShowWithoutActivation => true;
    void SizeForDpi(int dpi) => ClientSize=new(312*dpi/96,148*dpi/96);
    protected override void OnShown(EventArgs e)
    {
        base.OnShown(e);
        SizeForDpi(DeviceDpi);
        Place();
    }
    public void Place()
    {
        if (placed && Screen.AllScreens.Any(s=>s.WorkingArea.Contains(Bounds))) return;
        var area=Screen.FromPoint(Cursor.Position).WorkingArea;
        Location=new Point(area.Right-Width-16,area.Bottom-Height-16);
        placed=true;
    }
    public void Present(DeviceState value)
    {
        if (status==value) return;
        status=value;
        AccessibleDescription=value.Summary;
        if (Visible) Invalidate();
    }
    static Color Accent(DeviceState value) => !value.Connected ? Muted :
        value.Battery.Low || value.Battery.State>=10 ? Warning : value.Mode=="xbox" ? Green : Blue;

    public static Icon TrayIcon(DeviceState state)
    {
        using var image=new Bitmap(64,64);
        using var g=Graphics.FromImage(image);
        g.SmoothingMode=SmoothingMode.AntiAlias;
        g.TextRenderingHint=System.Drawing.Text.TextRenderingHint.AntiAliasGridFit;
        var accent=Accent(state);
        using var dark=new SolidBrush(Color.FromArgb(14,19,29));
        using var brush=new SolidBrush(accent);
        using var panel=Rounded(0,0,64,64,13);
        g.FillPath(dark,panel);
        string text=!state.Connected?"–":state.Battery.Level?.ToString()??(state.Mode=="xbox"?"X":"?");
        using var font=new Font("Segoe UI",text.Length==3?31:43,FontStyle.Bold,GraphicsUnit.Pixel);
        using var center=new StringFormat(StringFormat.GenericTypographic) {
            Alignment=StringAlignment.Center,LineAlignment=StringAlignment.Center,
            FormatFlags=StringFormatFlags.NoWrap|StringFormatFlags.NoClip
        };
        g.DrawString(text,font,brush,new PointF(32,25),center);
        using var track=new SolidBrush(Color.FromArgb(70,88,105));
        g.FillRectangle(track,8,52,48,6);
        if (state.Battery.Level is int n) g.FillRectangle(brush,8,52,n*48/100f,6);
        if (state.Battery.State==1) g.FillEllipse(Brushes.White,52,3,9,9);
        nint icon=image.GetHicon();
        try { using var borrowed=Icon.FromHandle(icon); return (Icon)borrowed.Clone(); }
        finally { DestroyIcon(icon); }
    }
    static GraphicsPath Rounded(float x,float y,float width,float height,float radius)
    {
        var p=new GraphicsPath();
        var d=radius*2;
        p.AddArc(x,y,d,d,180,90); p.AddArc(x+width-d,y,d,d,270,90);
        p.AddArc(x+width-d,y+height-d,d,d,0,90); p.AddArc(x,y+height-d,d,d,90,90);
        p.CloseFigure();
        return p;
    }
    protected override void OnPaint(PaintEventArgs e)
    {
        base.OnPaint(e);
        var g=e.Graphics;
        float scale=DeviceDpi/96f;
        g.ScaleTransform(scale,scale);
        g.SmoothingMode=SmoothingMode.AntiAlias;
        g.TextRenderingHint=System.Drawing.Text.TextRenderingHint.ClearTypeGridFit;
        using var edge=new Pen(Color.FromArgb(54,65,83));
        g.DrawRectangle(edge,.5f,.5f,311,147);
        var ink=Accent(status);
        using var dot=new SolidBrush(ink);
        using var muted=new SolidBrush(Muted);
        using var normal=new Font("Microsoft YaHei UI",12,FontStyle.Regular,GraphicsUnit.Pixel);
        using var label=new Font("Microsoft YaHei UI",14,FontStyle.Bold,GraphicsUnit.Pixel);
        using var large=new Font("Segoe UI",30,FontStyle.Bold,GraphicsUnit.Pixel);
        g.FillEllipse(dot,19,21,8,8);
        g.DrawString(status.Connected?"手柄已连接":"手柄已断开",label,Brushes.White,33,14);
        g.DrawString(status.ModeName,normal,muted,148,17);
        using var cross=new Pen(Muted,1.6f);
        g.DrawLine(cross,281,19,291,29);
        g.DrawLine(cross,281,29,291,19);
        var level=status.Battery.Level;
        g.DrawString(level.HasValue?$"{level}%":"—",large,dot,15,44);
        using var track=new SolidBrush(Color.FromArgb(53,64,83));
        for(int i=0;i<10;++i) {
            using var segment=Rounded(114+i*18,53,14,24,3);
            g.FillPath(level.HasValue && level.Value>i*10 ? dot : track,segment);
        }
        g.DrawLine(edge,18,98,294,98);
        string desc=status.Issue!=null?"请在控制台检查设备":
            status.Connected && status.Battery.State==0?"电池供电 · 约 10% 一档":
            status.Connected && status.Mode=="xbox" && status.Battery==default?
                "需 R3 读取 Xbox 电量":status.Caption;
        g.DrawString(desc,normal,muted,16,113);
        g.DrawString("打开控制台  ›",normal,dot,214,113);
    }
    protected override void OnMouseDown(MouseEventArgs e)
    {
        base.OnMouseDown(e);
        if (e.Button!=MouseButtons.Left) return;
        int x=e.X*96/DeviceDpi,y=e.Y*96/DeviceDpi;
        if (x>=266 && y<44) { Hide(); return; }
        if (x>=200 && y>=98) { open(); return; }
        origin=Cursor.Position; from=Location; Capture=true;
    }
    protected override void OnMouseMove(MouseEventArgs e)
    {
        base.OnMouseMove(e);
        if (origin is not Point start || !Capture) return;
        var cursor=Cursor.Position;
        var area=Screen.FromPoint(cursor).WorkingArea;
        Location=new Point(Math.Clamp(from.X+cursor.X-start.X,area.Left,Math.Max(area.Left,area.Right-Width)),
            Math.Clamp(from.Y+cursor.Y-start.Y,area.Top,Math.Max(area.Top,area.Bottom-Height)));
    }
    protected override void OnMouseUp(MouseEventArgs e)
    {
        base.OnMouseUp(e); origin=null; Capture=false;
    }
    protected override void OnFormClosing(FormClosingEventArgs e)
    {
        if (e.CloseReason==CloseReason.UserClosing) { e.Cancel=true; Hide(); }
        base.OnFormClosing(e);
    }
}
