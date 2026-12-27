/* Local 4 KiB mailbox. One producer per direction, 4 Hz, never wait for
   the launcher. Only normalized features go outside the server process. */
#include "siege.h"
static float bp_siege_level(int);
static void bp_siege_reset(void);
typedef struct {
    volatile LONG config;
    DWORD time,round;
    int a,b,model;
    volatile LONG request,reply,selected,side,percent,used,changed;
    volatile LONG moves;
    LONG reserved[2];
    float in[64][8],out[64][4];
} BPBox;
_Static_assert(sizeof(BPBox)==3136,"mailbox layout");
typedef struct {char *body,*contact;int team,report;float x[8];} BPQuery;
static BPQuery bp_prev[64],bp_next[64];
static BPBox *bp_box;
static BPBalance bp_balance;
static DWORD bp_sent,bp_retry;
static LONG bp_seen,bp_seq;
static int bp_ready,bp_active,bp_queued;

static void bp_disconnect(void){
    if(bp_box)UnmapViewOfFile(bp_box);
    bp_box=NULL;
}
static void bp_advisor_tick(void){
    DWORD now=GetTickCount();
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
    if(!q)return;
    LONG version=q->config;
    MemoryBarrier();
    DWORD at=q->time,round=q->round;
    int a=q->a,b=q->b,model=q->model;
    MemoryBarrier();
    if((version&1) || version!=q->config)return;
    int fresh=version && now-at<15000;
    if(!fresh || !g_brain){
        bp_balance=(BPBalance){0};bp_seen=0;
    }else if(version!=bp_seen){
        if(round!=bp_balance.round){bp_sent=0;bp_siege_reset();}
        if(a==0 && b==0)bp_balance=(BPBalance){.round=round};
        else bp_score(&bp_balance,round,at,a,b);
        bp_seen=version;
    }
    BPBalance effective=bp_siege_balance(bp_balance,a,b,bp_siege_level(1),bp_siege_level(2));
    int n=bp_select(&effective,teams,H->botCount);
    if(n!=q->selected || (n && effective.side!=q->side))
        bot_log("policy: balance side=%d count=%d tickets=%.2f siege=%.2f",n?effective.side:0,n,
                bp_balance.level,bp_siege_level(effective.side));
    q->selected=n;q->side=n?effective.side:0;q->percent=(LONG)(effective.level*100+.5f);
    bp_active=fresh && round && model && g_brain;
    if(!bp_active){bp_sent=0;return;}
    bp_ready=bp_sent && now-bp_sent<500 && q->reply==bp_seq;
    MemoryBarrier();
    memset(bp_next,0,sizeof bp_next);
}
static int bp_choice(int i,BPQuery query,int rule){
    BPQuery *p=&bp_prev[i],*r=&bp_next[i];
    *r=query;
    bp_queued++;
    if(!bp_ready || p->body!=r->body || p->team!=r->team ||
       p->contact!=r->contact || p->report!=r->report)return rule;
    for(int k=0;k<8;k++)if(fabsf(p->x[k]-r->x[k])>.26f)return rule;
    float *scores=bp_box->out[i];
    int best=0;
    for(int k=0;k<4;k++){
        if(!isfinite(scores[k]) || fabsf(scores[k])>100)return rule;
        if(scores[k]>scores[best])best=k;
    }
    if(rule<0)return best;
    bp_box->used++;
    if(best==(int)rule || scores[best]-scores[rule]<.45f)return rule;
    bp_box->changed++;
    return best;
}
static BPMapOrder bp_suggest(int i,char *contact,int report,float age,float dist,float hp,
                              int nearby,int flag,BPMapOrder rule){
    if(!bp_active || (unsigned)i>=64 || !contact || !isfinite(dist+hp))return rule;
    BPTeam *s=&bp_team[i];
    int support=0;
    for(int j=0;j<H->botCount;j++)
        if(j!=i && bp_team[j].mobile && bp_team[j].team==s->team &&
           bp_metres(s->position,bp_team[j].position)<18)support++;
    return (BPMapOrder)bp_choice(i,(BPQuery){s->body,contact,s->team,report,
        {bp_unit(dist/75),bp_unit(hp/100),bp_unit(nearby/3.f),flag!=0,
         bp_unit(support/4.f),1-bp_unit(bp_since_hit(i)/360.f),
         ((i*37u+s->squad*13u)%101)*.01f,bp_unit(age)}},rule);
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
