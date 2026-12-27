#pragma once
#include <math.h>
#include "pursuit_weights.h"
enum { BPU_RADAR=1,BPU_STEP,BPU_GUN,BPU_SIGHT,BPU_DIM=15 };
static inline float bpu_probability(const float *x){
    float delta=0;
    for(int j=0;j<BPU_DIM;j++)delta+=x[j]*bpu_weights[j];
    return .10f+.80f/(1+expf(-5*delta));
}
static inline float bpu_weak(int kind,float hp,unsigned age){
    return kind==BPU_SIGHT && hp>0 && hp<100 && age<150?
        (1-hp*.01f)*(1-age/150.f):0;
}
/* Estimated timing, not authoritative game timers. Only the last visible
   health observation is available. Aids accelerate recovery, pressure delays it. */
static inline float bpu_project(float hp,float seconds,float aid,float pressure){
    if(!(hp>0 && hp<100))return 100;
    float wait=4.5f-3.9f*aid+2.4f*pressure;
    return fminf(100,hp+fmaxf(0,seconds-wait)*(10+14*aid));
}
static inline float bpu_value(float weakness,float hp,float enemy,float danger,
        float eta,float stall,float aid,float pressure,float allies,float ammo){
    float x[]={1,weakness,hp,enemy,danger,eta,stall,aid,pressure,allies,ammo};
    float v=0;
    for(int j=0;j<11;j++)v+=bpu_continue[j]*x[j];
    return v;
}
static inline float bpu_abort(float value){
    return .025f+.70f/(1+expf(6*(value+.37f)));
}
/* The raid has already been sampled. Charge only the part of an optional
   chase that would take us away from its flag. Stairs going towards the
   flag count as progress, another floor above a contact does not. */
static inline float bpu_leg(const float *a,const float *b){
    float x=a[0]-b[0],y=a[1]-b[1],z=a[2]-b[2];
    return sqrtf(x*x+y*y+z*z);
}
static inline float bpu_detour(float drive,int kind,const float *p,const float *q,const float *flag){
    if(!(drive>0) || !isfinite(drive))return 0;
    float dist=bpu_leg(p,q);
    float close=kind==BPU_SIGHT || kind==BPU_GUN?16.f:10.f;
    if(!(dist>0))return 0;
    float progress=(bpu_leg(p,flag)-bpu_leg(q,flag))/dist;
    if(!isfinite(progress))return 0;
    float away=fminf(1,fmaxf(0,(.88f-progress)/.78f));
    float remote=fminf(1,fmaxf(0,(dist-close)/8.f));
    float floorGap=fminf(1,fmaxf(0,(fabsf(p[1]-q[1])-2.5f)/2.f));
    return fminf(1,drive)*away*fmaxf(remote,floorGap);
}
/* Keep exploration and the actual logged propensity in the range used
   by train_pursuit.py. Reuse the normal start/check draws. */
static inline float bpu_start_chance(float base,float detour){
    return base-.94f*detour*fmaxf(0,base-.10f);
}
static inline float bpu_cancel_chance(float base,float detour){
    return base+.88f*detour*(1-base);
}
static inline float bpu_reward(int lost,int contact,int fired,float damage,float progress){
    return -.95f*lost+.46f*contact+.22f*fired-.65f*fmaxf(0,fminf(1,damage))+
        .36f*fmaxf(-1,fminf(1,progress/15.f));
}
