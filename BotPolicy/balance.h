#ifndef BP_BALANCE_H
#define BP_BALANCE_H
#include <stdint.h>
#include <math.h>

/* The launcher publishes one pair of tickets per serverInfo response.
   Never advance the streak by polling the same observation again. */
typedef struct {
    uint32_t round, start, last, streak;
    int side;
    float level;
} BPBalance;
static inline void bp_score(BPBalance *b,uint32_t round,uint32_t now,int a,int c){
    if(!round || a<=0 || c<=0 || a>100000 || c>100000){*b=(BPBalance){0};return;}
    if(b->round!=round || now-b->last>15000)
        *b=(BPBalance){.round=round,.start=now,.last=now};
    unsigned dt=now-b->last;
    b->last=now;
    int team=a<c?1:2, gap=a<c?c-a:a-c;
    float ratio=gap/fmaxf(400.f,fmaxf(a,c));
    if(!gap || team!=b->side || now-b->start<60000){
        b->side=0;b->level=0;b->streak=now;
    }
    if(now-b->start<60000)return;
    if(!b->side && ratio>=.15f){b->side=team;b->streak=now;}
    if(!b->side)return;
    if(!b->level && ratio<.15f){b->side=0;return;}
    if(now-b->streak<30000)return;
    float target=fminf(1.f,fmaxf(0,(ratio-.09f)/.21f));
    float step=dt/30000.f;
    b->level+=fminf(step,fmaxf(-step,target-b->level));
    if(b->level<=0){b->level=0;b->side=0;}
}
static float bp_boost[64];
static inline float bp_bonus(unsigned id){return id && id<=64?bp_boost[id-1]:0;}
/* -2 novice, -1 developing, 0 regular, 1 skilled, 2 expert. Assign per team,
   independent of the reaction-time draw and the temporary boost ranking. */
static signed char bp_tiers[64];
static inline int bp_tier(unsigned id){return id && id<=64?bp_tiers[id-1]:0;}
static inline void bp_assign(const int *teams,int n,unsigned seed,int hist[2][5]){
    for(int i=0;i<64;i++)bp_tiers[i]=0;
    for(int team=1;team<=2;team++){
        unsigned order[64],key[64];int count=0;
        for(int i=0;i<n && i<64;i++)if(teams[i]==team){
            unsigned x=(i+1u)*0x85ebca6bu+seed*0x27d4eb2du;
            x=(x^(x>>16))*0x846ca68bu;x^=x>>16;
            int j=count++;
            while(j && key[j-1]>x){order[j]=order[j-1];key[j]=key[j-1];--j;}
            key[j]=x;order[j]=i;
        }
        int edge=(count+5)/10,outer=(3*count+5)/10;
        for(int j=0;j<count;j++){
            int t=j<edge?-2:j<outer?-1:j>=count-edge?2:j>=count-outer?1:0;
            bp_tiers[order[j]]=(signed char)t;
            hist[team-1][t+2]++;
        }
    }
}
static inline int bp_select_pressure(const BPBalance *b,const int *teams,int n,float pressure){
    unsigned rank[64];int slots[64],count=0;
    for(int i=0;i<64;i++){
        bp_boost[i]=0;
        if(i>=n || teams[i]!=b->side || !b->side || !b->level)continue;
        unsigned key=(i+1u)*2654435761u ^ b->round*2246822519u;
        key=(key^(key>>16))*0x7feb352du;
        int j=count++;
        for(;j && rank[j-1]>key;j--){rank[j]=rank[j-1];slots[j]=slots[j-1];}
        rank[j]=key;slots[j]=i;
    }
    int chosen=count>=2?(count+2)/4:0;
    /* A sustained lock spreads the ordinary boost to a few additional
       soldiers. It does not change their reaction time or stack bonuses. */
    if(pressure>.5f && count>=8)
        chosen+=(int)(count*.125f*fminf(1,2*pressure-1)+.5f);
    for(int j=0;j<chosen;j++)bp_boost[slots[j]]=b->level;
    return chosen;
}
static inline int bp_select(const BPBalance *b,const int *teams,int n){
    return bp_select_pressure(b,teams,n,0);
}
#endif
