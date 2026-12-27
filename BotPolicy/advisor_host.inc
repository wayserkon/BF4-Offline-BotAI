/* Local 4 KiB mailbox. One producer per direction, 4 Hz, never wait for
   the launcher. Only normalized features go outside the server process. */
#include "siege.h"
#include "command.h"
#include <stddef.h>
static float bp_siege_level(int);
static void bp_siege_reset(void);
static void bp_advice_reset(void);
typedef struct {
    volatile LONG config;
    DWORD time,round;
    int a,b,model;
    volatile LONG request,reply,selected,side,percent,used,changed;
    volatile LONG moves;
    LONG friendlyFire;
    volatile LONG seat;
    float in[64][8],out[64][4];
    volatile DWORD commanders,rosterAt,holder[2];
} BPBox;
_Static_assert(offsetof(BPBox,commanders)==3136 && offsetof(BPBox,rosterAt)==3140 &&
               offsetof(BPBox,holder)==3144 && sizeof(BPBox)==3152,"mailbox layout");
_Static_assert(offsetof(BPBox,friendlyFire)==56 && offsetof(BPBox,seat)==60 && offsetof(BPBox,in)==64,"launcher offsets");
typedef struct {char *body,*contact;int team,report;float x[8];} BPQuery;
static BPQuery bp_prev[64],bp_next[64];
static BPBox *bp_box;
/* Timestamp and side share one atomic word. A stopped launcher cannot
   leave a permanent vacancy or change the configured bot count. */
static int bp_reserved_team(void){
    DWORD token=bp_box?(DWORD)bp_box->seat:0;
    int side=token&3;
    return (side==1 || side==2) && GetTickCount()-(token&~3u)<5000 ? side:0;
}
static BPBalance bp_balance;
static DWORD bp_sent,bp_retry;
static LONG bp_seen,bp_seq;
static int bp_ready,bp_active,bp_queued;
static int bp_ff_mode;
static int bp_ff_off(void){return bp_ff_mode==2;}
static void bp_ff_observe(int value){
    if(value!=1 && value!=2)value=0;
    if(value!=bp_ff_mode)bot_log("policy: friendlyFire=%s",value==2?"off":value==1?"on":"unknown");
    bp_ff_mode=value;
}

