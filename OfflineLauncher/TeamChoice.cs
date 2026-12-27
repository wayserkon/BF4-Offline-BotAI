using System;
using System.IO;
using System.Text.RegularExpressions;

// Match the launcher's nickname, never the first player or a bot's faction suffix.
internal sealed class TeamChoice {
    public int Wanted {get;private set;}
    public int Current {get;private set;}
    public bool Pending {get;private set;}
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
        int known=player==name?Current:0;
        player=name;Wanted=side;
        Reset();
        Current=known;manual=immediate && known!=0 && side!=known;
    }
    public void Reset(){
        Current=0;manual=submitted=false;Pending=Wanted>0;
        deadline=DateTime.MinValue;Notice=null;
    }
    public string TakeNotice(){string n=Notice;Notice=null;return n;}
    void Finish(string message){
        Pending=manual=submitted=false;Notice=message;
    }

    // BF4 returns a column dictionary, then a count and fixed-width rows.
    internal static bool Read(string[] r,string name,int target,out int current,out int size,out int squad){
        current=size=squad=0;
        int width,n;
        if(r==null || r.Length<4 || r[0]!="OK" || !int.TryParse(r[1],out width) ||
           width<2 || width>64 || r.Length<width+3 || !int.TryParse(r[width+2],out n) ||
           n<0 || n>128 || r.Length!=3+(n+1)*width)return false;
        int nick=Array.IndexOf(r,"name",2,width)-2,side=Array.IndexOf(r,"teamId",2,width)-2,
            type=Array.IndexOf(r,"type",2,width)-2;
        if(nick<0 || side<0)return false;
        int sq=Array.IndexOf(r,"squadId",2,width)-2;
        int[] slots=new int[33];
        bool seen=false;
        for(int i=3+width;i<r.Length;i+=width){
            int t;
            if(!int.TryParse(r[i+side],out t) || t<0 || t>2)return false;
            if(type>=0 && r[i+type]!="0")continue;
            if(t==target){
                size++;
                int id;
                if(sq>=0 && int.TryParse(r[i+sq],out id) && id>0 && id<slots.Length)slots[id]++;
            }
            if(!String.Equals(name,r[i+nick],StringComparison.Ordinal))continue;
            if(seen)return false;
            current=t;seen=true;
        }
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
        if(!Read(roster,player,Wanted,out team,out size,out squad)){
            if(reserve!=null)reserve(0);
            Current=0;
            if(Pending)Finish("名单格式异常或有同名玩家，未继续换边。");
            return;
        }
        if(team==0){
            if(Current!=0)Reset();
            if(reserve!=null)reserve(0);
            return;
        }
        Current=team;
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
