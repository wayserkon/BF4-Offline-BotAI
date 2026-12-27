using System;
using System.IO;
using System.Threading;
using System.Diagnostics;
using System.Linq;

#if BP_TRIAL_KILLS
// Optional, independent loopback observer. Never write packet contents or exception text.
internal sealed class TrialKills : IDisposable {
    const uint Server=0x80000000,Response=0x40000000;
    static readonly string[] Knives=("KNIFE KNIFEBOOT KNIFEBOWIE KNIFECARBON KNIFEDIVERS KNIFENECK "+
        "KNIFEPRECISION KNIFESCOUT KNIFESEAL KNIFESURVIVAL KNIFETRENCH KNIFE2142 KNIFE14100BT "+
        "KNIFEIMPROVISED KNIFEWEAVER KNIFEBIPOD KNIFETANTO").Split(' ');
    static readonly string[] Pistols=("P226 M9 QSZ92 MP443 GLOCK18 G18 FN57 M1911 M93R 93R CZ75 HK45C "+
        "COMPACT45 MP412REX TAURUS44 44MAGNUM SW40 UNICA6 DESERTEAGLE DEAGLE44").Split(' ');
    readonly object gate=new object();
    readonly int[] byPistol=new int[Pistols.Length];
    volatile bool stopped;
    volatile string status="connecting";
    int events,kills,excluded,knife,melee,pistol,other;
    uint? previous;

    internal void Start(LocalMatch room){
        try{
            new Thread(delegate(){
                try{
                    using(var c=room.TrialEvents()){
                        Stream stream=c.TrialStream;
                        // Batch the header and words into one write per acknowledgement.
                        Observe(new BinaryReader(stream),new BinaryWriter(new BufferedStream(stream,128)),
                                c.NextTrialSequence(),c.TrialReadable);
                    }
                }catch(Exception){if(!stopped)status=status=="subscribed"?"interrupted":"unavailable";}
            }){IsBackground=true}.Start();
        }catch(Exception){status="unavailable";}
    }
    static void Send(BinaryWriter writer,uint header,params string[] words){
        // Commands and acknowledgements are ASCII. Keep both high bits on server event replies.
        writer.Write(header);writer.Write(12+words.Sum(w=>5+w.Length));writer.Write(words.Length);
        foreach(string word in words){
            writer.Write(word.Length);writer.Write(System.Text.Encoding.ASCII.GetBytes(word));writer.Write((byte)0);
        }
        writer.Flush();
    }
    static string[] Read(BinaryReader reader){
        int size=reader.ReadInt32(),n=reader.ReadInt32();
        if(size<12 || size>65536 || n<1 || n>(size-12)/5)throw new InvalidDataException();
        byte[] payload=reader.ReadBytes(size-12);
        if(payload.Length!=size-12)throw new EndOfStreamException();
        int at=0;
        var words=new string[Math.Min(n,4)];
        for(int i=0;i<n;i++){
            if(payload.Length-at<5)throw new InvalidDataException();
            int len=BitConverter.ToInt32(payload,at);at+=4;
            if(len<0 || len>=payload.Length-at || payload[at+len]!=0)throw new InvalidDataException();
            if(i==0 || (i==1 && words[0]=="OK") || (i<4 && words[0]=="player.onKill"))
                words[i]=System.Text.Encoding.UTF8.GetString(payload,at,len);
            at+=len+1;
        }
        if(at!=payload.Length)throw new InvalidDataException();
        return words;
    }
    internal void Observe(BinaryReader reader,BinaryWriter writer,uint seq,Func<bool> readable){
        var deadline=Stopwatch.StartNew();
        Send(writer,seq,"admin.eventsEnabled","true");
        status="subscribing";
        while(!stopped){
            if(status=="subscribing" && deadline.ElapsedMilliseconds>3000){status="timeout";return;}
            if(!readable())continue; // Poll a short interval. An idle match is not a failed read.
            uint header=reader.ReadUInt32();
            string[] words=Read(reader);
            if(header==(Response|seq) && status=="subscribing"){
                if(words[0]!="OK" || (words.Length>1 && !string.Equals(words[1],"true",StringComparison.OrdinalIgnoreCase))){
                    status="rejected";return;
                }
                status="subscribed";continue;
            }
            if((header&(Server|Response))!=Server)continue;
            Send(writer,header|Response,"OK");
            if(status!="subscribed" || previous==header)continue;
            previous=header;
            lock(gate){
                events++;
                if(words[0]!="player.onKill")continue;
                // Empty killer, suicide or incomplete event cannot confirm a weapon kill.
                if(words.Length<4 || words[1]=="" || words[2]=="" || words[1]==words[2] || words[3]==""){
                    excluded++;continue;
                }
                kills++;
                string id=words[3].Substring(words[3].LastIndexOf('/')+1).ToUpperInvariant();
                if(id.StartsWith("U_",StringComparison.Ordinal))id=id.Substring(2);
                id=id.Replace("-","").Replace(" ","").Replace(".","");
                int p=Array.IndexOf(Pistols,id);
                if(p>=0){pistol++;byPistol[p]++;}
                else if(Array.IndexOf(Knives,id)>=0)knife++;
                else if(id=="MELEE")melee++;
                else other++;
            }
        }
    }
    internal string Summary(){
        lock(gate){
            string result=string.Format("trialKills status={0} events={1} kills={2} excluded={3} knife={4} melee={5} pistol={6} other={7}",
                status,events,kills,excluded,knife,melee,pistol,other);
            for(int i=0;i<byPistol.Length;i++)if(byPistol[i]!=0)result+=" "+Pistols[i]+"="+byPistol[i];
            return result;
        }
    }
    public void Dispose(){stopped=true;}
}
#endif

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
            using(var room=new LocalMatch{Trial=true,TrialMedicLimit=limit,NativeMedics=compare && args[5]=="on"})
#if BP_TRIAL_KILLS
            using(var kills=new TrialKills())
#endif
            {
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
#if BP_TRIAL_KILLS
                        kills.Start(room);
#endif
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
#if BP_TRIAL_KILLS
                        kills.Dispose();
                        Console.Error.WriteLine(kills.Summary());
#endif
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
