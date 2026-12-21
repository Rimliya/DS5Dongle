// SPDX-License-Identifier: MIT
using System.Text;
using DS5Dongle;

namespace DS5Profiles;

internal static class Program
{
    const string Usage="""
        DS5Profiles · Pico 2 W · M2 R4 / M3 / M4
        不接设备也可使用
          fields                              查看所有字段与范围
          new 名称 文件.json [字段=值 ...]     新建独立配置文件
          show 文件.json                       校验并预览单个档位
          watch 规则.json --dry-run            检查当前游戏匹配，不访问设备
        设备操作，档位为 1 到 4
          status                               原生或 Xbox 状态与震动诊断
          read 档位                            查看 RAM 档位
          meter                                对比原始与校准后的摇杆输入
          calibrate 档位 [--apply] [--save]     静止采样，默认只预览
          select 档位                          临时选档
          edit 档位 字段=值 ... [--save]        修改 RAM 档位
          copy 源档 目标档 [--save]             复制一个档位
          reset 档位 [--save]                  恢复出厂参数
          revert 档位                          从闪存恢复到 RAM
          save 档位                            单独保存此档
          options 启动档 on|off on|off [--save]  快捷键、Xbox 档位灯
          export 档位 文件.json [名称]          导出 RAM 档位
          import 档位 文件.json [--apply] [--save] 导入前预览
          backup 文件.json                     备份四个运行档及选项
          restore 文件.json [--apply]          检查备份，加 --apply 仅恢复 RAM
          watch 规则.json [--allow-xbox]        运行游戏匹配，Ctrl+C 停止
        除 status 外，设备读写要在原生模式。只在明确 save 时擦写。
        新建、备份与导出不覆盖同名文件。例子
          DS5Profiles edit 2 l.source=auto r.source=auto r.gain=25
          DS5Profiles edit 2 gyro.gate=l2 r.effect=weapon r.opposite=25
          DS5Profiles select 2
        """;

