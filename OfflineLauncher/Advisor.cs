using System;
using System.Diagnostics;
using System.Globalization;
using System.IO.MemoryMappedFiles;
using System.Linq;
using System.Threading;

// Shared layout in BotPolicy/advisor_host.inc. No waits in the server's tick.
internal sealed class Advisor : IDisposable {
    readonly MemoryMappedFile file;
    readonly MemoryMappedViewAccessor box;
    readonly Thread worker;
    readonly bool gpu, balance;
    volatile bool stopping;
    volatile string backend;
    int serial,round,lastA,lastB;
    string map;
    public string Status {
        get {
            int n=box.ReadInt32(32);
            return backend+(n>0?"  ·  队伍 "+box.ReadInt32(36)+" 增强 "+n+" 人":"");
        }
    }
    internal string Diagnostics {
        get {return Status+" intensity="+box.ReadInt32(40)+"% used="+box.ReadInt32(44)+
            " changed="+box.ReadInt32(48)+" moves="+box.ReadInt32(52)+" req="+box.ReadInt32(24)+" ack="+box.ReadInt32(28);}
    }
    public Advisor(int pid,int inference,bool enable){
        balance=enable;gpu=inference==3;
        backend=inference==0?"规则":gpu?"GPU 初始化":"CPU";
        file=MemoryMappedFile.CreateNew(@"Local\BF4Coach1_"+pid,4096);
        try {
            box=file.CreateViewAccessor();
            if(inference!=0){
                worker=new Thread(Work){Name="BF4 tactical policy",IsBackground=true};
                worker.Start();
            }
        }catch{if(box!=null)box.Dispose();file.Dispose();throw;}
    }
    static bool Tickets(string text,out int tickets){
        decimal value;
        tickets=0;
        if(!decimal.TryParse(text,NumberStyles.AllowDecimalPoint,CultureInfo.InvariantCulture,out value) ||
           value<=0 || value>100000)return false;
        tickets=(int)Math.Ceiling(value);
        return true;
    }
    internal static bool ReadScore(string[] info,out int a,out int b){
        a=b=0;
        return info!=null && info.Length>11 && info[0]=="OK" && info[4]==BattleMap.Conquest &&
            info[8]=="2" && info.Contains("IN_GAME") && Tickets(info[9],out a) && Tickets(info[10],out b);
    }
    // Shared word at offset 56. Zero is also what older launchers publish.
    internal static int FireMode(string[] reply){
        if(reply==null || reply.Length!=2 || reply[0]!="OK")return 0;
        if(String.Equals(reply[1],"true",StringComparison.OrdinalIgnoreCase))return 1;
        if(String.Equals(reply[1],"false",StringComparison.OrdinalIgnoreCase))return 2;
        return 0;
    }
    // One short-lived request, independent of balance and inference.
    public void ReserveSeat(int team){
        if(team<0 || team>2)throw new ArgumentOutOfRangeException("team");
        box.Write(60,team==0?0:(Environment.TickCount & ~3) | team);
    }
    // The previous 256-float inference result ends at byte 3135. Keep the
    // roster and its timestamp under the same publication counter as scores.
    void WriteCommanders(CommanderSeats seats){
        box.Write(3136,seats.Mask);
        box.Write(3140,seats.Mask==0?0:Environment.TickCount);
        box.Write(3144,seats.First);
        box.Write(3148,seats.Second);
    }
    public void ObserveRoster(CommanderSeats seats){
        box.Write(0,++serial);
        Thread.MemoryBarrier();
        WriteCommanders(seats);
        Thread.MemoryBarrier();
        box.Write(0,++serial);
    }
    public void Observe(string[] info,string[] fire=null,CommanderSeats? seats=null){
        int a,b;
        bool valid=ReadScore(info,out a,out b),roundChanged=false;
        if(valid){
            string key=info[5]+"/"+info[6];
            roundChanged=key!=map || (a>lastA+30 && b>lastB+30);
            if(roundChanged)round++;
            map=key;lastA=a;lastB=b;
        }else map=null;
        box.Write(0,++serial);
        Thread.MemoryBarrier();
        box.Write(4,Environment.TickCount);
        box.Write(8,valid?round:0);
        box.Write(12,valid && balance?a:0);
        box.Write(16,valid && balance?b:0);
        box.Write(20,worker==null?0:1);
        box.Write(56,valid?FireMode(fire):0);
        // Unattended tests read rosters separately. A score read alone must
        // not renew stale roster data, especially across a round boundary.
        if(valid && seats.HasValue)WriteCommanders(seats.Value);
        else if(!valid || roundChanged)WriteCommanders(default(CommanderSeats));
        Thread.MemoryBarrier();
        box.Write(0,++serial);
    }
    void Work(){
        CudaPolicy cuda=null;
        try{
            if(gpu){
                try{cuda=new CudaPolicy();backend="GPU";}
                catch(Exception){backend="CPU 回退";}
            }
            var x=new float[512];var y=new float[256];
            var timer=new Stopwatch();
#if BP_TRIAL_INPUTS
            using(var recorder=new TrialInputs())
#endif
            while(!stopping){
                Thread.Sleep(20);
                int request=box.ReadInt32(24);
                if(request==0 || (request&1)!=0 || request==box.ReadInt32(28))continue;
                Thread.MemoryBarrier();
                box.ReadArray(64,x,0,x.Length);
                Thread.MemoryBarrier();
                if(request!=box.ReadInt32(24))continue;
                if(cuda!=null){
                    timer.Restart();
                    try{cuda.Run(x,y);}
                    catch(Exception){cuda.Dispose();cuda=null;}
                    if(cuda!=null && timer.ElapsedMilliseconds>80){cuda.Dispose();cuda=null;}
                    if(cuda==null)backend="CPU 回退";
                }
                if(cuda==null)Policy.Run(x,y);
                if(request!=box.ReadInt32(24))continue;
                box.WriteArray(2112,y,0,y.Length);
                Thread.MemoryBarrier();
                box.Write(28,request);
#if BP_TRIAL_INPUTS
                recorder.Append(x);
#endif
            }
        }catch(Exception){
            backend="规则回退";
            while(!stopping)Thread.Sleep(50);
        }
        finally{
            if(cuda!=null)cuda.Dispose();
            box.Dispose();file.Dispose();
        }
    }
    public void Dispose(){
        stopping=true;
        if(worker!=null)worker.Join(250);
        else {box.Dispose();file.Dispose();}
    }
}
