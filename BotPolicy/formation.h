#ifndef BP_FORMATION_H
#define BP_FORMATION_H
#include "route_model.h"
/* 0 = another approach, 1 = follow a nearby squadmate. Fit the two
   conditional returns separately. Only update when both were available. */
typedef struct {BFRouter arm[2];} BPFormation;
typedef struct {float x[BF_DIM];int valid,join;} BPChoice;
static inline void bpf_reset(BPFormation *m){
    for(int i=0;i<2;i++)bf_router_reset(m->arm+i);
}
static inline float bpf_chance(const BPFormation *m,const float *x){
    double gap=bf_rank(m->arm+1,x)-bf_rank(m->arm,x);
    return .12f+.76f/(1.f+expf((float)(-4*gap)));
}
static inline int bpf_pick(const BPFormation *m,BPChoice *c,unsigned mask,float roll){
    c->valid=mask==3;
    c->join=c->valid?roll<bpf_chance(m,c->x):mask==2;
    return c->join;
}
static inline int bpf_update(BPFormation *m,BPChoice *c,float reward){
    if(!c->valid)return 0;
    c->valid=0;
    return bf_learn(m->arm+c->join,c->x,reward);
}
#endif
