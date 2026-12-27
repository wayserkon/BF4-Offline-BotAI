using System;
using System.Diagnostics;
using System.Net;
using System.Net.NetworkInformation;
using System.Net.Sockets;
using System.IO;
using System.Text;
using System.Linq;

internal sealed class LocalMatch : IDisposable
{
    readonly string root=AppDomain.CurrentDomain.BaseDirectory;
    readonly string server=Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"Server");
    readonly int[] ports={80,443,4217,10040,10041,42127,42230};
    readonly Stopwatch clock=new Stopwatch();
    Process blaze,match;
    Advisor advisor;
    internal readonly TeamChoice Side=new TeamChoice();
    internal void SelectSide(string player,int side){
        if(Trial || Changing)throw new InvalidOperationException("切图时请稍候。");
        if(advisor!=null)advisor.ReserveSeat(0);
        Side.Select(player,side,Ready && Side.Current!=0);
        nextCheck=DateTime.MinValue;
    }
    int inference;
    bool balance;
    public string AdvisorStatus {get{return advisor!=null?advisor.Status:Adaptive?"规则 · 平衡关闭":"";}}
    internal string Diagnostics {get{return advisor!=null?advisor.Diagnostics:AdvisorStatus;}}
    readonly string password=Guid.NewGuid().ToString("N");
    string instance=Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"Server","OfflinePlay");
    internal bool Trial {get;set;}
    internal bool NativeMedics {get;set;}
    internal int TrialMedicLimit {get;set;}
    internal string RestoreWarning {get;private set;}
    bool medicProfile;
    internal const int TargetLimit=127, Slots=64;
    internal static int EffectiveBots(int requested,bool trial){
        if(requested<0 || requested>(trial?Slots:TargetLimit))
            throw new ArgumentOutOfRangeException("requested");
        return Math.Min(requested,trial?Slots:Slots-1);
    }
    internal string[] TrialRoster(){
        if(!Trial || !Ready)throw new InvalidOperationException();
        using(var c=new LocalConsole(25210)){
            c.Send("login.plainText",password);
            var roster=c.Send("admin.listPlayers","all");
            if(advisor!=null && !Changing){
                CommanderSeats seats;
                int team,size,squad;
                TeamChoice.Read(roster,null,0,out team,out size,out squad,out seats);
                advisor.ObserveRoster(seats);
            }
            return roster;
        }
    }
#if BP_TRIAL_KILLS
    internal LocalConsole TrialEvents(){
        if(!Trial || !Ready || match==null || match.HasExited || Playing() || Running("BF4OfflinePad") ||
           Environment.GetEnvironmentVariable("BF4_TRIAL_KILL_EVENTS")!="1")throw new InvalidOperationException();
        var c=new LocalConsole(25210);
        try{c.Send("login.plainText",password);return c;}
        catch{c.Dispose();throw;}
    }
