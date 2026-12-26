#ifndef BP_TRACKING_H
#define BP_TRACKING_H
#include <math.h>
#include <string.h>
#include "tracking_weights.h"
typedef struct {float speed[3][4];float y;unsigned count;} BPTMotion;
static inline float bpt_lead(const float *speed,float dt,float horizon,int vertical){
    float value=0;
    for(int j=0;j<12;j++){
        float z=0;
        for(int k=0;k<4;k++)z+=speed[k]*.125f*bpt_w[12*k+j];
        float ctx=dt*20*bpt_w[48+j]+horizon/.3f*bpt_w[60+j]+vertical*bpt_w[72+j];
        value+=(tanhf(z+ctx)+tanhf(z-ctx))*.5f*bpt_w[84+j];
    }
    return fminf(1,fmaxf(-1,value))*8*horizon;
}
static inline void bpt_update(BPTMotion *m,float dt,float vx,float y,float vz,float range,float *lead){
    float v[3]={vx,(y-m->y)/dt,vz};
    m->y=y;
    if(dt>.075f || !isfinite(v[0]+v[1]+v[2]+range) || hypotf(vx,vz)>11 || fabsf(v[1])>12){
        m->count=0;
        memset(lead,0,3*sizeof(float));return;
    }
    float horizon=fminf(.29f,range/600.f+.045f);
    for(int j=0;j<3;j++){
        float *history=m->speed[j];
        for(int k=3;k>0;k--)history[k]=m->count?history[k-1]:v[j];
        history[0]=v[j];
        lead[j]=bpt_lead(history,dt,horizon,j==1);
    }
    if(m->count<4)m->count++;
}
#endif
