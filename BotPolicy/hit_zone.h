#ifndef BP_HIT_ZONE_H
#define BP_HIT_ZONE_H
#include "exposure.h"
#include "hit_zone_weights.h"
enum {BPZ_DUCK,BPZ_SHIFT,BPZ_JUMP,BPZ_RUN};
static inline void bpz_scores(float *x,float *out){
    for(int j=0;j<12;j++)x[j]=isfinite(x[j])?bp_unit(x[j]):0;
    for(int j=0;j<6;j++)out[j]=bpz_d[j];
    for(int k=0;k<24;k++){
        float t=bpz_b[k];
        for(int j=0;j<12;j++)t+=x[j]*bpz_a[j*24+k];
        float z=tanhf(t);
        for(int j=0;j<6;j++)out[j]+=z*bpz_c[6*k+j];
    }
}
static inline int bpz_pick(const float *u,int torso,int head,float roll){
    if(!head)return 0;
    if(!torso)return 1;
    return roll<.025f+.81f/(1+expf(1.05f+8*(u[0]-u[1])));
}
/* The side leg must reduce remaining horizontal distance, including
   after nav snapping. Shrink the excursion near the destination. */
static inline int bpz_progress(const float *p,const float *q,float tx,float tz){
    float remaining=hypotf(tx-p[0],tz-p[2]);
    return remaining>3 && hypotf(tx-q[0],tz-q[2])<remaining-.65f;
}
#endif
