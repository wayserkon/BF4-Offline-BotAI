using System;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

// A temporary profile for the tactical server only. The original instance is untouched.
internal static class MedicProfile {
    const string FileName="dinput8_bf4hook.ini";
    const string Suffix=".before-medic";
    static readonly Encoding Bytes=Encoding.GetEncoding(28591);
    static string Set(string text,string key,int value){
        var pattern=new Regex("(?m)^"+key+"=[0-9]+(?=\\r?$)");
        if(pattern.Matches(text).Count!=1)throw new IOException("原包救援配置缺失或重复  "+key);
        return pattern.Replace(text,key+"="+value);
    }
    internal static byte[] Apply(byte[] original,int limit,bool rescue){
        if(limit<1 || limit>16)throw new ArgumentOutOfRangeException("limit");
        var text=Bytes.GetString(original);
        foreach(string key in new[]{"EnableControl","EnableAim","EnableFire","CaptureObjectives","BotAcceptRevive"})
            text=Set(text,key,1);
        text=Set(text,"ControlBotLimit",limit);
        text=Set(text,"BotMedicRevive",rescue?1:0);
        text=Set(text,"BotReviveWindowMs",6000);
        text=Set(text,"BotFrontlineSpawn",0);
        text=Set(text,"BotSquadSpawn",0);
        return Bytes.GetBytes(text);
    }
    static void CheckFolder(string folder){
        var info=new DirectoryInfo(folder);
        if(info.Parent==null || !string.Equals(info.Parent.Name,"OfflineAI",StringComparison.OrdinalIgnoreCase)
           || (info.Attributes&FileAttributes.ReparsePoint)!=0 || (info.Parent.Attributes&FileAttributes.ReparsePoint)!=0)
            throw new IOException("原包救援需要独立的 OfflineAI 服务端目录。");
    }
    internal static void Start(string folder,int limit,bool rescue){
        CheckFolder(folder);
        var path=Path.Combine(folder,FileName);
        string backup=path+Suffix;
        if(File.Exists(backup))
            throw new IOException("请先检查战术服的原包救援配置备份。");
        var old=File.ReadAllBytes(path);
        var next=Apply(old,limit,rescue);
        string stage=path+"."+Guid.NewGuid().ToString("N")+".tmp";
        try{
            File.WriteAllBytes(stage,next);
            if(!old.SequenceEqual(File.ReadAllBytes(path)))throw new IOException("战术服配置已变化。");
            File.Replace(stage,path,backup);
        }finally{if(File.Exists(stage))File.Delete(stage);}
    }
    // Recover after interruption only when the entire current file matches a known profile.
    internal static void Restore(string folder){
        string path=Path.Combine(folder,FileName),backup=path+Suffix;
        if(!File.Exists(backup))return;
        CheckFolder(folder);
        var old=File.ReadAllBytes(backup);
        var current=File.ReadAllBytes(path);
        for(int n=1;n<=16;n++){
            if(!current.SequenceEqual(Apply(old,n,true)) && !current.SequenceEqual(Apply(old,n,false)))continue;
            File.Replace(backup,path,null);
            return;
        }
        throw new IOException("战术服配置已被修改，保留当前文件和 .before-medic 备份，请手动核对。");
    }
}
