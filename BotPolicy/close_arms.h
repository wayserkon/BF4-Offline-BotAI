#pragma once
#include "field.h"
#include "close_weights.h"

enum { BC_STAY, BC_LOAD, BC_SWAP, BC_KNIFE };
typedef struct {
    float distance,hp;
    int hit,side,longGun,behind,mag,reserve,other,canKnife,canSwap;
} BCEncounter;
static inline int bc_reach(float d,float dy,float facing,int seen,int blocked){
    return seen && !blocked && d>=.16f && d<=1.85f && fabsf(dy)<.78f && facing>.88f;
}
static inline int bc_choose(BCEncounter v,unsigned seed,float *prob){
    *prob=0;
    if(!isfinite(v.distance+v.hp) || v.distance<0 || v.hp<=0 ||
       v.mag<0 || v.reserve<0 || v.other<0)return -1;
    int swap=v.canSwap && v.other>0 &&
        (v.mag<=3 || (v.longGun && v.distance<=13) || (v.side && v.distance>18)) &&
        (v.side || v.distance<=26 || (!v.mag && !v.reserve));
    int allow[]={v.mag>0,!v.mag && v.reserve>0,swap,v.canKnife};
    float d=bf_unit(1-v.distance/32),m=bf_unit(v.mag/5.f),a=bf_unit(v.other/5.f),
        s=!!v.side,h=bf_unit(v.hp*.01f),t=!!v.hit,b=!!v.longGun;
    float x[]={1,d,t,s,b,h,!!v.behind,m,a,!v.mag,d*s,t*h,m*d,a*d,b*s,d*b,s*m,s*a,t*d};
    float logit[4]={0},top=-INFINITY,total=0;
    int last=-1;
    for(int j=0;j<4;j++)if(allow[j]){
        for(int k=0;k<19;k++)logit[j]+=x[k]*bc_weights[j][k];
        if(!isfinite(logit[j]))return -1;
        top=fmaxf(top,logit[j]);last=j;
    }
    if(last<0)return -1;
    for(int j=0;j<4;j++)if(allow[j])total+=(logit[j]=expf(6*(logit[j]-top)));
    float roll=(bf_mix(seed)>>8)*(1.f/16777216.f)*total;
    for(int j=0;j<4;j++)if(allow[j] && ((roll-=logit[j])<0 || j==last)){
        *prob=logit[j]/total;return j;
    }
    return -1;
}
