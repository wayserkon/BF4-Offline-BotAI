#ifndef BP_FORMATION_H
#define BP_FORMATION_H
#include "route_model.h"
#include "formation_weights.h"
#include "field_returns.h"
static inline float bpf_return(const float *x,const float *a,const float *b,const float *c,float d){
    for(int k=0;k<16;k++){
        float h=b[k];
        for(int j=0;j<9;j++)h+=x[j]*a[j*16+k];
        d+=tanhf(h)*c[k];
    }
    return fminf(1,fmaxf(0,d));
}
#define BPF_RETURN(key,x) bpf_return((x),bpf_##key##_a,bpf_##key##_b,bpf_##key##_c,bpf_##key##_d[0])
/* 0 = another approach, 1 = follow a nearby squadmate. Fit the two
   conditional returns separately. Only update when both were available. */
typedef struct {BFRouter arm[2];} BPFormation;
typedef struct {float x[BF_DIM];int valid,join;float prior;} BPChoice;
static inline float bpf_prior(const float *x){
    float gap=bpf_d[1]-bpf_d[0];
    for(int k=0;k<24;k++){
        float h=bpf_b[k];
        for(int j=0;j<12;j++)h+=x[j]*bpf_a[24*j+k];
        gap+=tanhf(h)*(bpf_c[2*k+1]-bpf_c[2*k]);
    }
    return fminf(.43f,fmaxf(-.43f,gap));
}
static inline void bpf_reset(BPFormation *m){
    for(int i=0;i<2;i++)bf_router_reset(m->arm+i);
}
static inline float bpf_chance(const BPFormation *m,const float *x){
    double gap=bf_rank(m->arm+1,x)-bf_rank(m->arm,x);
    return .12f+.76f/(1.f+expf((float)(-4*gap)));
}
static inline int bpf_pick(const BPFormation *m,BPChoice *c,unsigned mask,float roll){
    c->valid=mask==3;
    float gap=c->prior+(float)(bf_rank(m->arm+1,c->x)-bf_rank(m->arm,c->x));
    float p=.12f+.76f/(1+expf(-4*gap));
    c->join=c->valid?roll<p:mask==2;
    return c->join;
}
static inline int bpf_update(BPFormation *m,BPChoice *c,float reward){
    if(!c->valid)return 0;
    c->valid=0;
    return bf_learn(m->arm+c->join,c->x,reward);
}
#endif
