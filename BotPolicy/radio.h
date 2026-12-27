#pragma once
#include <string.h>
#include <stdio.h>
#include <ctype.h>
enum {BR_LOCAL,BR_SIDE,BR_DIRECT};
enum {BR_SUPPORT=30,BR_LIST,BR_DEFEND};
typedef struct {int action,scope,flag,target;} BRCall;
static inline int br_scope(int direct,int asked,int captain,int driver){
    return direct?BR_DIRECT:(asked && (captain || driver))?BR_SIDE:BR_LOCAL;
}
static inline int br_reaches(int side,int squad,int toSide,int toSquad,int scope,int target,int i){
    if(side<1 || side>2 || side!=toSide)return 0;
    return scope==BR_DIRECT?target==i:scope==BR_SIDE || (squad>=1 && squad<=32 && squad==toSquad);
}
static inline const char *br_spaces(const char *p){while(*p==' ')p++;return p;}
static inline int br_word(const char *p,const char *word){
    size_t n=strlen(word);
    return !_strnicmp(p,word,n) && (!p[n] || p[n]==' ');
}
static inline int br_parse(const char *p,BRCall *c){
    static const struct {const char *word;int code;} words[]={
        {"进攻",ORD_GO_GO_GO},{"一起进攻",ORD_GO_GO_GO},{"go",ORD_GO_GO_GO},
        {"防守",BR_DEFEND},{"defend",BR_DEFEND},
        {"支援",BR_SUPPORT},{"请求支援",BR_SUPPORT},{"sos",BR_SUPPORT},
        {"上车",ORD_GET_IN},{"in",ORD_GET_IN},{"下车",ORD_GET_OUT},{"out",ORD_GET_OUT},
        {"搭车",ORD_NEED_RIDE},{"顺风车",ORD_NEED_RIDE},{"ride",ORD_NEED_RIDE},
        {"维修",ORD_NEED_REPAIR},{"repair",ORD_NEED_REPAIR},
        {"弹药",ORD_NEED_AMMO},{"需要弹药",ORD_NEED_AMMO},{"ammo",ORD_NEED_AMMO},
        {"医疗",ORD_NEED_MEDIC},{"med",ORD_NEED_MEDIC},{"收到",ORD_AFFIRMATIVE},
        {"ok",ORD_AFFIRMATIVE},{"取消",ORD_NEGATIVE},{"cancel",ORD_NEGATIVE},
        {"小队",BR_LIST},{"sq",BR_LIST}};
    p=br_spaces(p);
    if(br_word(p,"全队") || br_word(p,"team")){
        if(c->scope==BR_DIRECT)return 0;
        p=br_spaces(p+(p[0]=='t'||p[0]=='T'?4:strlen("全队")));c->scope=BR_SIDE;
    }
    c->flag=-1;
    for(unsigned j=0;j<sizeof words/sizeof words[0];j++){
        if(!br_word(p,words[j].word))continue;
        p=br_spaces(p+strlen(words[j].word));
        int code=words[j].code;
        if(*p && (code==ORD_GO_GO_GO || code==BR_DEFEND)){
            int k=toupper((unsigned char)*p++)-'A';
            if(k<0 || k>25)return 0;
            c->flag=k;p=br_spaces(p);
        }
        if(*p)return 0;
        c->action=code;return 1;
    }
    return 0;
}
static inline int br_priority(int player,int captain,int direct,int support){
    return 1+3*captain+player+direct+support;
}
static inline int br_keep(int priority,unsigned until,int next,unsigned now){
    return now<until && until-now<=900 && priority>next;
}
