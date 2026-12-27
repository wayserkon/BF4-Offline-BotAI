using System;
using System.IO;
using System.Text;
using System.Text.RegularExpressions;

// Only valid after a complete two-team RCON roster. Never retain the names.
internal struct CommanderSeats {
    internal int Mask;
    internal uint First,Second;
    internal bool Local;

    // chat.c queues who[64]. A truncated or undecodable name cannot identify a sender.
    internal static uint NameHash(string name){
        if(String.IsNullOrWhiteSpace(name) || name.Length>63 || name.IndexOf('\0')>=0 ||
           name.IndexOf('\ufffd')>=0)return 0;
        var bytes=Encoding.UTF8.GetBytes(name);
        if(bytes.Length>63)return 0;
        uint hash=2166136261u;
        foreach(byte b in bytes)hash=unchecked((hash^b)*16777619u);
        return hash;
    }
}

// Match the launcher's nickname, never the first player or a bot's faction suffix.
internal sealed class TeamChoice {
    public int Wanted {get;private set;}
    public int Current {get;private set;}
    public bool Pending {get;private set;}
    internal CommanderSeats Commanders {get;private set;}
    public bool Moving {get{return Pending && Current!=0;}}
    string player,round;
    bool manual,submitted;
    DateTime deadline;
    public string Notice {get;private set;}

    public static int Saved(string[] lines){
        if(Array.IndexOf(lines,"side=1")>=0)return 1;
        return Array.IndexOf(lines,"side=2")>=0?2:0;
    }
    public static string Label(int id,string code){
        string country=code=="0"?"美军":code=="1"?"俄军":code=="2"?"中方":"";
        return id+" 队"+(country==""?"":" · "+country);
    }
    public static string[] Labels(string template){
        string[] result={"自动分配","1 队","2 队"};
        foreach(Match m in Regex.Matches(template,@"(?im)^[ \t]*vars\.teamFactionOverride[ \t]+([12])[ \t]+(\S+)")){
            int id=int.Parse(m.Groups[1].Value);
            result[id]=Label(id,m.Groups[2].Value);
        }
        return result;
    }
    public void Select(string name,int side,bool immediate){
        if(!Client.Valid(name) || side<0 || side>2)throw new ArgumentException("选边参数无效。");
        if(Commanders.Local)return;
        int known=player==name?Current:0;
        player=name;Wanted=side;
        Reset();
        Current=known;manual=immediate && known!=0 && side!=known;
    }
    public void Reset(){
        Current=0;manual=submitted=false;Pending=Wanted>0;
        Commanders=default(CommanderSeats);
        deadline=DateTime.MinValue;Notice=null;
    }
    public string TakeNotice(){string n=Notice;Notice=null;return n;}
    void Finish(string message){
        Pending=manual=submitted=false;Notice=message;
    }