    public static int Main(string[] args)
    {
        Console.OutputEncoding=Encoding.UTF8;
        try { return Execute(args); }
        catch (Exception ex) {
            Console.Error.WriteLine("操作未完成 · "+ex.Message);
            return 1;
        }
    }
    static int Number(string s)=>int.TryParse(s,out int n) ? Tuning.Slot(n)+1 : throw new ArgumentException("档位应为 1 至 4");
    static int On(string s)=>s switch { "on"=>1,"off"=>0,_=>throw new ArgumentException("请填 on 或 off") };
    static Endpoint Find()=>Endpoint.Detect() ?? throw new IOException("未检测到接收器");
    static int Execute(string[] args)
    {
        if (args is [] or ["help"] or ["--help"] or ["-h"]) {Console.WriteLine(Usage);return 0;}
        var flags=args.Where(s=>s.StartsWith("--",StringComparison.Ordinal)).ToArray();
        string[] a=args.Where(s=>!s.StartsWith("--",StringComparison.Ordinal)).ToArray();
        if (a.Length==0 || flags.Distinct().Count()!=flags.Length) throw new ArgumentException("命令或选项重复");
        bool save=flags.Contains("--save"), apply=flags.Contains("--apply");
        foreach (var f in flags) {
            bool valid=f switch {
                "--save"=>a[0] is "edit" or "options" or "reset" or "copy" ||
                       (apply && a[0] is "calibrate" or "import"),
                "--apply"=>a[0] is "import" or "restore" or "calibrate",
                "--allow-xbox" or "--dry-run"=>a[0]=="watch" && flags.Length==1,
                _=>false
            };
            if (!valid) throw new ArgumentException("不适用的选项 "+f+"，导入和校准要先指定 --apply 才能 --save");
        }
        byte[]? preset=null;
        Backup? bank=null;
        switch (a) {
            case ["fields"]:
                foreach (var f in Tuning.Fields) Console.WriteLine($"{f.Name,-16} {f.Range}");
                return 0;
            case ["new",var title,var file,..var edits]:
                var data=Tuning.Edit(Tuning.Default(1),edits);
                Files.Write(file,Tuning.Export(data,title));
                Console.WriteLine(Tuning.Describe(data));
                return 0;
            case ["show",var path]:
                var p=Files.Read<Preset>(path);
                Console.WriteLine(p.Name+"\n"+Tuning.Describe(Tuning.Import(p)));
                return 0;
            case ["watch",var rules]:
                Watch.Run(Files.Read<Rules>(rules),flags.Contains("--dry-run"),flags.Contains("--allow-xbox"));
                return 0;
            case ["import",var target,var source]:
                Number(target);
                preset=Tuning.Import(Files.Read<Preset>(source));
                Console.WriteLine(Tuning.Describe(preset));
                if (!apply) {Console.WriteLine("仅预览，未访问设备");return 0;}
                break;
            case ["restore",var all]:
                bank=Files.Read<Backup>(all);
                var decoded=Tuning.Import(bank);
                Console.WriteLine($"当前 {bank.Active} · 启动 {bank.Boot} · 快捷键 {bank.Shortcuts} · 档位灯 {bank.Colors}");
                for (int i=0;i<4;++i) Console.WriteLine($"档位 {i+1}\n{Tuning.Describe(decoded[i])}");
                if (!apply) {Console.WriteLine("仅预览，未访问设备");return 0;}
                break;
            case ["status"]: Inspect.Status(Find()); return 0;
            case ["meter"] or ["backup",_] or ["options",_,_,_] or ["copy",_,_] or
                 ["read" or "save" or "select" or "revert" or "calibrate" or "reset",_] or
                 ["export",_,_] or ["export",_,_,_] or ["edit",_,_,..]: break;
            default: throw new ArgumentException("命令或参数数量有误，运行 DS5Profiles help 查看用法");
        }
        using var conn=new Native(Find(),true);
        var s=new Session(conn);
        if (a[0]=="meter") {Inspect.Measure(s,s.State.Active,false);return 0;}
        if (a[0]=="backup") {Files.Write(a[1],s.Backup());Console.WriteLine("已备份运行档及选项");return 0;}
        if (a[0]=="restore") {
            try {s.Restore(bank!);}
            catch (Exception ex) {throw new IOException("恢复中断，部分档位可能已临时应用，请重新读取。"+ex.Message,ex);}
            Console.WriteLine("四个档位已读回，临时恢复完成。未写闪存。");
            return 0;
        }
        int num=Number(a[1]);
        switch (a[0]) {
            case "read":
                Console.WriteLine($"档位 {num} · 当前生效 {s.State.Active}");
                Console.WriteLine(Tuning.Describe(s.Get(num)));
                return 0;
            case "export":
                Files.Write(a[2],Tuning.Export(s.Get(num),a.Length==4 ? a[3] : $"Slot {num}"));
                Console.WriteLine("已导出档位 "+num);
                return 0;
            case "select":
                s.Select(num);
                Console.WriteLine($"已临时选择档位 {s.State.Active}");
                return 0;
            case "options":
                s.Options(num,On(a[2])|On(a[3])<<1,save);
                Console.WriteLine($"启动档 {num} · 快捷键 {a[2]} · 档位灯 {a[3]} · "+(save ? "已保存" : "临时应用，未保存的启动档不会在上电时生效"));
                return 0;
            case "revert":s.Revert(num);break;
            case "save":s.Save(num);save=true;break;
            case "calibrate":
                var trim=Inspect.Measure(s,num,true);
                Console.WriteLine(Tuning.Describe(trim));
                if (!apply) {Console.WriteLine("仅预览，不改档位");return 0;}
                s.Edit(num,trim,save);
                break;
            case "edit":s.Edit(num,Tuning.Edit(s.Get(num),a[2..]),save);break;
            case "reset":s.Edit(num,Tuning.Default(num),save);break;
            case "copy":
                var original=s.Get(num);
                num=Number(a[2]);
                s.Edit(num,original,save);
                break;
            case "import":s.Edit(num,preset!,save);break;
        }
        Console.WriteLine($"档位 {num} · 当前生效 {s.State.Active} · "+(save ? "已核对闪存" : "仅临时应用"));
        Console.WriteLine(Tuning.Describe(s.Get(num)));
        return 0;
    }
}