#endif
    internal void FinishTrialRound(){
        if(!Trial || !Ready || match==null || match.HasExited || Playing() || Running("BF4OfflinePad"))
            throw new InvalidOperationException("No unattended trial to finish");
        using(var c=new LocalConsole(25210)){
            c.Send("login.plainText",password);
            c.Send("mapList.runNextRound");
        }
    }
    readonly string advanced=Path.Combine(AppDomain.CurrentDomain.BaseDirectory,@"OfflineAI\Server");
    public bool Adaptive {get;private set;}
    public void SetBots(int count) {
        if(!Adaptive)throw new InvalidOperationException("只有战术人机支持直接调整。");
        count=EffectiveBots(count,Trial);
        string path=Path.Combine(root,@"OfflineAI\BotMod\botcount_25205.txt");
        File.WriteAllText(path+".tmp",count.ToString(),Encoding.ASCII);
        if(File.Exists(path))File.Replace(path+".tmp",path,null);
        else File.Move(path+".tmp",path);
        bots=count;
    }
    BattleMap pending;
    public BattleMap Current {get;private set;}
    public bool Changing {get{return pending!=null;}}
    public string Notice {get;private set;}
    DateTime nextCheck;
    double stableSince=-1;
    int bots;
    bool protocol4901,unlockAll;
    public string Status {get;private set;}
    public bool Ready {get;private set;}
    public static bool Running(string name) {
        var ps=Process.GetProcessesByName(name);
        foreach(var p in ps) p.Dispose();
        return ps.Length!=0;
    }
    public static bool Playing() {return Running("bf4_no_drm") || Running("bf4") || Running("bf4_x86");}
    Process Run(string exe,string args) {
        var dir=Adaptive && exe=="bf4_Server_Final.exe"?advanced:server;
        return Process.Start(new ProcessStartInfo(Path.Combine(dir,exe),args) {
            WorkingDirectory=dir,UseShellExecute=true,WindowStyle=ProcessWindowStyle.Hidden
        });
    }
    public void Start(int count,BattleMap selected,bool fullEquipment,bool resume=false,bool adaptive=false,
                      int inference=1,bool balance=true) {
        this.inference=inference;this.balance=balance;
        bots=EffectiveBots(count,Trial);
        foreach(var f in new[]{"BF4Launcher.exe","bf4_no_drm.exe","dinput8.dll",@"Server\BF4BlazeServer.exe",
                  @"Server\bf4_Server_Final.exe",@"Server\dinput8.dll",@"Server\navigation.bf4pack",@"Server\Instance\Admin\MapList.txt"}) {
            if(!File.Exists(Path.Combine(root,f))) throw new Exception("缺少文件  "+f);
        }
        string version=Path.Combine(root,"version.json");
        protocol4901=File.Exists(version) && Client.Compatible(File.ReadAllText(version));
        if(protocol4901 && !File.Exists(Path.Combine(server,"BF4BlazeServer4901.exe")))
            throw new Exception(@"缺少文件  Server\BF4BlazeServer4901.exe");
        if((Playing() && !resume) || Running("bf4_Server_Final") || Running("BF4BlazeServer") || Running("BF4BlazeServer4901"))
            throw new Exception("游戏或服务器已经运行。请先关闭，再点击重试。");
        var net=IPGlobalProperties.GetIPGlobalProperties();
        var used=net.GetActiveTcpListeners().Select(ep=>ep.Port).Intersect(ports.Concat(new[]{25210,8787})).ToList();
        if(net.GetActiveUdpListeners().Any(ep=>ep.Port==25205)) used.Add(25205);
        if(used.Count!=0) throw new Exception("端口 "+String.Join("、",used)+" 已被占用。请关闭占用程序后重试。");
        unlockAll=fullEquipment;
        Adaptive=adaptive && selected.Mode==BattleMap.Conquest;
        if(Adaptive){
            foreach(var f in new[]{"bf4_Server_Final.exe","BotModCore.dll","xinput9_1_0.dll","xinput9_1_0_orig.dll","dinput8_bf4hook.ini"})
                if(!File.Exists(Path.Combine(advanced,f)))throw new IOException("战术人机缺少 "+f+"，请切回原版人机。");
            using(var sha=System.Security.Cryptography.SHA256.Create())
            using(var file=File.OpenRead(Path.Combine(advanced,"bf4_Server_Final.exe")))
                if(BitConverter.ToString(sha.ComputeHash(file)).Replace("-","")!="160EC988AAD0632946936A21A9AED1C73F5B906161F2D96B2A085EE65CE183BA")
                    throw new IOException("战术人机服务端版本已变化，请切回原版人机。");
            MedicProfile.Restore(advanced);
            if(Trial ? TrialMedicLimit>0 : NativeMedics){
                MedicProfile.Start(advanced,Trial?TrialMedicLimit:Math.Max(1,(bots+3)/4),NativeMedics);
                medicProfile=true;
            }
            instance=Path.Combine(advanced,"OfflinePlay");
            SetBots(count);
        }
        if(Trial)instance=Path.Combine(Adaptive?advanced:server,"BotTrials");
        selected.Prepare(server,instance,password,unlockAll);
        if(Adaptive){
            string rotation=Path.Combine(instance,@"Admin\MapList.txt");
            File.WriteAllLines(rotation,File.ReadAllLines(rotation).Where(x=>x.Contains(" "+BattleMap.Conquest+" ")).ToArray());
        }
        Current=selected;
        blaze=Run(protocol4901?"BF4BlazeServer4901.exe":"BF4BlazeServer.exe","");
        clock.Restart(); Status="正在启动本机登录服务…";
    }
    public void Poll() {
        if(blaze.HasExited) throw new Exception("登录服务已退出。请检查 Server\\logs\\host.log。");
        if(match!=null && match.HasExited) throw new Exception("对战服务器已退出，请重试。");
        if(Ready) {
            if(pending!=null && clock.Elapsed.TotalSeconds>80) {
                Notice="切图超时，请检查当前地图后重试。"; pending=null;
            }
            if(DateTime.UtcNow<nextCheck)return;
            nextCheck=DateTime.UtcNow.AddSeconds(Changing || Side.Pending?1:6);
            try {
                var reply=ServerInfo();
                if(reply.Length<7 || !reply.Contains("IN_GAME")){stableSince=-1;return;}
                var actual=BattleMap.FromInfo(reply);
                Current=actual??Current;
                if(pending!=null && actual==pending) {
                    if(stableSince<0)stableSince=clock.Elapsed.TotalSeconds;
                    if(clock.Elapsed.TotalSeconds-stableSince<3)return;
                    pending=null; Notice="已切换到 "+Current.Label+"。";
                } else stableSince=-1;
            } catch(IOException) {} catch(SocketException) {}
            return;
        }
        if(match==null) {
            if(clock.Elapsed.TotalSeconds>35) throw new Exception("登录服务超时。请检查 Server\\logs\\host.log。");
            var listeners=IPGlobalProperties.GetIPGlobalProperties().GetActiveTcpListeners();
            if(ports.Any(n=>!listeners.Any(ep=>ep.Port==n && ep.Address.Equals(IPAddress.Loopback)))) return;
            string args="-serverInstancePath \""+instance+"\" -Server.ServerName \"Blue Archive\""+
                " -ServerIP 127.0.0.1 -GamePort 25205 -RemoteAdminIP 127.0.0.1 -RemoteAdminPort 25210"+
                " -PingSite nrt -Region Asia -Country CN"+
                (protocol4901?" -Network.ProtocolVersion 4901":"")+
                " -blazeIP 127.0.0.1 -PseudoPlayer.SpawnCount "+(Adaptive?0:bots)+" -exit";
            match=Run("bf4_Server_Final.exe",args);
            if(Adaptive){
                try{advisor=new Advisor(match.Id,inference,balance);}
                catch(Exception){Notice="战术辅助不可用，本局使用原有规则。";}
            }
            clock.Restart(); Status="正在加载地图和人机…"; return;
        }
        if(clock.Elapsed.TotalSeconds>120) throw new Exception("地图加载超时，请检查地图文件后重试。");
        if(!IPGlobalProperties.GetIPGlobalProperties().GetActiveTcpListeners().Any(ep=>ep.Port==25210)) return;
        try {
            var info=ServerInfo();
            int n;
            if(info.Length<7 || info[0]!="OK" || !info.Contains("IN_GAME") || !Int32.TryParse(info[2],out n)) return;
            Current=BattleMap.FromInfo(info)??Current;
            Status=Current.Title+"    /    人机就位 "+n+" / "+bots;
            if(Adaptive && bots>0 && n==0 && clock.Elapsed.TotalSeconds>60)
                throw new InvalidOperationException("战术人机没有载入，请切回原版人机。");
            if(n>=bots || (!Adaptive && clock.Elapsed.TotalSeconds>45) ||
               (Adaptive && n>0 && n==bots-1 && clock.Elapsed.TotalSeconds>40)) {
                if(unlockAll)using(var c=new LocalConsole(25210))
                    c.CheckAllWeapons(password);
                Ready=true;
            }
        } catch(IOException) {} catch(SocketException) {}
    }
    public void Switch(BattleMap target) {
        if(!Ready || match.HasExited || Changing)throw new IOException("请等待服务器就绪。");
        using(var c=new LocalConsole(25210)) c.Switch(target,password);
        if(advisor!=null){advisor.Observe(null);advisor.ReserveSeat(0);}
        Side.Reset();
        pending=target;clock.Restart();stableSince=-1;nextCheck=DateTime.MinValue; Notice=null;
    }
    public string TakeNotice(){var s=Notice; Notice=null;return s;}
    CommanderSeats CheckSide(LocalConsole c,string[] info){
        int max;
        if(!int.TryParse(info[3],out max) || max<2 || max>128)return default(CommanderSeats);
        Side.Observe(info[5]+"/"+info[6],max,c.Send("admin.listPlayers","all"),DateTime.UtcNow,
            advisor==null?null:(Action<int>)advisor.ReserveSeat,
            (who,team,squad,force)=>c.Send("admin.movePlayer",who,team.ToString(),squad.ToString(),force?"true":"false"));
        var msg=Side.TakeNotice();
        if(msg!=null)Notice=msg;
        return Side.Commanders;
    }
    string[] ServerInfo() {
        using(var c=new LocalConsole(25210)){
            var info=c.Send("serverInfo");
            bool sides=Ready && !Trial && !Changing && info.Length>8 && info[8]=="2";
            if(advisor!=null || sides){
                string[] fire=null;
                CommanderSeats? seats=Trial?(CommanderSeats?)null:default(CommanderSeats);
                if(info.Contains("IN_GAME")){
                    try{
                        c.Send("login.plainText",password);
                        if(advisor!=null){
                            try{fire=c.Send("vars.friendlyFire");}catch(ConsoleRejection){}
                        }
                        if(sides)seats=CheckSide(c,info);
                    }catch(IOException){if(sides && Side.Pending)Notice="暂时无法核对队伍，等待本机服务恢复…";}
                     catch(SocketException){}
                }
                if(advisor!=null)advisor.Observe(info,fire,seats);
            }
            return info;
        }
    }
    static void Stop(Process p) {
        if(p==null)return;
        try {if(!p.HasExited) {if(!p.CloseMainWindow() || !p.WaitForExit(1200)) p.Kill(); p.WaitForExit(2000);}}
        catch(InvalidOperationException) {} finally {p.Dispose();}
    }
    public void Dispose() {
        if(advisor!=null){advisor.Dispose();advisor=null;}
        try { Stop(match); } finally {
            try{Stop(blaze);}finally{
                match=null;blaze=null;
                if(medicProfile){
                    try{MedicProfile.Restore(advanced);medicProfile=false;}
                    catch(IOException e){RestoreWarning=e.Message;}
                    catch(UnauthorizedAccessException e){RestoreWarning=e.Message;}
                    if(Trial && RestoreWarning!=null)throw new IOException(RestoreWarning);
                }
            }
        }
    }
}
