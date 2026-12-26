#ifndef BF_COOP_H
#define BF_COOP_H
#include "pace.h"
#include "coop_weights.h"
/* A small shared actor adds logits to the frozen v1.5 policy. */
static inline int bf_actor(const float *x,int mask,float *prob,int *base){
    float v[3];int best=bf_scores(x,v);
    if(best<0)return -1;
    for(int j=12;j<16;j++)if(!(x[j]>=0 && x[j]<=1))return -1;
    *base=mask && best==0?1:best;
    float total=0,peak=v[best];
    for(int k=0;k<3;k++){
        float z=bf_residual[48+k];
        for(int j=0;j<16;j++)z+=x[j]*bf_residual[j*3+k];
        if(!isfinite(z))return -1;
        float prior=fmaxf(-2.f,3*(v[k]-peak));
        if(mask && best==0 && k==1)prior=0;
        prob[k]=(mask && !k)?0:expf(prior+fminf(2,fmaxf(-2,z)));
        total+=prob[k];
    }
    int pick=*base;
    for(int k=0;k<3;k++)prob[k]/=total;
    for(int k=0;k<3;k++)if(prob[k]>prob[pick])pick=k;
    return pick;
}
#endif
