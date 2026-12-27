#pragma once
#include "field.h"
#include "command_weights.h"
/* An occupied game seat takes precedence. The fallback is an off-field
   planner, never a soldier, and cannot grant or spend game assets. */
typedef struct {
    char *objective;
    int ready,native,main,other,rescue;
    unsigned since,announced;
    int pending;
} BPCommand;
static BPCommand bp_command[3];
typedef struct {
    unsigned holder,until;
    char *objective;
    int slot,defend;
} BPDirective;
static BPDirective bp_directive[3];
static unsigned bp_seats,bp_holder[3];
static inline unsigned bp_call_sign(const char *name){
    if(!name || !*name)return 0;
    unsigned h=2166136261u;
    for(;*name;name++)h=(h^(unsigned char)*name)*16777619u;
    return h;
}
static inline int bp_occupied(int team){
    return team>=1 && team<=2 && (bp_seats&(1u<<(team-1)))!=0;
}
static inline void bp_roster(unsigned bits,unsigned age,unsigned a,unsigned b){
    bp_seats=bits>=4 && bits<=7 && age<15000?bits:0;
    for(int t=1;t<=2;t++){
        unsigned token=bp_occupied(t)?(t==1?a:b):0;
        if(bp_holder[t]!=token || !token)bp_directive[t]=(BPDirective){0};
        bp_holder[t]=token;
    }
}
static inline int bp_directed(int t,int k,const char *flag,int defend,unsigned frame){
    BPDirective *d=bp_directive+t;
    return d->holder && d->holder==bp_holder[t] && d->slot==k && d->defend==defend &&
        d->until>frame && d->until-frame<=1800 && d->objective==flag;
}
static char *bp_captain[3][33];
static inline float bp_progress(float foot,float seen,float vehicles,float armor,
                                int gap,int taking,int contested){
    float x[]={1,fminf(foot,8)/8,fminf(seen,4)/4,fminf(vehicles,2)/2,
               fminf(armor,2)/2,fmaxf(-4,fminf(4,gap))/4,!!taking,!!contested};
    float y=0;
    for(int i=0;i<8;i++)y+=x[i]*bp_command_w[i];
    return bf_unit(y);
}
/* Sample only within a narrow band around the best legal option.
   A fixed draw for each window avoids frame-rate dependent rerolls. */
static inline int bp_pick_front(const float *scores,int exclude,unsigned seed,float temp){
    int best=-1;float top=-INFINITY;
    for(int k=0;k<32;k++)if(k!=exclude && isfinite(scores[k]) && scores[k]>top){
        best=k;top=scores[k];
    }
    if(best<0 || !(temp>0))return best;
    float total=0,w[32]={0};
    for(int k=0;k<32;k++)if(k!=exclude && isfinite(scores[k]) && top-scores[k]<2.25f*temp){
        w[k]=expf((scores[k]-top)/temp);total+=w[k];
    }
    float v=(bf_mix(seed)>>8)*(1.f/16777216.f)*total;
    for(int k=0;k<32;k++)if((v-=w[k])<0)return k;
    return best;
}
static inline float bp_authority(int count,float hp,float busy,int led){
    return (led?1.f:.72f)*(.45f+.55f*bf_unit(hp/100))*
           (.6f+.4f*bf_unit(count/4.f))*(1-.62f*bf_unit(busy));
}
