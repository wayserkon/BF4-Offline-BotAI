#pragma once
#include "field.h"
#include "command_weights.h"
/* A commander persists across deaths. Its direction is a score bonus,
   never a forced waypoint or a replacement for a player's command. */
typedef struct {
    char *owner,*objective;
    int slot,main,other,rescue;
    unsigned since,announced;
    int pending;
} BPCommand;
static BPCommand bp_command[3];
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
