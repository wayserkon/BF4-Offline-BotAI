using System;
using System.IO;
using System.Threading;
using System.Diagnostics;
using System.Linq;

#if BP_TRIAL_INPUTS
// Only compiled by Series.ps1 -Sample in the disposable test executable.
// No names, roster IDs, coordinates, timings or player data.
internal sealed class TrialInputs : IDisposable {
    readonly FileStream output;
    readonly byte[] block=new byte[2048];
    public TrialInputs(){
        output=new FileStream(Environment.GetEnvironmentVariable("BF4_TRIAL_INPUTS"),
            FileMode.CreateNew,FileAccess.Write,FileShare.Read,65536);
    }
    public void Append(float[] x){
        int used=0;
        for(int i=0;i<64;i++){
            if(!(x[i*8]>0 && x[i*8]<=1))continue;
            Buffer.BlockCopy(x,i*32,block,used,32);
            used+=32;
        }
        if(used>0)output.Write(block,0,used);
    }
    public void Dispose(){output.Dispose();}
}
#endif

// Console-only trial. Never save roster names or change player preferences.
internal static class MatchEval {
    // Only numbered bots from the local scripted roster. Never persist a player name.
    static uint RosterKey(string s){
        uint h=2166136261u;
        foreach(char c in s)h=unchecked((h^(uint)c)*16777619u);
        return h;
    }
    static int Main(string[] args){
        int count,seconds;
        int limit=0;
        bool report=args.Length>=5 && args[4]=="round-report";
        bool compare=args.Length==7 && (args[5]=="on" || args[5]=="off") &&
            int.TryParse(args[6],out limit) && limit>=1 && limit<=16;
        if(!(args.Length==4 || (args.Length==5 && report) || (compare && (report || args[4]=="no-report"))) ||
           !int.TryParse(args[1],out count) || count<2 || count>LocalMatch.Slots || (count%2!=0 && args[0]!="profile") ||
           !int.TryParse(args[2],out seconds) || seconds<15 || seconds>3600 ||
           !new[]{"stock","rules","policy","gpu","balanced","profile"}.Contains(args[0]))return 2;
        bool profile=args[0]=="profile";
        if(LocalMatch.Playing() || LocalMatch.Running("BF4OfflinePad") || LocalMatch.Running("bf4_Server_Final"))return 3;
        var map=BattleMap.FromKey(args[3]+" ConquestLarge0");
        if(map==null)return 2;
        bool tactical=args[0]!="stock";
        string path=Path.Combine(AppDomain.CurrentDomain.BaseDirectory,@"OfflineAI\BotMod\botcount_25205.txt");
        byte[] old=tactical?File.ReadAllBytes(path):null;
        try{
            using(var room=new LocalMatch{Trial=true,TrialMedicLimit=limit,NativeMedics=compare && args[5]=="on"}){
                room.Start(count,map,true,false,tactical,
                           args[0]=="rules"?0:args[0]=="gpu" || profile?3:1,args[0]=="balanced" || profile);
                var timer=new Stopwatch();int next=0,probe=0;
                string scores=Environment.GetEnvironmentVariable("BF4_TRIAL_SCORES");
                Console.WriteLine("mode,map,sec,n1,n2,k1,k2,d1,d2,kills_per_min,parity");
                while(true){
                    Thread.Sleep(500);
                    // A local test must yield the server when the player returns.
                    if(LocalMatch.Playing() || LocalMatch.Running("BF4OfflinePad") ||
                       File.Exists(Environment.GetEnvironmentVariable("BF4_TRIAL_STOP")))return 3;
                    room.Poll();
                    if(!room.Ready)continue;
                    if(!timer.IsRunning){
                        if(profile){
                            // The mod reads this once on the server thread. Never overwrite another command.
                            string cmd=Path.Combine(AppDomain.CurrentDomain.BaseDirectory,@"OfflineAI\Server\BotMod_25205.cmd");
                            string tmp=cmd+"."+Guid.NewGuid().ToString("N");
                            try{
                                File.WriteAllText(tmp,"perf 1\r\n",System.Text.Encoding.ASCII);
                                File.Move(tmp,cmd);
                            }finally{File.Delete(tmp);}
                        }
                        timer.Start();
                    }
                    int t=(int)timer.Elapsed.TotalSeconds;
                    if(t<next && t<seconds && (string.IsNullOrEmpty(scores)||t<probe))continue;
                    string[] r=room.TrialRoster();
                    uint clock=unchecked((uint)Environment.TickCount);
                    int fields=int.Parse(r[1]), players=int.Parse(r[2+fields]);
                    int team=Array.IndexOf(r,"teamId",2,fields)-2;
                    int kill=Array.IndexOf(r,"kills",2,fields)-2;
                    int death=Array.IndexOf(r,"deaths",2,fields)-2;
                    int name=Array.IndexOf(r,"name",2,fields)-2;
                    if(team<0 || kill<0 || death<0 || players<0 || players>64 ||
                       r.Length<3+fields*(players+1))throw new IOException("Roster format");
                    int[] n=new int[3],k=new int[3],d=new int[3];
                    var sample=new System.Text.StringBuilder();
                    for(int j=0;j<players;j++){
                        int pos=3+fields+j*fields,side=int.Parse(r[pos+team]);
                        if(side<1 || side>2)continue;
                        n[side]++;k[side]+=int.Parse(r[pos+kill]);d[side]+=int.Parse(r[pos+death]);
                        if(!string.IsNullOrEmpty(scores) && name>=0 && r[pos+name].StartsWith("[BOT] ",StringComparison.Ordinal)){
                            sample.AppendFormat("{0},{1},{2},{3},{4}\n",clock,RosterKey(r[pos+name]),side,r[pos+kill],r[pos+death]);
                        }
                    }
                    if(!string.IsNullOrEmpty(scores)){
                        if(sample.Length==0 && players>=count)throw new IOException("No numbered bots in scoreboard");
                        File.AppendAllText(scores,sample.ToString());probe=t+1;
                    }
                    if(t<next && t<seconds)continue;
                    int sum=k[1]+k[2];
                    Console.WriteLine(string.Format(System.Globalization.CultureInfo.InvariantCulture,
                        "{0},{1},{2},{3},{4},{5},{6},{7},{8},{9:F2},{10:F3}",args[0],args[3],
                        t,n[1],n[2],k[1],k[2],d[1],d[2],60.0*sum/Math.Max(t,1),
                        sum==0?0:2.0*Math.Min(k[1],k[2])/sum));
                    next=t+15;
                    if(t>=seconds){
                        Console.Error.WriteLine(room.Diagnostics);
                        if(report && tactical && players==count && name>=0 &&
                           Enumerable.Range(0,players).All(j=>r[3+fields+j*fields+name].StartsWith("[BOT] ",StringComparison.Ordinal))){
                            room.FinishTrialRound();
                            for(int wait=0;wait<24;wait++){
                                if(LocalMatch.Playing() || LocalMatch.Running("BF4OfflinePad") ||
                                   File.Exists(Environment.GetEnvironmentVariable("BF4_TRIAL_STOP")))return 3;
                                Thread.Sleep(250);
                            }
                        }
                        return n[1]+n[2]==count && Math.Abs(n[1]-n[2])<=1?0:4;
                    }
                }
            }
        }catch(Exception e){Console.Error.WriteLine(e.Message);return 1;}
        finally{
            if(old!=null && !LocalMatch.Running("bf4_Server_Final") && File.Exists(path) &&
               File.ReadAllText(path).Trim()==count.ToString())File.WriteAllBytes(path,old);
        }
    }
}
