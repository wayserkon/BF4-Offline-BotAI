#ifndef BP_CADENCE_H
#define BP_CADENCE_H
#include "burst.h"
#include "cadence_weights.h"
enum {BPC_UNKNOWN, BPC_HIP, BPC_RAISING, BPC_ADS};
typedef struct {
    int sight;
    /* Positive multipliers, 1 is neutral. Zero means unavailable. */
    float spread,kick,perk;
} BPWeaponEffects;
typedef struct {
    float area,speed,period,track,miss;
    int mag,precise;
    BPWeaponEffects effects;
} BPCInput;
static inline float bpc_clock(const BPGun *g,float actual){
    return actual>=50 && actual<=130 ? actual:fminf(130,56+.13f*g->hold);
}
static inline void bpc_features(const BPView *v,const BPCInput *a,float *x){
    const BPGun *g=v->gun;
    const BPWeaponEffects *e=&a->effects;
    int mods=e->spread>0 && e->kick>0 && isfinite(e->spread+e->kick);
    int bonus=e->perk>0 && isfinite(e->perk);
    x[0]=bp_unit(g->active/160.f);x[1]=bp_unit(g->hold/360.f);x[2]=bp_unit(g->rest/480.f);
    x[3]=bp_unit(v->distance/125);x[4]=bp_unit(a->area);x[5]=bp_unit(a->speed/6.4f);
    x[6]=e->sight==BPC_HIP;x[7]=e->sight==BPC_RAISING;x[8]=e->sight==BPC_ADS;
    x[9]=mods?fmaxf(-1,fminf(1,2*(e->spread-1))):0;
    x[10]=mods?fmaxf(-1,fminf(1,2*(e->kick-1))):0;
    x[11]=bonus?fmaxf(-1,fminf(1,3*(e->perk-1))):0;
    x[12]=mods;x[13]=bonus;x[14]=(bpc_clock(g,a->period)-90)/50;
    x[15]=bp_unit(a->track);x[16]=bp_unit(a->miss);
    x[17]=a->precise!=0;x[18]=a->mag<0?1:bp_unit(a->mag*.1f);
    x[19]=!!v->recent_attacker;
}
static inline void bpc_scores(const float *x,float *scores){
    for(int k=0;k<3;k++)scores[k]=bpc_d[k];
    for(int j=0;j<24;j++){
        float z=bpc_b[j];
        for(int k=0;k<20;k++)z+=x[k]*bpc_a[k*24+j];
        float h=tanhf(z);
        for(int k=0;k<3;k++)scores[k]+=h*bpc_c[3*j+k];
    }
}
static inline int bpc_choice(float *score,float roll){
    float top=fmaxf(score[0],fmaxf(score[1],score[2]));
    float p[3],sum=0;
    for(int k=0;k<3;k++)sum+=(p[k]=expf((score[k]-top)*12));
    float draw=roll*sum;
    return draw<p[0]?0:draw<p[0]+p[1]?1:2;
}
static inline void bpc_apply(BPState *s,const BPGun *g,int action,float actual){
    float period=bpc_clock(g,actual);
    float press=(action==0?.6f:action==1?2.6f:7.55f)*period;
    float release=action==0?.52f*g->rest+.48f*period:action==1?.78f*g->rest:g->rest;
    s->on=(unsigned)fminf(780,fmaxf(36,press+.5f));
    s->rest=(unsigned)fminf(450,fmaxf(85,release+.5f));
}
#endif
