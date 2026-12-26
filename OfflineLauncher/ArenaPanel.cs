using System;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Text;
using System.Text.RegularExpressions;
using System.Windows.Forms;

internal sealed class ArenaPanel : Form {
    static readonly string Lab=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
        @"BF4Offline\tests\engagement-v1");
    static readonly string Python=Path.Combine(Lab,@"training-cu128\Scripts\python.exe");
    static readonly string Root=Path.Combine(Lab,"v2");
    static readonly string Code=Path.Combine(Root,"code");
    readonly ComboBox mode=new ComboBox {DropDownStyle=ComboBoxStyle.DropDownList,FlatStyle=FlatStyle.Flat};
    bool Spatial {get{return mode.SelectedIndex==0;}}
    string Data {get{return Path.Combine(Root,Spatial?"space":"center");}}
    string PauseFile {get{return Path.Combine(Data,"pause");}}
    static readonly string Game=Path.Combine(AppDomain.CurrentDomain.BaseDirectory,@"OfflineAI\Server");
    readonly Timer timer=new Timer{Interval=500};
    readonly Label state=new Label(),number=new Label(),metrics=new Label(),message=new Label();
    readonly Button run=new Button(),pause=new Button();
    readonly CheckBox repeat=new CheckBox();
    readonly ProgressBar bar=new ProgressBar();
    readonly Color accent=Color.FromArgb(255,155,71);
    readonly Color pale=Color.FromArgb(172,191,205);
    readonly Func<bool> busy;
    Process child;
    bool stop,queued,failed;
    DateTime next,started;
    string error="";
    public ArenaPanel(Func<bool> playing){
        busy=playing;
        Text="战地 4 · AI 训练中心";StartPosition=FormStartPosition.CenterParent;
        BackColor=Color.FromArgb(19,27,36);ForeColor=Color.White;
        FormBorderStyle=FormBorderStyle.FixedDialog;MaximizeBox=false;MinimizeBox=true;
        AutoScaleMode=AutoScaleMode.None;ClientSize=new Size(514,508);
        Put(mode,26,14,284,29,"",10,accent);
        mode.BackColor=BackColor;
        mode.Items.AddRange(new object[]{"自由选位  ·  CPU","短距离动作  ·  CUDA"});
        mode.SelectedIndex=0;
        Put(state,320,16,168,26,"读取中",10,pale);state.TextAlign=ContentAlignment.MiddleRight;
        Put(number,22,50,474,48,"尚无记录",21,ForeColor);
        Put(bar,26,107,462,7,"",9,pale);
        Put(metrics,24,128,469,54,"",10,pale);
        Put(new Label(),24,188,308,28,"64 人实战验证  ·  独立记录",11,ForeColor);
        var more=new Button {FlatStyle=FlatStyle.Flat};
        Put(more,354,182,134,31,"查看任务统计",9,accent);
        var details=new TextBox {Multiline=true,ReadOnly=true,ScrollBars=ScrollBars.Vertical,
            Visible=false,BackColor=BackColor,BorderStyle=BorderStyle.None,TabStop=false};
        Put(details,24,222,466,180,"",10,pale);
        var real=new Label();
        Put(real,24,222,470,82,"尚无实战报告",10,pale);
        Action load=delegate{
            string file=Path.Combine(Root,Spatial?"space-real.txt":"real.txt");
            real.Text="尚无实战报告";
            try{if(File.Exists(file))real.Text=File.ReadAllText(file,Encoding.UTF8);}catch(IOException){}
            more.Text=Spatial?"查看选位统计":"查看任务统计";
        };
        load();
        mode.SelectedIndexChanged+=delegate{failed=stop=false;load();UpdatePanel();};
        Put(repeat,26,310,462,30,"空闲时循环训练，每批间隔 60 秒",10,ForeColor);
        Put(message,24,349,466,56,"",9.5f,pale);
        int expanded=0;
        var note=new Label();
        more.Click+=delegate{
            if(!details.Visible){
                try{details.Text=File.ReadAllText(Path.Combine(Root,Spatial?"space-details.txt":"tasks.txt"),Encoding.UTF8)
                    .Replace("\r\n","\n").Replace("\n","\r\n");}
                catch(IOException){details.Text="尚无分工测试记录。";}
                details.SelectionStart=0;details.SelectionLength=0;details.ScrollToCaret();
            }
            details.Visible=!details.Visible;
            int change=-expanded;
            if(details.Visible){
                int room=Screen.FromControl(this).WorkingArea.Bottom-Bottom-16;
                change=expanded=Math.Max(0,Math.Min(room,more.Height*4));
            }else expanded=0;
            Height+=change;details.Height+=change;
            run.Top+=change;pause.Top+=change;note.Top+=change;
            real.Visible=message.Visible=repeat.Visible=!details.Visible;
            more.Text=details.Visible?"返回训练概览":Spatial?"查看选位统计":"查看任务统计";
            mode.Tag=details.Visible;
            UpdatePanel();
        };
        Put(run,26,416,218,41,"继续训练 128 轮",11,BackColor);
        Put(pause,258,416,230,41,"暂停并保存",11,ForeColor);
        Put(note,24,469,466,26,"训练只更新候选权重。日常游戏继续使用稳定版。",9,pale);
        run.FlatStyle=pause.FlatStyle=FlatStyle.Flat;run.BackColor=accent;
        run.Click+=delegate{BeginBatch();};
        pause.Click+=delegate{RequestPause();};
        repeat.CheckedChanged+=delegate{if(!repeat.Checked)queued=false;};
        timer.Tick+=delegate{UpdatePanel();};
        FormClosed+=delegate{RequestPause();timer.Dispose();if(child!=null)child.Dispose();};
        using(var g=CreateGraphics())if(g.DpiX>96)Scale(new SizeF(g.DpiX/96,g.DpiX/96));
        UpdatePanel();timer.Start();
    }
    void Put(Control c,int x,int y,int w,int h,string text,float pt,Color color){
        c.Text=text;c.Font=new Font("Microsoft YaHei UI",pt);c.ForeColor=color;
        c.SetBounds(x,y,w,h);Controls.Add(c);
    }
    public void RequestPause(){
        queued=false;repeat.Checked=false;
        if(child==null || child.HasExited)return;
        try{File.WriteAllText(PauseFile,"pause");stop=true;}
        catch(IOException e){message.Text=e.Message;}
    }
    void BeginBatch(){
        if(child!=null || busy())return;
        try{
            queued=false;failed=false;stop=false;error="";
            if(!File.Exists(Python) || !File.Exists(Path.Combine(Code,Spatial?"spatial.py":"arena.py")))
                throw new IOException("未找到本机训练环境。");
            Directory.CreateDirectory(Data);
            if(File.Exists(PauseFile))File.Delete(PauseFile);
            var cmd=Spatial?"-B spatial.py":"-B arena.py \""+Game+"\"";
            var start=new ProcessStartInfo(Python,cmd+" \""+Data+"\" --rounds 128"){
                WorkingDirectory=Code,UseShellExecute=false,CreateNoWindow=true,WindowStyle=ProcessWindowStyle.Hidden,
                RedirectStandardError=true,RedirectStandardOutput=true};
            start.EnvironmentVariables["PYTHONIOENCODING"]="utf8";
            var p=new Process{StartInfo=start};
            p.ErrorDataReceived+=delegate(object sender,DataReceivedEventArgs e){if(!String.IsNullOrEmpty(e.Data))error=e.Data;};
            p.OutputDataReceived+=delegate{};
            p.Start();child=p;p.BeginErrorReadLine();p.BeginOutputReadLine();
            started=DateTime.UtcNow;
        }catch(Exception e){failed=true;error=e.Message;queued=false;}
        UpdatePanel();
    }
    static long Read(string text,string key){
        long value;var m=Regex.Match(text,"\""+key+"\"\\s*:\\s*([0-9]+)");
        return m.Success && long.TryParse(m.Groups[1].Value,out value)?value:0;
    }
    void UpdatePanel(){
        if(child!=null && child.HasExited){
            child.WaitForExit();failed=child.ExitCode!=0;child.Dispose();child=null;
            queued=!failed && !stop && repeat.Checked;
            next=DateTime.UtcNow.AddSeconds(60);
        }
        bool game=busy();
        if(game && child!=null && !stop)RequestPause();
        if(queued && !game && DateTime.UtcNow>=next){BeginBatch();return;}
        bool live=child!=null;
        run.Enabled=!live && !game && !queued;pause.Enabled=queued || (live && !stop);
        mode.Enabled=!live && !queued && !Object.Equals(mode.Tag,true);
        state.Text=live?(stop?"正在保存":Spatial?"CPU 训练中":"GPU 训练中"):failed?"训练中断":game?"游戏优先":
            queued?"等待下一批":stop?"已暂停":"空闲";
        string s="";
        try{
            string path=Path.Combine(Data,"status.json");
            using(var f=new FileStream(path,FileMode.Open,FileAccess.Read,FileShare.ReadWrite|FileShare.Delete))
            using(var reader=new StreamReader(f))s=reader.ReadToEnd();
        }catch(IOException){}
        long round=Read(s,"rounds"),target=Read(s,"target");
        number.Text=Read(s,"samples").ToString("N0")+"  条模拟决策";
        bar.Value=target>0?(int)Math.Min(100,100*round/target):0;
        metrics.Text="累计 "+round.ToString("N0")+" 轮     ·     参数更新 "+Read(s,"updates").ToString("N0")+" 次\r\n"+
            (Spatial?"3 对 3 自我对战    /    每次比较 12 个位置":"3 对 3 自我对战    /    5 张训练图    /    2 张验证图");
        message.Text=failed?"训练失败  "+error:live?"本批已运行 "+(int)(DateTime.UtcNow-started).TotalSeconds+
            " 秒。每 8 轮保存，启动游戏或关闭训练窗口会暂停。":
            queued?"下一批约 "+Math.Max(0,(int)(next-DateTime.UtcNow).TotalSeconds)+" 秒后开始。":
            "游戏启动后暂停，关闭训练窗口会停止循环。";
    }
}
