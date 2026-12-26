#ifndef BP_BURST_H
#define BP_BURST_H
#include "handling.h"

/* Weapon eligibility only. The encounter model chooses the opening style. */
enum {BP_TAP, BP_VOLUME, BP_PRECISE};
static inline int bp_style(const BPView *v){
    if(!v->gun || v->gun->hold<=90 || v->kit==BP_PISTOL || v->kit==BP_RECON)return BP_TAP;
    return BP_VOLUME;
}
/* Bias is correlated through the opening burst. The same projected point
   drives sight and trigger. Keep existing recoil, tracking and flick errors. */
static inline void bp_walk_burst(int style,BPAim *a,const BPState *s,const BPView *v,const BPHandling *h){
    if(style!=BP_VOLUME || (s->started && s->phase!=s->opening))return;
    float t=s->started?bp_unit((v->now-s->phase)/280.f):0;
    unsigned r=bp_draw(v,s->first+90177u);
    float width=(.21f+.44f*(r%1000)*.001f+.09f*h->move+.07f*h->cross);
    float amount=(1-t*t*(3-2*t))*width/fmaxf(7,v->distance);
    a->yaw+=amount*((r&1024)?1:-1);
    a->pitch+=amount*((r&2048)?.32f:-.38f);
}
static inline int bp_trigger_ready(int style,float yaw,float pitch,float range,float speed,int rushed){
    if(!isfinite(yaw+pitch+range+speed))return 0;
    if(style==BP_TAP)return bp_settled(yaw,pitch,range);
    float close=bp_unit((22-range)/18.f);
    if(style==BP_PRECISE){
        float gate=.016f+.018f*close+(rushed?.017f:0);
        return fabsf(yaw)<gate && fabsf(pitch)<gate*1.18f && speed<(rushed?4:2.2f)+close*2;
    }
    /* Bound the cone even when a close target runs across the muzzle. */
    float gate=fminf(.134f,.016f+1.05f/fmaxf(5,range));
    return fabsf(yaw)<gate && fabsf(pitch)<gate*.84f;
}
#endif
