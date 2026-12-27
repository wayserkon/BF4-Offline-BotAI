using System;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Text;
using System.Net;
using System.Net.Sockets;
using System.Text.RegularExpressions;

internal sealed class BattleMap {
    public readonly string Id,Title,Mode;
    public const string Conquest="ConquestLarge0", Air="AirSuperiority0";
    BattleMap(string id,string title,string mode=Conquest) {Id=id;Title=title;Mode=mode;}
    public override string ToString(){return Title;}
    public string Key {get{return Id+" "+Mode;}}
    public string Label {get{return Title+"  ·  "+(Mode==Air?"空域优势":"大型征服");}}
    static readonly BattleMap[] Catalog={
        new BattleMap("XP0_Metro","地铁行动"),new BattleMap("MP_Siege","上海之围"),
        new BattleMap("MP_Prison","极地监狱"),new BattleMap("MP_Resort","度假胜地"),
        new BattleMap("MP_Abandoned","废弃工厂"),new BattleMap("XP5_Night_01","废弃工厂 · 大夜班"),
        new BattleMap("XP3_Prpganda","政宣口号"),new BattleMap("XP3_MarketPl","红桥市场"),
        new BattleMap("MP_Tremors","破晓行动"),new BattleMap("XP1_003","桂林群山"),
        new BattleMap("MP_TheDish","广播中心"),new BattleMap("MP_Naval","西沙风暴"),
        new BattleMap("XP1_001","丝绸之路",Air),new BattleMap("XP1_002","阿尔泰山",Air),
        new BattleMap("XP1_003","桂林群山",Air),new BattleMap("XP1_004","龙隘之战",Air),
        new BattleMap("XP7_Valley","龙之谷 2015",Air)
    };
    // Sparta checks every map in the rotation at join time, even when the current map is Metro.
    public static readonly BattleMap[] All=Playable();
    static BattleMap[] Playable() {
        string version=Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"version.json");
        if(!File.Exists(version) || !Client.Compatible(File.ReadAllText(version)))return Catalog;
        return Catalog.Where(x=>x.Id!="XP5_Night_01" && x.Id!="XP7_Valley").ToArray();
    }
    public static BattleMap FromKey(string key) {return All.FirstOrDefault(x=>x.Key==key);}
    public static BattleMap FromInfo(string[] info) {
        return All.FirstOrDefault(x=>String.Equals(x.Id,info[5],StringComparison.OrdinalIgnoreCase) &&
            String.Equals(x.Mode,info[4],StringComparison.OrdinalIgnoreCase));
    }
    public void Prepare(string server,string instance,string password,bool unlockAll) {
        string source=Path.Combine(server,"Instance"), admin=Path.Combine(instance,"Admin");
        Directory.CreateDirectory(admin);
        foreach(string f in new[]{"BanList.txt","ReservedSlotsList.txt"})
            if(File.Exists(Path.Combine(source,"Admin",f))) File.Copy(Path.Combine(source,"Admin",f),Path.Combine(admin,f),true);
        string guid=Path.Combine(source,"serverid.dat"), dest=Path.Combine(instance,"serverid.dat");
        if(File.Exists(guid) && !File.Exists(dest))File.Copy(guid,dest);
        var utf=new UTF8Encoding(false);
        string cfg=File.ReadAllText(Path.Combine(source,"Admin","Startup.txt"));
        cfg=Regex.Replace(cfg,@"(?im)^admin\.password[ \t]+[^\r\n]*","");
        if(unlockAll) {
            // Ranked servers force "stats".
            cfg=Regex.Replace(cfg,@"(?im)^[ \t]*vars\.(?:serverType|unlockMode)[ \t]+[^\r\n]*","");
            cfg="vars.serverType UNRANKED\r\n"+cfg.TrimEnd()+"\r\nvars.unlockMode all";
        }
        File.WriteAllText(Path.Combine(admin,"Startup.txt"),cfg.TrimEnd()+"\r\nadmin.password "+password+"\r\n",utf);
        // Only the launcher's dedicated rotation is changed. Keep the original server intact.
        var order=new[]{this}.Concat(All.Where(x=>x!=this && x.Mode==Mode)).Concat(All.Where(x=>x.Mode!=Mode));
        File.WriteAllLines(Path.Combine(admin,"MapList.txt"),order.Select(x=>x.Key+" 1"),utf);
    }
}

internal sealed class ConsoleRejection : IOException {
    public readonly string Code;
    public ConsoleRejection(string code):base("服务器未执行操作（"+code+"）。"){Code=code;}
}

internal sealed class LocalConsole : IDisposable {
    readonly TcpClient socket=new TcpClient();
    readonly BinaryReader input;
    readonly BinaryWriter output;
    int sequence;
    public LocalConsole(int port) {
        try {
            socket.ReceiveTimeout=1300;socket.SendTimeout=1300;
            socket.Connect(IPAddress.Loopback,port);
            input=new BinaryReader(socket.GetStream());output=new BinaryWriter(socket.GetStream());
        } catch {socket.Close();throw;}
    }
#if BP_TRIAL_KILLS
    // Dedicated authenticated connection. Other console commands never share the event stream.
    internal Stream TrialStream {get{return socket.GetStream();}}
    internal uint NextTrialSequence(){return (uint)sequence++;}
    internal bool TrialReadable(){return socket.Client.Poll(200000,SelectMode.SelectRead);}
#endif
    public string[] Send(params string[] args) {
        var words=args.Select(x=>Encoding.UTF8.GetBytes(x)).ToArray();
        output.Write(sequence++);output.Write(12+words.Sum(w=>w.Length+5));output.Write(words.Length);
        foreach(var w in words){output.Write(w.Length);output.Write(w);output.Write((byte)0);}
        output.Flush();
        int reply=input.ReadInt32(),size=input.ReadInt32(),count=input.ReadInt32();
        if((reply&0x3fffffff)!=sequence-1 || size<12 || size>65536 || count<1 || count>(size-12)/5) throw new IOException("管理端口响应无效。");
        var result=new string[count];
        for(int i=0;i<count;i++){
            int len=input.ReadInt32();
            if(len<0 || len>4096 || (size-=len+5)<12) throw new IOException("管理端口数据异常。");
            result[i]=Encoding.UTF8.GetString(input.ReadBytes(len));
            if(input.ReadByte()!=0)throw new IOException("管理端口数据不完整。");
        }
        if(result[0]!="OK")throw new ConsoleRejection(result[0]);
        return result;
    }
    public void Switch(BattleMap target,string password) {
        Send("login.plainText",password);
        var rows=Send("mapList.list");
        int index=-1;
        for(int i=3;i+2<rows.Length;i+=3)
            if(String.Equals(rows[i]+" "+rows[i+1],target.Key,StringComparison.OrdinalIgnoreCase)){index=(i-3)/3;break;}
        if(index<0)throw new IOException("当前轮换里没有这张地图，请选好地图后重新开服。");
        Send("mapList.setNextMapIndex",index.ToString());
        Send("mapList.runNextRound");
    }
    public void CheckAllWeapons(string password) {
        Send("login.plainText",password);
        if(!Send("vars.unlockMode").Skip(1).Contains("all",StringComparer.OrdinalIgnoreCase))
            throw new InvalidOperationException("服务器未启用全解锁，请检查离线房间设置。");
    }
    public void Dispose(){socket.Close();}
}