    // BF4 returns a column dictionary, then a count and fixed-width rows.
    static int Field(string[] r,int width,string key){
        int i=Array.IndexOf(r,key,2,width);
        return i<0 || Array.LastIndexOf(r,key,width+1,width)!=i?-1:i-2;
    }
    internal static bool Read(string[] r,string name,int target,out int current,out int size,out int squad,
                              out CommanderSeats commanders){
        current=size=squad=0;
        commanders=default(CommanderSeats);
        int width,n;
        if(r==null || r.Length<4 || r[0]!="OK" || !int.TryParse(r[1],out width) ||
           width<2 || width>64 || r.Length<width+3 || !int.TryParse(r[width+2],out n) ||
           n<0 || n>128 || r.Length!=3+(n+1)*width)return false;
        int nick=Field(r,width,"name"),side=Field(r,width,"teamId"),type=Field(r,width,"type");
        if(nick<0 || side<0 || type<0)return false;
        int sq=Field(r,width,"squadId");
        int[] slots=new int[33];
        bool seen=false;
        var seats=new CommanderSeats{Mask=4};
        for(int i=3+width;i<r.Length;i+=width){
            int t;
            if(!int.TryParse(r[i+side],out t) || t<0 || t>2)return false;
            bool local=name!=null && String.Equals(name,r[i+nick],StringComparison.Ordinal);
            if(local && seen)return false;
            seen|=local;
            // RCON player types: soldier, spectator, PC commander, mobile commander.
            string role=r[i+type];
            if(role=="1")continue;
            if(role=="2" || role=="3"){
                if(t==0)return false;
                uint id=(seats.Mask&t)==0?CommanderSeats.NameHash(r[i+nick]):0;
                if(t==1)seats.First=id;else seats.Second=id;
                seats.Mask|=t;
                if(local){current=t;seats.Local=true;}
                continue;
            }
            if(role!="0")return false;
            if(t==target){
                size++;
                int id;
                if(sq>=0 && int.TryParse(r[i+sq],out id) && id>0 && id<slots.Length)slots[id]++;
            }
            if(local)current=t;
        }
        // Suppress ambiguous chat identities, including a collision with a soldier.
        if(seats.First!=0 || seats.Second!=0){
            int first=0,second=0;
            for(int i=3+width;i<r.Length;i+=width){
                uint id=CommanderSeats.NameHash(r[i+nick]);
                if(id==seats.First)first++;
                if(id==seats.Second)second++;
            }
            if(first!=1)seats.First=0;
            if(second!=1)seats.Second=0;
        }
        commanders=seats;
        // Prefer a nearly full squad. Its remaining seats are handled by the usual squad fill.
        if(sq>=0)for(int id=1;id<slots.Length;id++)
            if(slots[id]<5 && (squad==0 || slots[id]>slots[squad]))squad=id;
        return true;
    }

    // Called only for the local room on a loaded map. A move is submitted
    // once and verified against the next scoreboard, even on an OK reply.
    public void Observe(string key,int maxPlayers,string[] roster,DateTime now,
                        Action<int> reserve,Action<string,int,int,bool> move){
        if(round!=key){
            if(round!=null)Reset();
            round=key;
        }
        int team,size,squad;
        CommanderSeats seats;
        bool valid=Read(roster,player,Wanted,out team,out size,out squad,out seats);
        Commanders=seats;
        if(!valid){
            if(reserve!=null)reserve(0);
            Current=0;
            if(Pending)Finish("名单格式异常或有同名玩家，未继续换边。");
            return;
        }
        if(team==0){
            if(Current!=0){Reset();Commanders=seats;}
            if(reserve!=null)reserve(0);
            return;
        }
        Current=team;
        if(seats.Local){
            if(reserve!=null)reserve(0);
            Finish(null);
            return;
        }
        if(!Pending)return;
        if(team==Wanted){
            if(reserve!=null)reserve(0);
            Finish("已确认在 "+team+" 队。");
            return;
        }
        if(deadline==DateTime.MinValue)deadline=now.AddSeconds(30);
        if(now>=deadline){
            if(reserve!=null)reserve(0);
            Finish("未能确认换边，当前仍在 "+team+" 队。可在部署界面重试。");
            return;
        }
        if(submitted)return;
        if(size>=maxPlayers/2){
            if(reserve==null){Finish("目标队已满，请等有空位后再试。");return;}
            reserve(Wanted);
            Notice="正在为你在 "+Wanted+" 队腾出位置…";
            return;
        }
        try{
            move(player,Wanted,squad,manual);
            submitted=true;
            Notice="正在核对 "+Wanted+" 队名单…";
        }catch(ConsoleRejection e){
            if(e.Code=="PlayerNotDead" && !manual){
                Finish("已部署，自动选边已暂停。可点「换边并重部署」。");
            }else if(e.Code=="SetSquadFailed"){
                submitted=true;
                Notice="未能分配小队，正在核对所属队伍…";
            }else Finish("换边未完成（"+e.Code+"），请在部署界面重试。");
        }catch(IOException){
            // A lost acknowledgement may already have moved a live player.
            submitted=true;
            Notice="未收到响应，正在核对名单…";
        }finally{if(reserve!=null)reserve(0);}
    }
}
