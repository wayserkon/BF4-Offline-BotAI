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
static inline float bpu_reward(int lost,int contact,int fired,float damage,float progress){
    return -.95f*lost+.46f*contact+.22f*fired-.65f*fmaxf(0,fminf(1,damage))+
        .36f*fmaxf(-1,fminf(1,progress/15.f));
}
