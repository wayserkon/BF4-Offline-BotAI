using System;
using System.IO;
using System.Text;
using System.Drawing;
using System.Diagnostics;
using System.Windows.Forms;
using System.ComponentModel;

internal sealed class Launcher : Form
{
    readonly Color ink=Color.FromArgb(19,27,36), pale=Color.FromArgb(172,191,205), orange=Color.FromArgb(255,155,71);
    readonly TextBox name=new TextBox();
    readonly NumericUpDown count=new NumericUpDown();
    readonly NumericUpDown threshold=new NumericUpDown();
    readonly CheckBox sprint=new CheckBox(),unlock=new CheckBox();
    readonly CheckBox tactics=new CheckBox();
    readonly CheckBox balance=new CheckBox(),nativeMedics=new CheckBox();
    readonly ComboBox inference=new ComboBox();
    readonly Label backend=new Label();
    readonly ToolTip policyTips=new ToolTip{AutoPopDelay=12000};
    void EnablePolicy(){nativeMedics.Enabled=balance.Enabled=inference.Enabled=tactics.Enabled && tactics.Checked;}
    readonly ComboBox detail=new ComboBox();
    Process detailPlayer;
    bool soundFailed;
    readonly Label status=new Label();
    readonly Button go=new Button();
    readonly Button browser=new Button();
    readonly Button change=new Button(),copy=new Button();
    readonly ComboBox side=new ComboBox();
    readonly Label sideTitle=new Label(),sideNote=new Label();
    readonly Button swap=new Button();
    readonly ComboBox mode=new ComboBox(),map=new ComboBox();
    readonly Label now=new Label();
    readonly int parentId=Process.GetCurrentProcess().Id;
    readonly System.Threading.EventWaitHandle stop=new System.Threading.EventWaitHandle(false,System.Threading.EventResetMode.ManualReset,@"Local\BF4Stop"+Process.GetCurrentProcess().Id);
    BattleMap Selected { get{return (BattleMap)map.SelectedItem;} }
    [System.Runtime.InteropServices.DllImport("user32.dll")] static extern bool ShowWindowAsync(IntPtr h,int cmd);
    [System.Runtime.InteropServices.DllImport("user32.dll")] static extern bool SetForegroundWindow(IntPtr h);
    bool web;
    readonly Timer timer=new Timer {Interval=750};
    readonly string prefs=AutoSprint.Preferences;
    LocalMatch match;
    ArenaPanel training;
    Process helper;
    bool sent,playing,requesting;
    void SetRoomButton(bool show) {
        browser.Visible=show;
        go.Width=show?browser.Width-2:browser.Right-go.Left;
    }
    [STAThread] public static int Main(string[] args) {
        try {
            int pid;
            if(args.Length==3 && (args[0]=="--client" || args[0]=="--battlelog") && Int32.TryParse(args[2],out pid)) {
                try{return Client.Launch(args[1],false,args[0]=="--battlelog",pid);}catch{return 9;}
            }
            bool first;
            using(var guard=new System.Threading.Mutex(true,@"Local\BF4OfflineLauncher02",out first)) {
                if(!first) {
                    foreach(var proc in Process.GetProcessesByName(Process.GetCurrentProcess().ProcessName))
                        if(proc.MainWindowHandle!=IntPtr.Zero && proc.MainWindowTitle=="战地 4 · 离线人机") {
                            ShowWindowAsync(proc.MainWindowHandle,9); SetForegroundWindow(proc.MainWindowHandle);break;
                        }
                    return 0;
                }
                Application.EnableVisualStyles();
                Application.SetCompatibleTextRenderingDefault(false);
                var ui=new Launcher();
                if(args.Length==1 && args[0]=="--resume") ui.Shown+=delegate { if(CanResume())ui.Begin(); };
                Application.Run(ui);
            }
            return 0;
        } catch(Exception e) {MessageBox.Show(e.Message,"战地 4 · 离线人机");return 1;}
    }
    void Put(Control c,int x,int y,int w,int h,string text,float pt,Color color,bool bold=false) {
        c.Font=new Font("Microsoft YaHei UI",pt,bold?FontStyle.Bold:FontStyle.Regular);
        c.ForeColor=color; c.Text=text; c.SetBounds(x,y,w,h); Controls.Add(c);
    }
    public Launcher() {
        Text="战地 4 · 离线人机"; StartPosition=FormStartPosition.CenterScreen;
        FormBorderStyle=FormBorderStyle.FixedSingle; MaximizeBox=false;
        BackColor=ink; ForeColor=Color.White; ClientSize=new Size(452,700);
        AutoScaleMode=AutoScaleMode.None;
        string gamePath=Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"bf4.exe");
        if(File.Exists(gamePath)) Icon=Icon.ExtractAssociatedIcon(gamePath);
        Put(new Label(),24,20,170,24,"BATTLEFIELD  4",11,orange,true);
        Put(new Label(),22,46,270,43,"离线人机对战",21,Color.White,true);
        var center=new Button();
        Put(center,305,51,120,32,"AI 训练中心",10,orange,true);
        center.FlatStyle=FlatStyle.Flat;
        center.BringToFront();
        center.Click+=delegate{
            if(training==null || training.IsDisposed){
                training=new ArenaPanel(delegate{return match!=null || LocalMatch.Playing() || LocalMatch.Running("bf4_Server_Final");});
                training.Show(this);
            }else{training.WindowState=FormWindowState.Normal;training.Activate();}
        };
        Put(new Label(),25,103,190,24,"游戏昵称",10,pale);
        var amount=new Label();
        Put(amount,293,103,144,24,"人机数量",10,pale);
        name.MaxLength=16; name.BorderStyle=BorderStyle.FixedSingle;
        Put(name,27,130,244,32,"Player",13,ink);
        count.Minimum=0; count.Maximum=LocalMatch.TargetLimit; count.BorderStyle=BorderStyle.FixedSingle;
        count.ValueChanged+=delegate{
            int n=(int)count.Value,actual=LocalMatch.EffectiveBots(n,false);
            amount.Text=n>actual?"本服最多 "+actual+" 人机":"人机数量";
            amount.ForeColor=n>actual?orange:pale;
        };
        policyTips.SetToolTip(count,"目标可保存至 127。本服大型征服共 64 个位置，为你保留 1 个。");
        Put(count,295,130,130,32,"63",13,ink); count.Value=63;
        Put(new Label(),25,177,180,24,"对战模式",10,pale);
        Put(new Label(),203,177,190,24,"地图",10,pale);
        mode.DropDownStyle=map.DropDownStyle=ComboBoxStyle.DropDownList;
        mode.FlatStyle=map.FlatStyle=FlatStyle.Flat;
        Put(mode,27,204,160,32,"",12,ink);
        Put(map,205,204,220,32,"",12,ink);
        mode.Items.AddRange(new object[]{"大型征服","空域优势"});
        mode.SelectedIndexChanged+=delegate {
            tactics.Enabled=match==null && mode.SelectedIndex==0;
            EnablePolicy();
            var old=Selected;
            map.Items.Clear();
            string key=mode.SelectedIndex==1?BattleMap.Air:BattleMap.Conquest;
            int index=0;
            foreach(var item in BattleMap.All) if(item.Mode==key){
                if(old!=null && item.Id==old.Id)index=map.Items.Count;
                map.Items.Add(item);
            }
            map.SelectedIndex=index;
        };
        mode.SelectedIndex=0;
        Put(sprint,27,255,195,32,"手柄自动冲刺",11,Color.White);
        sprint.Checked=true;
        Put(new Label(),218,260,101,27,"触发幅度",10,pale);
        threshold.Minimum=AutoSprint.MinThreshold;threshold.Maximum=AutoSprint.MaxThreshold;
        threshold.BorderStyle=BorderStyle.FixedSingle;
        Put(threshold,317,255,82,32,"80",12,ink);
        threshold.Value=AutoSprint.DefaultThreshold;
        Put(new Label(),403,259,28,27,"%",11,pale);
        Put(unlock,27,296,400,32,"枪械与配件全解锁（非排位房间）",11,Color.White);
        unlock.Checked=true;
        Put(tactics,27,337,186,32,"战术人机（实验）",11,Color.White);
        Put(nativeMedics,215,337,213,32,"原包协同救援（实验）",10,Color.White);
        policyTips.SetToolTip(nativeMedics,"仅大型征服。原包会同时控制最多 16 名人机的移动、瞄准和射击。已验证人机互救，尚未验证救起玩家。停服还原配置。");
        tactics.Checked=true;
        Put(new Label(),25,384,190,26,"脚步与轻声增强",11,Color.White);
        detail.DropDownStyle=ComboBoxStyle.DropDownList;
        detail.FlatStyle=FlatStyle.Flat;
        detail.Items.AddRange(new object[]{"关闭","轻度","中等","较强"});
        Put(detail,315,379,110,32,"",11,ink);
        detail.SelectedIndex=1;
        Put(balance,27,419,166,32,"动态平衡",11,Color.White);
        balance.Checked=true;
        Put(new Label(),198,424,90,28,"战术推理",10,pale);
        inference.DropDownStyle=ComboBoxStyle.DropDownList;
        inference.FlatStyle=FlatStyle.Flat;
        inference.Items.AddRange(new object[]{"仅规则","自动","CPU","GPU (CUDA)"});
        Put(inference,285,420,140,32,"",11,ink);
        policyTips.SetToolTip(tactics,"双方使用相同的五档枪法分布。30 个人机中各有 3 名新手、6 名较弱、12 名普通、6 名较强和 3 名高手。");
        policyTips.SetToolTip(balance,"持续落后时，部分步兵的瞄准和控枪会更稳定。各档反应时间保持相同分布。");
        policyTips.SetToolTip(inference,"推理控制交火走位、小队配合和报点决策。自动使用 CPU。选择仅规则可关闭两个网络。");
        Disposed+=delegate{policyTips.Dispose();};
        inference.SelectedIndex=1;
        Put(sideTitle,25,463,94,26,"玩家选边",10,pale);
        string template="";
        try{template=File.ReadAllText(Path.Combine(AppDomain.CurrentDomain.BaseDirectory,@"Server\Instance\Admin\Startup.txt"));}
        catch(IOException){}catch(UnauthorizedAccessException){}
        side.DropDownStyle=ComboBoxStyle.DropDownList;
        side.FlatStyle=FlatStyle.Flat;
        side.Items.AddRange(TeamChoice.Labels(template));
        side.SelectedIndex=0;
        Put(side,121,458,154,32,"",11,ink);
        Put(sideNote,285,463,147,27,"入服后自动应用",10,pale);
        Put(swap,285,456,140,34,"应用选边",10,orange,true);
        swap.FlatStyle=FlatStyle.Flat;swap.Cursor=Cursors.Hand;swap.Visible=false;
        policyTips.SetToolTip(side,"自动分配保留游戏分队。开局预选不会强制阵亡。局内改好后点右侧按钮，切图也沿用选择。");
        policyTips.SetToolTip(swap,"在当前地图换队，存活时会结束这条命。选自动分配仅取消选边。");
        side.SelectedIndexChanged+=delegate{UpdateSide();};
        swap.Click+=delegate{
            if(match==null || !match.Ready || match.Changing)return;
            try{
                match.SelectSide(name.Text,side.SelectedIndex);
                SavePreferences(true);
                status.Text=side.SelectedIndex==0?"已取消选边，保留当前队伍。":"已选择 "+side.Text+"，等待服务器确认。";
                UpdateSide();
            }catch(Exception e){status.Text=e.Message;}
        };
        Put(backend,201,19,225,26,"",9.5f,pale);
        backend.TextAlign=ContentAlignment.MiddleRight;
        try {
            var lines=File.ReadAllLines(prefs);
            if(Client.Valid(lines[0])) name.Text=lines[0];
            int n;
            if(lines.Length>1 && int.TryParse(lines[1],out n) && n>=0 && n<=LocalMatch.TargetLimit) count.Value=n;
            var previous=lines.Length>2?BattleMap.FromKey(lines[2]):null;
            if(previous!=null){mode.SelectedIndex=previous.Mode==BattleMap.Air?1:0;map.SelectedItem=previous;}
            sprint.Checked=AutoSprint.Enabled(lines);
            threshold.Value=AutoSprint.ReadThreshold(lines);
            unlock.Checked=lines.Length<=5 || lines[5]!="0";
            tactics.Checked=Array.IndexOf(lines,"tactics=0")<0;
            balance.Checked=Array.IndexOf(lines,"balance=0")<0;
            nativeMedics.Checked=Array.IndexOf(lines,"nativeMedics=1")>=0;
            side.SelectedIndex=TeamChoice.Saved(lines);
            for(int v=0;v<=3;v++)if(Array.IndexOf(lines,"inference="+v)>=0)inference.SelectedIndex=v;
            for(int v=0;v<=3;v++)if(Array.IndexOf(lines,"detail="+v)>=0)detail.SelectedIndex=v;
        } catch(IOException) {} catch(UnauthorizedAccessException) {} catch(IndexOutOfRangeException) {}
        threshold.Enabled=sprint.Checked;
        sprint.CheckedChanged+=OptionChanged;
        threshold.ValueChanged+=OptionChanged;
        unlock.CheckedChanged+=OptionChanged;
        tactics.CheckedChanged+=OptionChanged;
        tactics.CheckedChanged+=delegate{EnablePolicy();};
        EnablePolicy();
        balance.CheckedChanged+=OptionChanged;
        nativeMedics.CheckedChanged+=OptionChanged;
        inference.SelectedIndexChanged+=OptionChanged;
        detail.SelectedIndexChanged+=OptionChanged;
        Put(now,25,498,404,24,"首次使用战术人机时需等待地图寻路数据生成。",10,orange,true);
        Put(status,25,529,405,67,"请先连接手柄。点「启动游戏」，再到「伺服器瀏覽器」的「遊戲」页加入 Blue Archive。",10,pale);
        foreach(var b in new[]{change,copy}){b.FlatStyle=FlatStyle.Flat;b.FlatAppearance.BorderColor=pale;b.Cursor=Cursors.Hand;b.Visible=false;}
        Put(change,27,527,192,37,"切换地图",10,Color.White,true);
        Put(copy,231,527,194,37,"复制人机指令",10,Color.White,true);
        change.Click+=delegate {
            if(match==null || !match.Ready || match.Changing)return;
            try{
                if(match.Current==Selected){status.Text="已在该地图，无需切换。";return;}
                match.Switch(Selected); SavePreferences();
                change.Enabled=mode.Enabled=map.Enabled=false;
                status.Text="正在切换到 "+Selected.Label+"…";
            } catch(Exception e){status.Text=e.Message;}
        };
        copy.Click+=delegate{
            try{
                int actual=LocalMatch.EffectiveBots((int)count.Value,false);
                if(match!=null && match.Adaptive){
                    match.SetBots((int)count.Value);SavePreferences();
                    status.Text=actual<count.Value?"已保存目标 "+count.Value+"，本服最多 "+actual+" 个人机。":
                        "人机已设为 "+actual+"，双方会逐步调整。";return;
                }
                string cmd="!setbot "+actual; Clipboard.SetText(cmd);SavePreferences();
                status.Text="已复制 "+cmd+"，请在游戏聊天框中粘贴并发送。";}
            catch(Exception e){status.Text=e.Message;}
        };
        go.FlatStyle=FlatStyle.Flat; go.FlatAppearance.BorderSize=0; go.BackColor=orange; go.Cursor=Cursors.Hand;
        Put(go,27,624,192,50,"启动游戏",13,ink,true);
        browser.FlatStyle=FlatStyle.Flat; browser.FlatAppearance.BorderColor=orange;
        browser.BackColor=ink; browser.Cursor=Cursors.Hand;
        Put(browser,231,624,194,50,"网页查看",13,orange,true);
        float scale;
        using(var g=CreateGraphics()) scale=g.DpiX/96f;
        if(scale>1f) Scale(new SizeF(scale,scale));
        go.Click+=delegate {if(match==null) {web=false;Begin();}else if(!sent && match.Ready) OpenClient();else if(ConfirmStop()) Reset("服务已关闭。");};
        browser.Click+=delegate {
            if(match==null) {web=true; Begin();return;}
            if(LocalMatch.Playing()) {status.Text="游戏正在运行。网页选服需要先退出游戏，再从启动器进入。";return;}
            try {Process.Start(new ProcessStartInfo(RoomUrl()){UseShellExecute=true});}
            catch(Exception e) {status.Text=e.Message;}
        };
        AcceptButton=go;
        timer.Tick+=delegate {try{TickMatch();} catch(Exception e){Reset(e.Message);} };
        FormClosing+=delegate(object sender,FormClosingEventArgs e) {
            if(!ConfirmStop()){e.Cancel=true;return;}
            if(training!=null && !training.IsDisposed)training.RequestPause();
            timer.Stop(); stop.Set();
            if(match!=null){
                match.Dispose();
                if(match.RestoreWarning!=null)MessageBox.Show(match.RestoreWarning,"原包救援配置");
            }
        };
        Disposed+=delegate {StopDetail();};
        Shown+=delegate { name.SelectAll(); name.Focus(); };
    }
    static string RoomUrl() {
        const string host="http://127.0.0.1";
        const string list="/bf4/zh/servers/pc/";
        var req=(System.Net.HttpWebRequest)System.Net.WebRequest.Create(host+list);
        req.Proxy=null; req.Timeout=3000; req.ReadWriteTimeout=3000; req.AllowAutoRedirect=false;
        using(var response=req.GetResponse())
        using(var reader=new StreamReader(response.GetResponseStream(),Encoding.UTF8)) {
            string page=reader.ReadToEnd();
            var link=System.Text.RegularExpressions.Regex.Match(page,@"/bf4/zh/servers/show/pc/[0-9a-fA-F-]{36}/");
            return host+(link.Success ? link.Value : list);
        }
    }
    static bool CanResume() {
        return LocalMatch.Running("bf4_no_drm") && LocalMatch.Running("BF4Launcher");
    }
    bool ConfirmStop() {
        if(match==null)return true;
        if(requesting)return false;
        return !LocalMatch.Playing() || MessageBox.Show("关闭本机服务器将中断当前对战，确定关闭吗？",Text,MessageBoxButtons.YesNo,MessageBoxIcon.Question)==DialogResult.Yes;
    }
    void OptionChanged(object sender,EventArgs args) {
        threshold.Enabled=sprint.Checked;
        if(sender==detail){StopDetail();soundFailed=false;UpdateDetail();}
        try {SavePreferences(true);}
        catch(Exception e) {status.Text="选项保存失败  "+e.Message;}
    }
    void StopDetail(){
        if(detailPlayer==null)return;
        try{if(!detailPlayer.HasExited)detailPlayer.Kill();}
        catch(InvalidOperationException){}catch(Win32Exception){}
        detailPlayer.Dispose();detailPlayer=null;
    }
    void UpdateDetail(){
        if(!playing || soundFailed || detail.SelectedIndex<1)return;
        if(detailPlayer!=null){
            if(!detailPlayer.HasExited)return;
            soundFailed=true;
            StopDetail();
            status.Text="轻声增强不可用，使用游戏原声。切换强度可重试。";
            return;
        }
        var games=Process.GetProcessesByName("bf4_no_drm");
        try{
            foreach(var p in games)if(p.MainWindowHandle!=IntPtr.Zero){
                detailPlayer=Process.Start(new ProcessStartInfo(Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"BF4Quiet.exe"),
                    p.Id+" "+detail.SelectedIndex+" "+parentId){UseShellExecute=false,CreateNoWindow=true});
                break;
            }
        }catch(InvalidOperationException){}catch(Win32Exception){soundFailed=true;status.Text="轻声增强未启动，使用游戏原声。";}
        finally{foreach(var p in games)p.Dispose();}
    }
    void SavePreferences(bool optionsOnly=false) {
        Directory.CreateDirectory(Path.GetDirectoryName(prefs));
        var lines=new[]{name.Text,count.Value.ToString(),Selected.Key,sprint.Checked?"1":"0",
                        threshold.Value.ToString(),unlock.Checked?"1":"0",
                        tactics.Checked?"tactics=1":"tactics=0","detail="+detail.SelectedIndex,
                        balance.Checked?"balance=1":"balance=0","inference="+inference.SelectedIndex,
                        nativeMedics.Checked?"nativeMedics=1":"nativeMedics=0",
                        "side="+(match==null?side.SelectedIndex:match.Side.Wanted)};
        if(File.Exists(prefs)) {
            var old=File.ReadAllLines(prefs);
            if(optionsOnly && old.Length>=3)Array.Copy(old,lines,3);
            if(!AutoSprint.GuardEnabled(old)) {
                Array.Resize(ref lines,lines.Length+1);
                lines[lines.Length-1]="ime=0";
            }
        }
        string tmp=prefs+".new";
        File.WriteAllLines(tmp,lines);
        if(File.Exists(prefs))File.Replace(tmp,prefs,null);
        else File.Move(tmp,prefs);
    }
    void Begin() {
        if(training!=null && !training.IsDisposed)training.RequestPause();
        if(web && LocalMatch.Playing()){status.Text="请先退出正在运行的游戏，再使用网页选服。";return;}
        name.Text=name.Text.Trim();
        if(!Client.Valid(name.Text)){status.Text="昵称请用 3 至 16 个字母、汉字、数字、下划线或短横线。";name.Focus();return;}
        try {
            SavePreferences();stop.Reset();
            match=new LocalMatch{NativeMedics=nativeMedics.Checked};
            match.SelectSide(name.Text,side.SelectedIndex);
            side.Enabled=false;
            bool resume=CanResume();
            match.Start((int)count.Value,Selected,unlock.Checked,resume,tactics.Checked,inference.SelectedIndex,balance.Checked);
            tactics.Enabled=false;EnablePolicy();
            copy.Text=match.Adaptive?"应用人机数量":"复制人机指令";
            sent=resume;
            name.Enabled=count.Enabled=mode.Enabled=map.Enabled=browser.Enabled=unlock.Enabled=false;
            SetRoomButton(false);
            now.Text="正在准备  ·  "+Selected.Label;
            status.Text=match.Status; go.Text="取消启动"; AcceptButton=null; timer.Start();
        }catch(Exception e){Reset(e.Message);}
    }
    void OpenClient() {
        // ShellExecute may pump window messages during UAC. No tick can inspect a half-started client.
        timer.Stop(); requesting=true;
        sent=true; go.Enabled=false; go.Text=web?"正在登录…":"正在打开游戏…"; status.Text="请确认 Windows 的权限提示。";
        try {
            helper=Process.Start(new ProcessStartInfo(Application.ExecutablePath,(web?"--battlelog ":"--client ")+name.Text+" "+parentId) {
                WorkingDirectory=AppDomain.CurrentDomain.BaseDirectory,UseShellExecute=true,Verb="runas"
            });
        } catch(Win32Exception e) {
            Reset(e.NativeErrorCode==1223?"已取消启动，本机服务已关闭。":e.Message);
        } finally {
            requesting=false;
            if(match!=null)timer.Start();
        }
    }
    void UpdateSide(){
        bool ready=match!=null && match.Ready;
        bool commander=ready && match.Side.Commanders.Local;
        swap.Visible=ready && !commander;sideNote.Visible=!ready || commander;
        sideNote.Text=commander?"指挥期间暂停选边":"入服后自动应用";
        side.Enabled=match==null || (ready && !match.Changing && !commander);
        int team=ready?match.Side.Current:0, target=side.SelectedIndex;
        sideTitle.Text=commander?team+" 队指挥官":team==0?"玩家选边":"当前 "+team+" 队";
        if(!ready)return;
        bool same=match.Side.Wanted==target;
        swap.Enabled=side.Enabled && !(same && (target==0 || target==team || match.Side.Moving));
        swap.Text=same && match.Side.Moving?"换边中…":
            target==0?(same?"自动分配中":"取消选边"):
            team==0?"应用选边":target==team?(same?"已在本队":"保留本队"):"换边并重部署";
    }
    void TickMatch() {
        if(match==null || requesting)return;
        match.Poll();
        UpdateSide();
        backend.Text=match.AdvisorStatus;
        if(!match.Ready){status.Text=match.Status;return;}
        if(!change.Visible){
            status.Top=copy.Bottom+6;status.Height=go.Top-status.Top-2;
            change.Visible=copy.Visible=true; count.Enabled=true;
            go.Text="关闭服务";
        }
        now.Text="当前  ·  "+match.Current.Label;
        map.Enabled=change.Enabled=!match.Changing;
        mode.Enabled=!match.Adaptive && !match.Changing;
        change.Text=match.Changing?"切换中…":"切换地图";
        var notice=match.TakeNotice(); if(notice!=null)status.Text=notice;
        if(!sent){OpenClient();return;}
        if(helper!=null && (!go.Enabled || helper.HasExited)) {
            bool ok=!helper.HasExited || helper.ExitCode==0;
            if(helper.HasExited){helper.Dispose();helper=null;}
            go.Enabled=true; go.Text="关闭服务";
            status.Text=ok?"游戏启动中，请在游戏里加入 Blue Archive。":"请在 Mod 登录器中点击「启动游戏」，然后加入 Blue Archive。";
            if(web) {
                SetRoomButton(true);
                browser.Text="打开房间"; browser.Enabled=true;
                status.Text="点「打开房间」查看详情。网页加入可能卡住，进入对局请关闭服务后点「启动游戏」。";
            }
        }
        if(LocalMatch.Playing()) {
            if(!playing) {
                playing=true;
                SetRoomButton(false);go.Text="关闭服务"; status.Text=match.Adaptive?"首次进入地图需生成寻路数据。切图将结束本回合。":"切图会结束本回合。调整人数请复制指令，在游戏聊天框粘贴并发送。";
                WindowState=FormWindowState.Minimized;
            }
            UpdateDetail();
        } else if(playing) {
            Reset("游戏已退出，本机服务已关闭。"); Close();
        }
    }
    void Reset(string message) {
        timer.Stop();
        StopDetail();soundFailed=false;
        tactics.Enabled=mode.SelectedIndex==0;
        EnablePolicy();backend.Text="";
        stop.Set();
        if(match!=null) {match.Dispose(); if(match.RestoreWarning!=null)message=match.RestoreWarning;match=null;}
        if(helper!=null) {try{helper.WaitForExit(900);}catch(Win32Exception){}helper.Dispose();helper=null;}
        sent=playing=false;
        UpdateSide();
        name.Enabled=count.Enabled=go.Enabled=browser.Enabled=map.Enabled=mode.Enabled=unlock.Enabled=true;
        change.Visible=copy.Visible=false; status.Top=change.Top;status.Height=go.Top-status.Top-3;
        SetRoomButton(true);
        now.Text="开服后可随时返回这里切换地图。";
        browser.Text="网页查看"; web=false;
        status.Text=message; go.Text="启动游戏"; AcceptButton=go;
    }
}
