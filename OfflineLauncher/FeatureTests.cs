using System;
using System.IO;
using System.Windows.Forms;
using System.Drawing;
using System.Reflection;
using System.Runtime.InteropServices;

internal static class FeatureTests {
    static int checks;
    static void Verify(bool result,string label) {
        if(!result)throw new Exception(label);
        checks++;
    }
    static void TestSide(){
        string[] flags=TeamChoice.Labels("#vars.teamFactionOverride 1 2\r\nvars.teamFactionOverride 1 0\r\nvars.teamFactionOverride 2 2\r\n");
        Verify(flags[0]=="自动分配" && flags[1]=="1 队 · 美军" && flags[2]=="2 队 · 中方","read actual faction overrides");
        Verify(TeamChoice.Labels("")[1]=="1 队" && TeamChoice.Saved(new[]{"Player"})==0 &&
            TeamChoice.Saved(new[]{"Player","side=2","ime=0"})==2,"old preferences and unknown factions");
        string[] before={"OK","4","squadId","teamId","name","type","3",
            "6","2","Medic RU","0","1","1","玩家甲","0","6","2","Support RU","0"};
        string[] after=(string[])before.Clone();after[12]="2";
        var absent=(string[])before.Clone();absent[13]="玩家乙";
        var observer=(string[])before.Clone();observer[14]="1";
        int t,n,q;
        CommanderSeats seats;
        Verify(TeamChoice.Read(before,"玩家甲",2,out t,out n,out q,out seats) && t==1 && n==2 && q==6 && seats.Mask==4,"roster columns and squad");
        Verify(!TeamChoice.Read(new[]{"OK","3","name","teamId","type","64"},"玩家甲",1,out t,out n,out q,out seats) && seats.Mask==0,"short roster");
        var repeated=(string[])before.Clone();repeated[9]="玩家甲";
        Verify(!TeamChoice.Read(repeated,"玩家甲",2,out t,out n,out q,out seats),"ambiguous nickname");
        Verify(TeamChoice.Read(new[]{"OK","3","teamId","type","name","0"},"玩家甲",1,out t,out n,out q,out seats) &&
            seats.Mask==4 && !seats.Local && seats.First==0 && seats.Second==0,"empty roster confirmed");
        Verify(!TeamChoice.Read(new[]{"OK","2","teamId","name","0"},null,1,out t,out n,out q,out seats) &&
            seats.Mask==0,"unknown without role field");
        var command=(string[])before.Clone();command[14]="2";
        Verify(TeamChoice.Read(command,"玩家甲",1,out t,out n,out q,out seats) &&
            seats.Local && seats.Mask==5 && seats.First==0xcb0b37f5u && seats.Second==0 && n==0,"native commander never fills a squad");
        var mixed=(string[])command.Clone();mixed[9]="ChiefB";mixed[10]="3";
        Verify(TeamChoice.Read(mixed,null,2,out t,out n,out q,out seats) &&
            seats.Mask==7 && seats.Second==0x1961bf50u && !seats.Local && n==1,"two commanders, UTF-8 and case preserved");
        mixed[18]="2";
        Verify(TeamChoice.Read(mixed,null,2,out t,out n,out q,out seats) &&
            seats.Mask==7 && seats.First==0xcb0b37f5u && seats.Second==0,"duplicate commanders have no chat identity");
        mixed[18]="0";mixed[17]="ChiefB";
        Verify(TeamChoice.Read(mixed,null,2,out t,out n,out q,out seats) &&
            seats.Mask==7 && seats.Second==0,"nickname also used by soldier");
        mixed[18]="9";
        Verify(!TeamChoice.Read(mixed,null,2,out t,out n,out q,out seats) &&
            seats.Mask==0 && seats.First==0 && seats.Second==0,"partial invalid roles cannot confirm a commander");
        Verify(CommanderSeats.NameHash("")==0 && CommanderSeats.NameHash(new string('甲',22))==0 &&
            CommanderSeats.NameHash("a\0b")==0 && CommanderSeats.NameHash("A\ufffd")==0,"invalid and truncated chat names");
        var s=new TeamChoice();
        var now=DateTime.UtcNow;
        int req=0,lease=0;
        bool force=false;
        Action<int> seat=a=>lease=a;
        Action<string,int,int,bool> move=(who,which,squad,kill)=>{
            Verify(who=="玩家甲" && which==2 && squad==6,"only move the player to an open squad");
            req++;force=kill;
        };
        s.Select("玩家甲",0,false);
        s.Observe("a",4,before,now,seat,move);
        Verify(!s.Pending && req==0 && lease==0 && s.Current==1,"auto leaves roster alone");
        s.Select("玩家甲",2,false);
        s.Observe("a",4,absent,now,seat,move);
        s.Observe("a",4,observer,now,seat,move);
        Verify(s.Pending && !s.Moving && lease==0 && req==0,"no move for spectating or absent player");
        s.Observe("a",4,before,now.AddMinutes(1),seat,move);
        Verify(lease==2 && req==0 && s.Moving,"hold a seat only after join");
        s.Observe("a",64,before,now.AddMinutes(1),seat,move);
        s.Observe("a",64,before,now.AddMinutes(1),seat,move);
        Verify(lease==0 && req==1 && !force && s.Current==1 && s.Pending,"no repeated or forced auto move");
        s.Observe("a",64,after,now.AddMinutes(1),seat,move);
        Verify(req==1 && !s.Pending && s.Current==2,"readback confirms move");
        s.Observe("a",64,before,now,seat,move);
        Verify(req==1 && s.Current==1,"respect manual in-game changes");
        s.Select("玩家甲",2,true);
        s.Observe("a",64,before,now,seat,move);
        Verify(req==2 && force,"explicit in-round redeployment");
        s.Observe("a",64,before,now.AddSeconds(31),seat,move);
        Verify(!s.Pending && req==2 && s.Current==1 && lease==0,"unconfirmed transfer expires");
        s.Observe("b",64,before,now,seat,(who,id,sq,kill)=>{
            Verify(!kill,"map rotation never forces a kill");
            throw new ConsoleRejection("PlayerNotDead");
        });
        Verify(!s.Pending && lease==0 && s.Notice.Contains("部署"),"no auto kill or repeated seat removal");
        s.Select("玩家甲",2,true);
        s.Observe("b",4,before,now,null,move);
        Verify(!s.Pending && req==2 && s.Notice.Contains("满"),"stock full team");
        s.Select("玩家甲",2,true);
        s.Observe("b",4,before,now,seat,move);
        s.Observe("b",4,before,now.AddSeconds(31),seat,move);
        Verify(!s.Pending && req==2 && lease==0,"release expired reservation");
        s.Select("玩家甲",2,true);
        s.Observe("b",4,before,now,seat,move);
        Verify(lease==2,"existing reservation before commander role");
        s.Observe("b",64,command,now,seat,move);
        Verify(!s.Pending && req==2 && lease==0 && s.Commanders.Local && s.Current==1,"release seat, never move a commander");
        s.Select("玩家甲",2,true);
        s.Observe("b",64,before,now,seat,move);
        Verify(!s.Commanders.Local && !s.Pending && req==2,"no deferred forced move when returning to infantry");
    }
    static void TestMedics(string root){
        string dir=Path.Combine(root,@"OfflineAI\Server");
        Directory.CreateDirectory(dir);
        string path=Path.Combine(dir,"dinput8_bf4hook.ini");
        string original="[bf4hook]\r\n; 保留注释\r\nEnableControl=0\r\nEnableAim=0\r\nEnableFire=0\r\n"+
            "ControlBotLimit=128\r\nCaptureObjectives=0\r\nBotAcceptRevive=1\r\nBotMedicRevive=0\r\n"+
            "BotReviveWindowMs=6000\r\nBotFrontlineSpawn=0\r\nBotSquadSpawn=0\r\n";
        File.WriteAllText(path,original,System.Text.Encoding.UTF8);
        string bytes=Convert.ToBase64String(File.ReadAllBytes(path));
        MedicProfile.Start(dir,16,true);
        string on=File.ReadAllText(path);
        Verify(on.Contains("ControlBotLimit=16\r\n") && on.Contains("BotMedicRevive=1") &&
            on.Contains("EnableFire=1") && on.Contains("保留注释"),"native trial profile");
        MedicProfile.Restore(dir);
        Verify(Convert.ToBase64String(File.ReadAllBytes(path))==bytes,"medic ini byte restoration");
        MedicProfile.Start(dir,8,false);
        Verify(File.ReadAllText(path).Contains("ControlBotLimit=8\r\n") &&
            File.ReadAllText(path).Contains("BotMedicRevive=0"),"medic off comparison");
        File.AppendAllText(path,"changed=1");
        bool conflict=false;
        try{MedicProfile.Restore(dir);}catch(IOException){conflict=true;}
        Verify(conflict && File.ReadAllText(path).Contains("changed=1") &&
               File.Exists(path+".before-medic"),"preserve user modifications");
        bool refused=false;
        try{MedicProfile.Apply(new byte[0],1,true);}catch(IOException){refused=true;}
        Verify(refused,"missing profile settings");
    }
    [STAThread] static void Main(string[] args) {
        TestSide();
        TestMedics(Path.Combine(Path.GetTempPath(),"BF4-medic-test-"+Guid.NewGuid().ToString("N")));
        Verify(LocalMatch.EffectiveBots(127,false)==63 && LocalMatch.EffectiveBots(64,false)==63 &&
            LocalMatch.EffectiveBots(64,true)==64 && LocalMatch.EffectiveBots(0,false)==0,"seat reservation");
        string[] info={"OK","Offline","59","64","ConquestLarge0","XP0_Metro","0","1","2","1234","1510","0","IN_GAME"};
        int a,b;
        Verify(Advisor.ReadScore(info,out a,out b) && a==1234 && b==1510,"ticket order");
        info[9]="1596.25732";Verify(Advisor.ReadScore(info,out a,out b) && a==1597,"fractional bleed");
        info[9]="NaN";Verify(!Advisor.ReadScore(info,out a,out b),"malformed score");
        Verify(!Advisor.ReadScore(null,out a,out b) && !Advisor.ReadScore(new[]{"OK"},out a,out b),"missing score");
        info[9]="-1";Verify(!Advisor.ReadScore(info,out a,out b),"negative score");
        info[9]="1234"; info[8]="3";Verify(!Advisor.ReadScore(info,out a,out b),"not two teams");
        info[8]="2";info[4]=BattleMap.Air;Verify(!Advisor.ReadScore(info,out a,out b),"wrong mode");
        info[4]=BattleMap.Conquest;info[12]="PRE_ROUND";
        Verify(!Advisor.ReadScore(info,out a,out b),"loading");
        info[12]="IN_GAME";
        Verify(Advisor.FireMode(new[]{"OK","false"})==2 && Advisor.FireMode(new[]{"OK","True"})==1,"fire mode");
        Verify(Advisor.FireMode(null)==0 && Advisor.FireMode(new[]{"OK","0"})==0 &&
            Advisor.FireMode(new[]{"OK","false","true"})==0 && Advisor.FireMode(new[]{"Error","false"})==0,"unconfirmed fire mode");
        int pid=System.Diagnostics.Process.GetCurrentProcess().Id;
        using(var advisor=new Advisor(pid,1,true))
        using(var shared=System.IO.MemoryMappedFiles.MemoryMappedFile.OpenExisting(@"Local\BF4Coach1_"+pid))
        using(var box=shared.CreateViewAccessor()){
            advisor.ReserveSeat(2);
            Verify((box.ReadInt32(60)&3)==2,"seat request");
            advisor.ReserveSeat(0);
            Verify(box.ReadInt32(60)==0,"cancel seat");
            advisor.Observe(info,new[]{"OK","false"});
            Verify(box.ReadInt32(56)==2,"server verified no friendly fire");
            Verify(box.ReadInt32(8)==1 && box.ReadInt32(12)==1234 && box.ReadInt32(16)==1510,"score publisher");
            var seats=new CommanderSeats {Mask=7,First=0xcb0b37f5u,Second=0x1961bf50u};
            advisor.Observe(info,null,seats);
            int at=box.ReadInt32(3140);
            Verify(box.ReadInt32(3136)==7 && unchecked((uint)(Environment.TickCount-at))<2000 &&
                box.ReadUInt32(3144)==seats.First && box.ReadUInt32(3148)==seats.Second,"two native command identities");
            info[5]="MP_Abandoned";advisor.Observe(info);
            Verify(box.ReadInt32(8)==2 && box.ReadInt32(56)==0,"new round clears unverified mode");
            Verify(box.ReadInt32(3136)==0 && box.ReadInt32(3140)==0 && box.ReadInt64(3144)==0,"new round clears commander identities");
            advisor.ObserveRoster(seats);
            at=box.ReadInt32(3140);
            advisor.Observe(info);
            Verify(box.ReadInt32(3136)==7 && box.ReadInt32(3140)==at && (box.ReadInt32(0)&1)==0,"trial score does not renew roster age");
            var x=new float[512];var y=new float[256];var actual=new float[256];
            for(int i=0;i<x.Length;i++)x[i]=(i%17)/16f;
            for(int i=7;i<x.Length;i+=16)x[i]=-1-x[i];
            var probes=new[]{
                new[]{.6f,1f,.9f,1f,1f,0f,1f,-1.8f},
                new[]{.5f,1f,0f,1f,1f,0f,1f,-1.8f},
                new[]{.6f,.4f,0f,0f,.5f,.2f,1f,-1.5f}
            };
            for(int i=0;i<probes.Length;i++)Array.Copy(probes[i],0,x,i*8,8);
            Policy.Run(x,y);
            Verify(y[3]>y[0] && y[3]>y[1] && y[3]>y[2],"crowded flag, split");
            Verify(y[6]>y[4] && y[6]>y[5] && y[6]>y[7],"free lane, press");
            Verify(y[8]>y[9] && y[8]>y[10] && y[8]>y[11],"wounded, anchor");
            box.WriteArray(64,x,0,x.Length);box.Write(24,4);
            for(int i=0;i<100 && box.ReadInt32(28)!=4;i++)System.Threading.Thread.Sleep(10);
            Verify(box.ReadInt32(28)==4,"inference response");
            box.ReadArray(2112,actual,0,actual.Length);
            for(int i=0;i<y.Length;i++)Verify(y[i]==actual[i],"CPU result");
            Verify(box.ReadInt32(3136)==7 && box.ReadUInt32(3144)==seats.First,"inference result never overwrites commander data");
            advisor.Observe(null,new[]{"OK","false"});Verify(box.ReadInt32(8)==0 && box.ReadInt32(56)==0 &&
                box.ReadInt32(3136)==0 && box.ReadInt64(3144)==0,"invalidate round");
        }
        using(var advisor=new Advisor(pid,0,false))
        using(var shared=System.IO.MemoryMappedFiles.MemoryMappedFile.OpenExisting(@"Local\BF4Coach1_"+pid))
        using(var box=shared.CreateViewAccessor()){
            advisor.Observe(info,new[]{"OK","true"},new CommanderSeats{Mask=4});
            Verify(box.ReadInt32(3136)==4 && box.ReadInt64(3144)==0,"confirmed empty with inference disabled");
            Verify(box.ReadInt32(56)==1,"fire mode independent of inference and balance");
            Verify(box.ReadInt32(12)==0 && box.ReadInt32(16)==0 && box.ReadInt32(20)==0,"all disabled");
        }
        Verify(AutoSprint.WantsSprint(0,26214,0,0,80,false),"80% on");
        Verify(!AutoSprint.WantsSprint(0,26213,0,0,80,false),"below 80%");
        Verify(AutoSprint.WantsSprint(0,24900,0,0,80,true),"hysteresis");
        Verify(!AutoSprint.WantsSprint(0,24575,0,0,80,true),"release");
        Verify(!AutoSprint.WantsSprint(0,-32768,0,0,80,false),"reverse");
        Verify(!AutoSprint.WantsSprint(32767,0,0,0,80,false),"strafe");
        Verify(AutoSprint.WantsSprint(-22000,22000,0,0,80,false),"diagonal");
        Verify(!AutoSprint.WantsSprint(0,32767,255,0,80,true),"aim");
        Verify(!AutoSprint.WantsSprint(0,32767,0,255,80,true),"fire");
        Verify(AutoSprint.WantsSprint(0,32767,0,0,100,false),"100%");
        Verify(!AutoSprint.WantsSprint(0,0,0,0,50,true),"neutral");
        string[] old={"Player","47","XP0_Metro ConquestLarge0"};
        Verify(AutoSprint.GuardEnabled(old) && AutoSprint.GuardEnabled(new[]{"Player","63","map","0"})
            && !AutoSprint.GuardEnabled(new[]{"Player","63","map","1","ime=0"}),"IME independent of pad");
        Verify(AutoSprint.ChineseLayout(new IntPtr(0x08040804)) &&
               AutoSprint.ChineseLayout(new IntPtr(0x0404)) &&
               !AutoSprint.ChineseLayout(new IntPtr(0x04090409)),"Chinese IME only");
        Verify(!AutoSprint.CloseGameIme(IntPtr.Zero,pid),"no IME target");
        Verify(AutoSprint.Enabled(old) && AutoSprint.ReadThreshold(old)==80,"default");
        string[] saved={"Player","47","XP0_Metro ConquestLarge0","0","89","1"};
        Verify(!AutoSprint.Enabled(saved) && AutoSprint.ReadThreshold(saved)==89,"preferences");
        Verify(Marshal.SizeOf(typeof(AutoSprint).GetNestedType("Input",BindingFlags.NonPublic))==40,"Win64 input");
        Verify(Marshal.SizeOf(typeof(AutoSprint).GetNestedType("State",BindingFlags.NonPublic))==16,"XInput state");
        string root=AppDomain.CurrentDomain.BaseDirectory;
        string server=Path.Combine(root,"Server");
        using(var idle=new LocalMatch()){
            bool blocked=false;
            try{idle.FinishTrialRound();}catch(InvalidOperationException){blocked=true;}
            Verify(blocked,"report cannot end a regular match");
        }
        string original=File.ReadAllText(Path.Combine(server,@"Instance\Admin\Startup.txt"));
        foreach(bool on in new[]{false,true}) {
            BattleMap.All[0].Prepare(server,args[0],"test-only",on);
            string cfg=File.ReadAllText(Path.Combine(args[0],@"Admin\Startup.txt"));
            Verify(cfg.Contains(on?"vars.serverType UNRANKED":"vars.serverType RANKED"),"server type");
            Verify(cfg.Contains(on?"vars.unlockMode all":"vars.unlockMode stats"),"unlock mode");
            Verify(cfg.IndexOf("vars.unlockMode")==cfg.LastIndexOf("vars.unlockMode"),"no duplicate");
            foreach(string key in new[]{"vars.playerRespawnTime","vars.playerManDownTime","vars.vehicleSpawnDelay","vars.killCam"}) {
                string expected=Array.Find(original.Split('\n'),line=>line.StartsWith(key+" "));
                Verify(expected!=null && cfg.Contains(expected) && cfg.IndexOf(key)==cfg.LastIndexOf(key),"preserve "+key);
            }
        }
        Verify(File.ReadAllText(Path.Combine(server,@"Instance\Admin\Startup.txt"))==original,"source unchanged");
        Application.EnableVisualStyles();
        using(var center=new ArenaPanel(delegate{return true;})){
            center.StartPosition=FormStartPosition.Manual;center.Location=new Point(-10000,-10000);
            center.ShowInTaskbar=false;center.Show();center.Refresh();
            Verify(!AutoSprint.CloseGameIme(center.Handle,pid+1),"foreign window denied");
            bool disabled=false;
            foreach(Control c in center.Controls)if(c.Text=="继续训练 128 轮")disabled=!c.Enabled;
            Verify(disabled,"arena blocked while playing");
            foreach(Control c in center.Controls)if(c.Text=="查看选位统计"){
                ((Button)c).PerformClick();Verify(c.Text=="返回训练概览","show spatial feedback");
                ((Button)c).PerformClick();
            }
            foreach(Control c in center.Controls)if(c is ComboBox)((ComboBox)c).SelectedIndex=1;
            foreach(Control c in center.Controls)if(c.Text=="查看任务统计"){
                ((Button)c).PerformClick();Verify(c.Text=="返回训练概览","show role details");
                using(var view=new Bitmap(center.Width,center.Height)){
                    center.DrawToBitmap(view,new Rectangle(Point.Empty,view.Size));
                    view.Save(args[1]+".roles.png",System.Drawing.Imaging.ImageFormat.Png);
                }
                ((Button)c).PerformClick();Verify(c.Text=="查看任务统计","restore overview");
            }
            foreach(Control c in center.Controls)if(c is ComboBox)((ComboBox)c).SelectedIndex=0;
            using(var shot=new Bitmap(center.Width,center.Height)){
                center.DrawToBitmap(shot,new Rectangle(Point.Empty,shot.Size));
                shot.Save(args[1]+".arena.png",System.Drawing.Imaging.ImageFormat.Png);
            }
            center.Close();
        }
        using(var form=new Launcher())
        using(var bmp=new Bitmap(form.Width,form.Height)){
            form.StartPosition=FormStartPosition.Manual;
            form.Location=new Point(-10000,-10000);
            form.ShowInTaskbar=false;
            form.Show();
            form.Refresh();
            bool found=false, ai=false, sound=false,balance=false,policy=false,limit=false,medics=false;
            bool side=false;
            foreach(Control field in form.Controls) {
                var amount=field as NumericUpDown;
                if(amount!=null && amount.Maximum==127){
                    decimal priorCount=amount.Value;amount.Value=127;
                    foreach(Control c in form.Controls)if(c.Text=="本服最多 63 人机")limit=true;
                    amount.Value=priorCount;
                }
                Verify(!field.Text.Contains("复活"),"no respawn control");
                if(field is CheckBox && field.Text=="屏幕中央圆点准星")found=true;
                if(field is CheckBox && field.Text=="战术人机（实验）")ai=true;
                if(field is CheckBox && field.Text=="原包协同救援（实验）")medics=true;
                var list=field as ComboBox;
                if(list!=null && list.Items.Count==3 && list.Items.Contains("自动分配") && list.SelectedIndex>=0)side=true;
                if(field is CheckBox && field.Text=="动态平衡")balance=true;
                if(list!=null && list.Items.Contains("仅规则") && list.Items.Contains("GPU (CUDA)")
                    && list.Items.Contains("自动") && list.Items.Contains("CPU"))policy=true;
                if(list!=null && list.Items.Count==4 && list.Items.Contains("轻度")
                   && list.Items.Contains("关闭") && list.Items.Contains("较强"))sound=true;
            }
            Verify(!found && typeof(Launcher).Assembly.GetType("CenterDot")==null,"no dot UI or overlay");
            Verify(side,"side selection");
            Verify(limit && ai && sound,"target limit, tactics and detail controls");
            Verify(balance && policy && medics,"balance, policy and medic controls");
            form.DrawToBitmap(bmp,new Rectangle(Point.Empty,bmp.Size));
            form.Close();
            bmp.Save(args[1],System.Drawing.Imaging.ImageFormat.Png);
        }
        Console.WriteLine("PASS  "+checks);
    }
}
