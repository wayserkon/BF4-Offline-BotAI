#ifndef BP_EXPOSURE_H
#define BP_EXPOSURE_H
#include "burst.h"
#include "exposure_weights.h"
enum {BPE_HOLD,BPE_SLIDE,BPE_RUN,BPE_WEAVE};
enum {BPE_AIM,BPE_SWING,BPE_LOW,BPE_LEAP};
typedef struct {
    float hp,pressure,start,end,mid,range,length,target,gap,wait,motion,progress;
} BPEView;
static inline void bpe_values(BPEView v,float *out){
    float x[]={v.hp*.01f,v.pressure,v.start,v.end,v.mid,v.range/85,v.length*.1f,
               v.target,v.gap,v.wait,v.motion,v.progress};
    for(int j=0;j<12;j++)x[j]=isfinite(x[j])?bp_unit(x[j]):0;
    for(int k=0;k<10;k++)out[k]=bpe_d[k];
    for(int k=0;k<24;k++){
        float t=bpe_b[k];
        for(int j=0;j<12;j++)t+=x[j]*bpe_a[j*24+k];
        float z=tanhf(t);
        for(int j=0;j<10;j++)out[j]+=z*bpe_c[10*k+j];
    }
}
static inline int bpe_fire(const float *u,float roll){
    return roll<.07f+.86f/(1+expf((u[5]-u[4])*8))?BP_VOLUME:BP_PRECISE;
}
static inline int bpe_motion(const float *u,unsigned mask,float roll){
    float high=-1e9f,p[4]={0},total=0;
    for(int j=0;j<4;j++)if(mask&(1u<<j))high=fmaxf(high,u[j]);
    for(int j=0;j<4;j++)if(mask&(1u<<j))total+=(p[j]=expf((u[j]-high)*12));
    float cut=roll*total;
    for(int j=0;j<4;j++)if((cut-=p[j])<0)return j;
    for(int j=3;j>0;j--)if(mask&(1u<<j))return j;
    return 0;
}
#endif