static void bp_disconnect(void){
    bp_advice_reset();bp_ff_mode=0;
    bp_roster(0,0,0,0);
    if(bp_box)UnmapViewOfFile(bp_box);
    bp_box=NULL;
}
static void bp_advisor_tick(void){
    DWORD now=GetTickCount();
    static DWORD lastRoster;
    if(bp_seats && now-lastRoster>=15000)bp_roster(0,0,0,0);
    static int prevTeams[64];static DWORD seed;
    int teams[64]={0};
    for(int i=0;i<H->botCount && i<64;i++)teams[i]=player_team(H->bots[i]);
    if(!seed)seed=now|1;
    if(memcmp(teams,prevTeams,sizeof teams)){
        int hist[2][5]={{0}};
        bp_assign(teams,H->botCount,seed,hist);
        memcpy(prevTeams,teams,sizeof teams);
        for(int k=0;k<2;k++)bot_log("policy: ranks team=%d tiers=%d,%d,%d,%d,%d",
            k+1,hist[k][0],hist[k][1],hist[k][2],hist[k][3],hist[k][4]);
    }
    int previous=bp_active;
    bp_queued=bp_ready=bp_active=0;
    if(!bp_box && (!bp_retry || now-bp_retry>=3000)){
        bp_retry=now;
        char name[80];
        snprintf(name,sizeof name,"Local\\BF4Coach1_%lu",(unsigned long)GetCurrentProcessId());
        HANDLE h=OpenFileMappingA(FILE_MAP_ALL_ACCESS,FALSE,name);
        if(h){
            bp_box=MapViewOfFile(h,FILE_MAP_ALL_ACCESS,0,0,4096);
            CloseHandle(h);
            if(bp_box){
                bp_seq=bp_box->request;
                bot_log("policy: adviser connected");
            }
        }
    }
    BPBox *q=bp_box;
    if(!q){bp_roster(0,0,0,0);bp_ff_observe(0);if(previous)bp_advice_reset();return;}
    LONG version=q->config;
    MemoryBarrier();
    DWORD at=q->time,round=q->round;
    int a=q->a,b=q->b,model=q->model,fire=q->friendlyFire;
    DWORD roles=q->commanders,rosterAt=q->rosterAt,first=q->holder[0],second=q->holder[1];
    MemoryBarrier();
    if((version&1) || version!=q->config){bp_ff_observe(0);if(previous)bp_advice_reset();return;}
    int fresh=version && now-at<15000;
    /* Old launchers leave this extension zeroed. A transient writer in
       the seqlock must not make an occupied seat appear vacant. */
    unsigned before=bp_seats;
    DWORD age=now-rosterAt;
    /* A writer may have sampled its clock a millisecond after this tick began. */
    if(age>0xffffff00u)age=0;
    bp_roster(fresh && round && g_brain?roles:0,age,first,second);
    if(bp_seats)lastRoster=now-age;
    if(before!=bp_seats)bot_log("command: roster=%u team1=%d team2=%d",bp_seats,bp_occupied(1),bp_occupied(2));
    bp_ff_observe(fresh && round && g_brain?fire:0);
    if(!fresh || !g_brain){
        bp_balance=(BPBalance){0};bp_seen=0;
    }else if(version!=bp_seen){
        if(round!=bp_balance.round){bp_sent=0;bp_siege_reset();bp_advice_reset();}
        if(a==0 && b==0)bp_balance=(BPBalance){.round=round};
        else bp_score(&bp_balance,round,at,a,b);
        bp_seen=version;
    }
    BPBalance effective=bp_siege_balance(bp_balance,a,b,bp_siege_level(1),bp_siege_level(2));
    int n=bp_select_pressure(&effective,teams,H->botCount,bp_siege_level(effective.side));
    if(n!=q->selected || (n && effective.side!=q->side))
        bot_log("policy: balance side=%d count=%d tickets=%.2f siege=%.2f",n?effective.side:0,n,
                bp_balance.level,bp_siege_level(effective.side));
    q->selected=n;q->side=n?effective.side:0;q->percent=(LONG)(effective.level*100+.5f);
    bp_active=fresh && round && model && g_brain;
    if(!bp_active){bp_sent=0;if(previous)bp_advice_reset();return;}
    bp_ready=bp_sent && now-bp_sent<500 && q->reply==bp_seq;
    MemoryBarrier();
    memset(bp_next,0,sizeof bp_next);
}
#include "advice_policy.h"
static BPAdvice bp_advice[64];
static void bp_advice_reset(void){
    memset(bp_advice,0,sizeof bp_advice);
}
static int bp_choice(int i,BPQuery query,int rule,unsigned mask,char *target,int side){
    if((unsigned)i>=64 || !bp_active || !bp_box)return rule;
    BPAdvice *s=bp_advice+i;
    BPAdviceInput now={.body=query.body,.contact=query.contact,.target=target,
        .team=query.team,.squad=bp_team[i].squad,.kind=query.report,.flag=g_secFlag[i],
        .frame=H->frame,.allowed=mask,.side=side};
    memcpy(now.x,query.x,sizeof now.x);
    BPQuery *p=&bp_prev[i];
    bp_next[i]=query;bp_queued++;
    int ready=bp_ready && bp_box->reply==bp_seq && GetTickCount()-bp_sent<500 &&
        p->body==query.body && p->team==query.team &&
        p->contact==query.contact && p->report==query.report;
    int prior=s->active;
    unsigned seed=bf_mix((i+1u)*31337u+query.report*8729u+H->frame*977u+(unsigned)bp_seq);
    const float *raw=ready?bp_box->out[i]:NULL;
    BPAdviceDecision d=bp_advice_decide(s,&now,raw,rule,seed);
    if(bpg_trial && d.reason==BP_AD_DRAW){
        bot_log("advice: draw b=%d frame=%u kind=%d mask=%u raw=%.3f,%.3f,%.3f,%.3f confidence=%.3f rule=%d prior=%.3f p=%.3f,%.3f,%.3f,%.3f roll=%.4f pick=%d",
                i,H->frame,query.report,mask,raw[0],raw[1],raw[2],raw[3],d.confidence,
                rule,d.prior,d.p[0],d.p[1],d.p[2],d.p[3],d.roll,d.action);
    }else if(bpg_trial && (prior || d.reason>=BP_AD_INVALID)){
        static const char *why[]={"draw","hold","stale","context","invalid","weak","restricted"};
        bot_log("advice: review b=%d frame=%u kind=%d reason=%s mask=%u pick=%d",
                i,H->frame,query.report,why[d.reason],mask,d.action);
    }
    if(rule>=0 && s->active){
        bp_box->used++;
        if(d.action!=rule)bp_box->changed++;
    }
    return d.action;
}
static BPMapOrder bp_suggest(int i,char *contact,int report,float age,float dist,float hp,
                              int nearby,int flag,BPMapOrder rule){
    if(!bp_active || (unsigned)i>=64 || !contact || !isfinite(dist+hp+age) ||
       hp<46 || age<0 || age>1 || (unsigned)rule>=4)return rule;
    BPTeam *s=&bp_team[i];
    int support=0;char *target=report?NULL:contact;
    for(int j=0;j<H->botCount;j++){
        BPTeam *m=bp_team+j;
        if(j==i || !m->mobile || m->team!=s->team)continue;
        if(bp_metres(s->position,m->position)<18)support++;
        /* A single reporting teammate can switch targets between ticks.
           Compare the identity only. Never read live enemy coordinates. */
        if(report && m->body==contact && m->squad==s->squad && m->reported &&
           H->frame-m->reported<=160)target=m->reported_enemy;
    }
    if(!target)return rule;
    unsigned allowed=15u;
    if(dist<9)allowed&=~(1u<<BP_FLANK);
    if(s->medic || H->frame<bp_react[i].nextListen)allowed&=~(1u<<BP_WATCH);
#ifdef BF_FIELD
    /* Apply the existing style restrictions before normalisation, so
       the logged probability is for the order we actually return. */
    int style=bf_style(i,s->team);
    if(!report && !flag && style==BF_HOLD && dist>19){
        allowed&=~(1u<<BP_PUSH);
        if(rule==BP_PUSH)rule=BP_WATCH;
    }
    if(style==BF_FLANK && (report?(nearby>=2 && dist>10):(!flag && dist>11 && nearby))){
        allowed&=~(1u<<BP_PUSH);
        if(rule==BP_PUSH)rule=BP_FLANK;
    }
#endif
    if(!(allowed&(1u<<rule)))rule=BP_STAY;
    return (BPMapOrder)bp_choice(i,(BPQuery){s->body,contact,s->team,report,
        {bp_unit(dist/75),bp_unit(hp/100),bp_unit(nearby/3.f),flag!=0,
         bp_unit(support/4.f),1-bp_unit(bp_since_hit(i)/360.f),
         ((i*37u+s->squad*13u)%101)*.01f,bp_unit(age)}},rule,allowed,target,0);
}
static void bp_submit(void){
    if(!bp_active || !bp_queued){bp_sent=0;return;}
    BPBox *q=bp_box;
    bp_seq=(bp_seq&0x7ffffffc)+4u;
    if(bp_seq<=0)bp_seq=4;
    InterlockedExchange(&q->request,bp_seq-1);
    for(int i=0;i<64;i++)memcpy(q->in[i],bp_next[i].x,sizeof q->in[i]);
    memcpy(bp_prev,bp_next,sizeof bp_prev);
    bp_sent=GetTickCount();
    InterlockedExchange(&q->request,bp_seq);
}
