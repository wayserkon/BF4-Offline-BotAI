using System;
using System.Diagnostics;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;

internal static class Client
{
    delegate bool EnumCallback(IntPtr h, IntPtr data);
    [DllImport("user32.dll")] static extern bool EnumWindows(EnumCallback callback, IntPtr data);
    [DllImport("user32.dll")] static extern bool EnumChildWindows(IntPtr h,EnumCallback callback,IntPtr data);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out int pid);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll")] static extern IntPtr GetDlgItem(IntPtr h, int id);
    [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] static extern bool IsWindowEnabled(IntPtr h);
    [DllImport("user32.dll")] static extern bool ShowWindow(IntPtr h, int cmd);
    [DllImport("user32.dll")] static extern bool SetForegroundWindow(IntPtr h);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern bool PostMessage(IntPtr h, int msg, IntPtr w, IntPtr l);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern IntPtr SendMessageTimeout(IntPtr h, int msg, IntPtr w, string l, uint flags, uint ms, out IntPtr result);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern IntPtr SendMessageTimeout(IntPtr h, int msg, IntPtr w, StringBuilder l, uint flags, uint ms, out IntPtr result);
    public static bool Valid(string s) { return Regex.IsMatch(s, @"\A[\p{L}0-9_-]{3,16}\z"); }
    static string ClassOf(IntPtr h) {
        var s=new StringBuilder(160); GetClassName(h,s,s.Capacity); return s.ToString();
    }
    static IntPtr Find(int pid) {
        IntPtr found=IntPtr.Zero;
        EnumWindows(delegate(IntPtr h,IntPtr param) {
            int id; GetWindowThreadProcessId(h,out id);
            if (id!=pid || !ClassOf(h).StartsWith("BF4LauncherWindow_",StringComparison.Ordinal)) return true;
            found=h; return false;
        },IntPtr.Zero);
        return found;
    }
    static string Read(IntPtr h) {
        var b=new StringBuilder(128); IntPtr r;
        SendMessageTimeout(h,13,(IntPtr)b.Capacity,b,2,1500,out r); return b.ToString();
    }
    static bool Fill(IntPtr h,string s) {
        IntPtr r;
        return ClassOf(h)=="Edit" && SendMessageTimeout(h,12,IntPtr.Zero,s,2,1500,out r)!=IntPtr.Zero && Read(h)==s;
    }
    internal static bool Compatible(string json) {
        return Regex.IsMatch(json,@"^\s*\{[^{}]*""build""\s*:\s*(?:""179857""|179857)\s*[,}]",RegexOptions.CultureInvariant);
    }
    static void CheckVersionDialog(int pid) {
        EnumWindows(delegate(IntPtr h,IntPtr data){
            int id;GetWindowThreadProcessId(h,out id);
            if(id!=pid || ClassOf(h)!="#32770" || !IsWindowVisible(h))return true;
            string title=Read(h);
            if(title!="游戏版本提醒" && !Regex.IsMatch(title,"^(Game )?Version (Warning|Reminder|Notice)$",RegexOptions.IgnoreCase))return true;
            bool version=false;
            EnumChildWindows(h,delegate(IntPtr c,IntPtr p){
                if(ClassOf(c)=="Static" && Read(c).Contains("179547")) version=true;
                return true;
            },IntPtr.Zero);
            var ok=GetDlgItem(h,1);
            if(ok==IntPtr.Zero)ok=GetDlgItem(h,6); // The current launcher uses Yes/No (IDYES=6).
            if(version && ClassOf(ok)=="Button" && IsWindowEnabled(ok))
                PostMessage(ok,0xF5,IntPtr.Zero,IntPtr.Zero);
            return true;
        },IntPtr.Zero);
    }
    // The login helper stays with its own parent to handle late Battlelog launches.
    public static int Launch(string name,bool probe,bool web=false,int parentId=0) {
        if (!Valid(name)) return 2;
        string dir=AppDomain.CurrentDomain.BaseDirectory;
        string path=Path.Combine(dir,"BF4Launcher.exe");
        Process login=null;
        foreach (var p in Process.GetProcessesByName("BF4Launcher")) {
            if (String.Equals(p.MainModule.FileName,path,StringComparison.OrdinalIgnoreCase)) {login=p;break;}
        }
        bool owned=login==null;
        bool compatible=false;
        try { compatible=Compatible(File.ReadAllText(Path.Combine(dir,"version.json"))); }catch(IOException){}
        if (owned) {
            login=Process.Start(new ProcessStartInfo(path){WorkingDirectory=dir,UseShellExecute=true,
                WindowStyle=ProcessWindowStyle.Hidden});
        }
        IntPtr h=IntPtr.Zero;
        for(int i=0;i<300 && !login.HasExited;i++) {
            if(compatible)CheckVersionDialog(login.Id);
            h=Find(login.Id);
            if(h!=IntPtr.Zero && GetDlgItem(h,103)!=IntPtr.Zero && IsWindowEnabled(h)) break;
            Thread.Sleep(100);
        }
        if(h==IntPtr.Zero || login.HasExited) return 3;
        if(probe && IsWindowVisible(h)) return 4;
        bool fallback=true;
        try {
            Thread.Sleep(450);
            IntPtr play=GetDlgItem(h,web?105:103);
            string label=web ? @"^(登录\s*Battlelog|Log\s*in\s*(to\s*)?Battlelog)$" : "^(启动游戏|Launch game|Start game)$";
            if(!IsWindowEnabled(h) || ClassOf(play)!="Button" || !IsWindowEnabled(play)
               || !Regex.IsMatch(Read(play),label,RegexOptions.IgnoreCase)) return 5;
            if(!Fill(GetDlgItem(h,101),"127.0.0.1") || !Fill(GetDlgItem(h,102),name)) return 6;
            if(!probe && !PostMessage(play,0xF5,IntPtr.Zero,IntPtr.Zero)) return 7;
            fallback=false;
            if(!probe && parentId>0) {
                using(var parent=Process.GetProcessById(parentId))
                using(var sprint=new AutoSprint())
                using(var stop=EventWaitHandle.OpenExisting(@"Local\BF4Stop"+parentId)) {
                    var elapsed=Stopwatch.StartNew();
                    long next=0;
                    while(!stop.WaitOne(Math.Min(sprint.Poll(),elapsed.Elapsed.TotalSeconds<12?45:350))) {
                        if(elapsed.ElapsedMilliseconds<next)continue;
                        if(parent.HasExited)break;
                        next=elapsed.ElapsedMilliseconds+(elapsed.Elapsed.TotalSeconds<12?45:300);
                        // Keep the input helper alive when the login window closes first.
                        if(login.HasExited) {
                            if(elapsed.Elapsed.TotalSeconds>22 && !LocalMatch.Playing())break;
                            continue;
                        }
                        if(compatible) CheckVersionDialog(login.Id);
                        if(!web && elapsed.Elapsed.TotalSeconds>22 && !LocalMatch.Playing()) {
                            ShowWindow(h,9);elapsed.Restart();next=0;
                        }
                    }
                    if(owned && !login.HasExited && !LocalMatch.Playing())PostMessage(h,16,IntPtr.Zero,IntPtr.Zero);
                }
            }
            return 0;
        } finally {
            if(probe) {PostMessage(h,16,IntPtr.Zero,IntPtr.Zero); login.WaitForExit(3500);}
            else if(fallback) {ShowWindow(h,9);SetForegroundWindow(h);}
        }
    }
}
