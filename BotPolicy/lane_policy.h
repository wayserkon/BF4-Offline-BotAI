#pragma once
#include "route_model.h"
/* A team gets credit for progress through distinct approaches, not for
   drawing orders. Two samples must bracket a cut on the same life. */
typedef struct {unsigned last[9];} BPLCoverage;
static inline int bpl_band(float across,float width){
    float cutoff=fminf(10,fmaxf(6,width*.078f));
    return across < -cutoff?-1:across>cutoff;
}
static inline int bpl_passage(const float *p,const float *q,float length){
    if(!(length>=40 && q[0]-p[0]>=3 && q[0]-p[0]<=28))return -1;
    float cut=length*.38f;
    if(p[0]>=cut)cut=length*.58f;
    if(!(p[0]<cut && q[0]>=cut))return -1;
    float t=(cut-p[0])/(q[0]-p[0]);
    float y=p[1]+t*(q[1]-p[1]),x=p[2]+t*(q[2]-p[2]);
    if(!isfinite(x+y))return -1;
    return 3*(1+(y>2.5f)-(y< -2.5f))+1+bpl_band(x,length);
}
static inline int bpl_recent(unsigned at,unsigned now){return at && now-at<1440;}
static inline int bpl_open(BPLCoverage *c,int lane,unsigned now){
    if((unsigned)lane>=9)return 0;
    int fresh=!bpl_recent(c->last[lane],now);
    c->last[lane]=now;
    return fresh;
}
static inline int bpl_covered(const BPLCoverage *c,int arm,unsigned now){
    for(int j=arm;j<9;j+=3)if(bpl_recent(c->last[j],now))return 1;
    return 0;
}
static inline float bpl_reward(float progress,float alive,float together,int passed,int added){
    if(!isfinite(progress+alive+together))return -1;
    float gain=bf_unit(progress);
    return bf_unit(.47f*gain+.18f*bf_unit(alive)+.13f*bf_unit(together)+
        (passed?.08f:0)+(passed && added?.14f:0));
}
/* Use bounded online estimates. Preserve exploration and the geometric
   costs, including the assigned centre, even after a run of lucky kills. */
static inline float bpl_value(const BFRouter *m,const float *x){
    return (float)fmin(.8,fmax(.1,bf_rank(m,x)));
}
static inline int bpl_draw(const BFRouter *arms,int n,const float *x,unsigned roll){
    float w[3],sum=0;
    for(int k=0;k<n;k++){
        w[k]=expf(3.2f*bpl_value(arms+k,x));sum+=w[k];
    }
    float r=(roll>>8)*(1.f/16777216.f)*sum;
    for(int k=0;k<n;k++)if((r-=w[k])<0)return k;
    return n-1;
}
