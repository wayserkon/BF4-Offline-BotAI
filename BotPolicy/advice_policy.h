#pragma once
#include <math.h>
#include <stdint.h>

/* The two launcher networks produce four unnormalised logits each.
   Their action numbers have different meanings. Never carry a decision
   from a spot or a squad report over to a visible opponent. */
enum { BP_AD_MARK, BP_AD_REPORT, BP_AD_DUEL };
enum { BP_AD_DRAW, BP_AD_HOLD, BP_AD_STALE, BP_AD_CHANGED, BP_AD_INVALID,
       BP_AD_WEAK, BP_AD_RESTRICTED };
typedef struct {
    const void *body,*contact,*target;
    int team,squad,kind,flag,side;
    unsigned frame,allowed;
    float x[8];
} BPAdviceInput;
typedef struct {
    BPAdviceInput sent,origin;
    int active,action;
} BPAdvice;
typedef struct {
    int action,reason;
    float p[4],confidence,prior,roll;
} BPAdviceDecision;
static inline unsigned bp_advice_steps(int room,int forward,int escort,float hp,float range){
    unsigned mask=1u; /* hold */
    if(room)mask|=2u|8u;
    if(forward && !escort && hp>=38 && range>=6)mask|=4u;
    return mask;
}
static inline int bp_advice_same(const BPAdviceInput *a,const BPAdviceInput *b){
    if(!a->body || !a->contact || !a->target || a->body!=b->body ||
       a->contact!=b->contact || a->target!=b->target || a->kind!=b->kind ||
       a->team!=b->team || a->squad!=b->squad || a->flag!=b->flag ||
       a->side!=b->side || a->allowed!=b->allowed)return 0;
    for(int i=0;i<8;i++)if(!(fabsf(a->x[i]-b->x[i])<=.26f))return 0;
    return 1;
}
static inline unsigned bp_advice_window(int kind){
    return kind==BP_AD_DUEL?30u:45u; /* Two or three 4 Hz observations. */
}
static inline int bp_advice_prob(const float *logits,unsigned mask,float *p,float *confidence){
    float top=-INFINITY;int n=0;
    for(int k=0;k<4;k++){
        if(!isfinite(logits[k]) || fabsf(logits[k])>100)return BP_AD_INVALID;
        if(mask&(1u<<k)){top=fmaxf(top,logits[k]);n++;}
    }
    if(n<2)return BP_AD_RESTRICTED;
    float sum=0,concentration=0;
    for(int k=0;k<4;k++){
        p[k]=mask&(1u<<k)?expf(logits[k]-top):0;
        sum+=p[k];
    }
    for(int k=0;k<4;k++){
        p[k]/=sum;
        concentration+=p[k]*p[k];
    }
    /* 0 for equal legal scores, 1 for all mass on one action. A near
       tie between two good options among four is still useful advice. */
    *confidence=fmaxf(0,(n*concentration-1)/(n-1));
    return *confidence<.015f?BP_AD_WEAK:BP_AD_DRAW;
}
static inline int bp_advice_sample(const float *p,float roll){
    float cdf=0;int action=0;
    for(int k=0;k<4;k++)if(p[k]>0){
        action=k;cdf+=p[k];
        if(roll<cdf)break;
    }
    return action;
}
/* A delayed answer describes the previous observation, never the current
   one. Refresh eligibility every time, even while keeping an intent. */
static inline BPAdviceDecision bp_advice_decide(BPAdvice *s,const BPAdviceInput *now,
                                                const float *logits,int rule,uint32_t draw){
    BPAdviceDecision d={.action=rule,.reason=BP_AD_STALE,.roll=-1};
    int held=s->active;
    s->active=0;
    unsigned dt=now->frame-s->sent.frame;
    int match=(dt==15 || !dt) && bp_advice_same(now,&s->sent);
    s->sent=*now;
    if(!logits)return d;
    if(!match){d.reason=BP_AD_CHANGED;return d;}
    unsigned mask=now->allowed&15u;
    d.reason=bp_advice_prob(logits,mask,d.p,&d.confidence);
    if(d.reason!=BP_AD_DRAW)return d;
    if(held && now->frame-s->origin.frame<bp_advice_window(now->kind) &&
       bp_advice_same(now,&s->origin)){
        d.reason=BP_AD_HOLD;d.action=s->action;s->active=1;
        return d;
    }
    /* Preserve a modest prior on a legal map order. Movement uses the
       network's own distribution. The fallback there is no intervention. */
    if((unsigned)rule<4 && (mask&(1u<<rule))){
        d.prior=.26f-.18f*d.confidence;
        for(int k=0;k<4;k++)d.p[k]*=1-d.prior;
        d.p[rule]+=d.prior;
    }
    d.roll=(draw>>8)*(1.f/16777216.f);
    d.action=bp_advice_sample(d.p,d.roll);
    s->origin=*now;s->action=d.action;s->active=1;
    return d;
}
