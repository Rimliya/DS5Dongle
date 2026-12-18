// SPDX-License-Identifier: MIT
using System.Runtime.InteropServices;

[assembly: DefaultDllImportSearchPaths(DllImportSearchPath.System32)]

namespace DS5Dongle;

internal static class Program
{
    internal const string Name = "DS5Dongle 控制台";
    internal static readonly string DataFolder = Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "DS5Dongle-GIP");
    [DllImport("user32.dll", CharSet=CharSet.Unicode)]
    static extern uint RegisterWindowMessage(string name);
    [DllImport("user32.dll")]
    static extern bool PostMessage(nint hwnd,uint message,nint wparam,nint lparam);
    internal static readonly uint ShowMessage = RegisterWindowMessage("DS5Dongle-GIP.Show.6D3AF178");

    [STAThread]
    static void Main()
    {
        ApplicationConfiguration.Initialize();
        using var instance=new Mutex(true,@"Local\DS5Dongle-GIP.6D3AF178",out bool first);
        if (!first) { if (ShowMessage!=0) PostMessage(0xffff,ShowMessage,0,0); return; }
        try {
            Directory.CreateDirectory(DataFolder);
            using var main=new MainForm(DataFolder);
            Application.Run(main);
        }
        catch (Exception e) {
            MessageBox.Show("启动失败，请检查 WebView2 和 .NET 10 桌面运行时。\n"+e.Message,Name,
                MessageBoxButtons.OK,MessageBoxIcon.Warning);
        }
    }
}
