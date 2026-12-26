using System;
using System.IO;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Threading;

internal sealed class AutoSprint : IDisposable
{
    internal static readonly string Preferences=Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"BF4Offline","settings.txt");
    internal const int DefaultThreshold=80, MinThreshold=50, MaxThreshold=100;
    internal static int ReadThreshold(string[] lines) {
        int value;
        return lines.Length>4 && Int32.TryParse(lines[4],out value) && value>=MinThreshold &&
            value<=MaxThreshold ? value : DefaultThreshold;
    }
    internal static bool Enabled(string[] lines) {return lines.Length<=3 || lines[3]!="0";}

    // XInput left thumb Y is positive when pushed forward. Use the radial travel
    // for diagonals, but reject sideways motion and backing up.
    internal static bool WantsSprint(int x,int y,int lt,int rt,int threshold,bool held) {
        if(lt>30 || rt>30 || y<=0 || 3L*y*y<(long)x*x)return false;
        long radius=(long)x*x+(long)y*y;
        int percent=threshold-(held?5:0);
        return radius*10000L >= (long)percent*percent*32767*32767;
    }
    [StructLayout(LayoutKind.Sequential)]
    struct State {
        public uint Packet;
        public ushort Buttons;
        public byte LT,RT;
        public short X,Y,RX,RY;
    }
    // The launcher targets x64. INPUT contains a 32-byte union aligned to 8 bytes.
    [StructLayout(LayoutKind.Explicit,Size=40)]
    struct Input {
        [FieldOffset(0)] public uint Type;
        [FieldOffset(10)] public ushort Scan;
        [FieldOffset(12)] public uint Flags;
    }
    [DllImport("xinput1_4.dll")] static extern uint XInputGetState(uint index,out State state);
    [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h,out int pid);
    [DllImport("user32.dll")] static extern short GetAsyncKeyState(int code);
    [DllImport("user32.dll")] static extern uint SendInput(uint count,ref Input input,int size);
    static bool Shift(bool down) {
        var key=new Input{Type=1,Scan=0x2a,Flags=down?8u:10u};
        return SendInput(1,ref key,Marshal.SizeOf(typeof(Input)))==1;
    }
    readonly Stopwatch clock=Stopwatch.StartNew();
    readonly string game=Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"bf4_no_drm.exe");
    bool enabled,held,guardIme=true;
    int threshold,owner;
    IntPtr window;
    uint slot=4;
    long reload,nextScan;
    int imeBusy;
    volatile bool closed;

    [DllImport("imm32.dll")] static extern IntPtr ImmGetDefaultIMEWnd(IntPtr h);
    [DllImport("user32.dll")] static extern IntPtr GetKeyboardLayout(uint thread);
    [DllImport("user32.dll",EntryPoint="SendMessageTimeoutW")]
    static extern IntPtr SendMessageTimeout(IntPtr h,uint msg,IntPtr command,IntPtr value,
        uint flags,uint timeout,out IntPtr result);
    internal static bool ChineseLayout(IntPtr layout) {
        return (layout.ToInt64() & 0x3ff)==4;
    }
    internal static bool GuardEnabled(string[] lines) {
        return !Array.Exists(lines,s=>String.Equals(s.Trim(),"ime=0",StringComparison.OrdinalIgnoreCase));
    }
    // WM_IME_CONTROL goes to the verified game thread's IME window only.
    // Never synthesize a language-switch key or change the installed layouts.
    internal static bool CloseGameIme(IntPtr gameWindow,int gamePid,bool switched=false) {
        int pid;
        if(gameWindow==IntPtr.Zero || GetForegroundWindow()!=gameWindow)return false;
        uint thread=GetWindowThreadProcessId(gameWindow,out pid);
        if(thread==0 || pid!=gamePid || !ChineseLayout(GetKeyboardLayout(thread)))return false;
        IntPtr ime=ImmGetDefaultIMEWnd(gameWindow),status;
        if(ime==IntPtr.Zero || GetWindowThreadProcessId(ime,out pid)!=thread || pid!=gamePid)return false;
        const uint control=0x283, flags=0x23; // BLOCK | ABORTIFHUNG | ERRORONEXIT
        if(!switched && (SendMessageTimeout(ime,control,new IntPtr(5),IntPtr.Zero,flags,55,out status)==IntPtr.Zero
            || status==IntPtr.Zero))return false;
        if(GetForegroundWindow()!=gameWindow
            || GetWindowThreadProcessId(gameWindow,out pid)!=thread || pid!=gamePid
            || !ChineseLayout(GetKeyboardLayout(thread)))return false;
        return SendMessageTimeout(ime,control,new IntPtr(6),IntPtr.Zero,flags,55,out status)!=IntPtr.Zero;
    }
    bool shiftWasDown;
    void CheckIme(IntPtr target,int pid) {
        // A game taking longer than one frame to answer must not delay XInput.
        bool down=GetAsyncKeyState(0x10)<0;
        bool switched=shiftWasDown && !down;
        if(Interlocked.CompareExchange(ref imeBusy,1,0)!=0)return;
        // On Shift release skip the extra round trip to query open status.
        shiftWasDown=down;
        ThreadPool.QueueUserWorkItem(delegate {
            try {if(!closed)CloseGameIme(target,pid,switched);}
            finally {Interlocked.Exchange(ref imeBusy,0);}
        });
    }

    bool Focused() {
        IntPtr h=GetForegroundWindow();
        int pid;
        if(h==IntPtr.Zero || GetWindowThreadProcessId(h,out pid)==0)return false;
        if(h==window && pid==owner)return true;
        window=IntPtr.Zero;
        try {
            using(var p=Process.GetProcessById(pid)) {
                if(!String.Equals(p.ProcessName,"bf4_no_drm",StringComparison.OrdinalIgnoreCase) ||
                   !String.Equals(p.MainModule.FileName,game,StringComparison.OrdinalIgnoreCase) ||
                   p.MainWindowHandle!=h)return false;
            }
            owner=pid;window=h;return true;
        } catch(ArgumentException){} catch(InvalidOperationException){} catch(System.ComponentModel.Win32Exception){}
        return false;
    }
    void Release() {
        if(held && Shift(false))held=false;
    }
    public int Poll() {
        if(clock.ElapsedMilliseconds>=reload) {
            reload=clock.ElapsedMilliseconds+350;
            try {
                var lines=File.ReadAllLines(Preferences);
                enabled=lines.Length>=3 && Enabled(lines);
                guardIme=GuardEnabled(lines);
                threshold=ReadThreshold(lines);
            } catch(IOException){enabled=false;} catch(UnauthorizedAccessException){enabled=false;}
        }
        if((!guardIme && !enabled) || !Focused()){shiftWasDown=false;Release();return 75;}
        if(guardIme)CheckIme(window,owner);
        int idle=guardIme?12:350;
        if(!enabled){Release();return idle;}
        State pad;
        if(slot>=4) {
            if(clock.ElapsedMilliseconds<nextScan)return idle;
            for(slot=0;slot<4;slot++)if(XInputGetState(slot,out pad)==0)break;
            if(slot>=4){nextScan=clock.ElapsedMilliseconds+350;Release();return idle;}
        }
        if(XInputGetState(slot,out pad)!=0){slot=4;Release();return Math.Min(180,idle);}
        bool requested=WantsSprint(pad.X,pad.Y,pad.LT,pad.RT,threshold,held)
            && GetAsyncKeyState(1)>=0 && GetAsyncKeyState(2)>=0 && GetAsyncKeyState(0x11)>=0
            && GetAsyncKeyState(0x12)>=0 && GetForegroundWindow()==window;
        if(!requested)Release();
        else if(!held && GetAsyncKeyState(0xa0)>=0)held=Shift(true);
        return 12;
    }
    public void Dispose(){closed=true;Release();}
}
