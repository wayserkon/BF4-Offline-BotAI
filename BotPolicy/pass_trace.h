#pragma once
#include "egress.h"

/* Roll out by tested map and mode. Metro currently favors the old steering. */
static inline int bpt_map_enabled(const char *level){
#ifdef BP_ROUTE_TRIAL
    return level!=NULL;
#else
    return level && !strncmp(level,"MP_Prison_ConquestLarge0",sizeof "MP_Prison_ConquestLarge0");
#endif
}

/* A bounded history of friendly infantry, sampled at the squad tick.
   Only live teammates can suggest an exit. No names or disk cache. */
enum { BPT_HISTORY=32, BPT_LEGS=12 };
typedef struct {
    const void *body;
    unsigned serial,last;
    int team,n;
    float p[BPT_HISTORY][3];
} BPTTrack;
typedef struct {
    float score;
    int n;
    float p[BPT_LEGS][3];
} BPTExit;

static inline void bpt_sample(BPTTrack *t,const void *body,int team,unsigned serial,
                              unsigned frame,const float *p){
    if(!body || !serial || !isfinite(p[0]+p[1]+p[2])){
        t->n=0;return;
    }
    if(t->body!=body || t->serial!=serial || t->team!=team || frame-t->last!=15 ||
       (t->n && (bpl_range(p,t->p[t->n-1])>2.55f || fabsf(p[1]-t->p[t->n-1][1])>1.1f)))
        t->n=0;
    if(t->n==BPT_HISTORY){
        memmove(t->p,t->p+1,sizeof t->p[0]*(BPT_HISTORY-1));t->n--;
    }
    t->last=frame;t->body=body;t->team=team;t->serial=serial;
    memcpy(t->p[t->n++],p,sizeof t->p[0]);
}

/* Direction changes at a doorway can swing a projected escort position
   through the wall. Prefer the runner's actual approach, including stairs.
   Discard short shuffles, reversals, pauses and stale histories. */
static inline int bpt_follow(const BPTTrack *t,const void *body,int team,unsigned frame,
                             float trail,float *goal){
    if(!body || t->body!=body || t->team!=team || t->last!=frame || t->n<4)return 0;
    const float *now=t->p[t->n-1];
    float length=0;
    for(int j=t->n-2;j>=0 && j>=t->n-11;j--){
        float step=bpl_range(t->p[j+1],t->p[j]);
        length+=step;
        if(length<trail)continue;
        if(bpl_range(now,t->p[j])<.65f*length)return 0;
        memcpy(goal,t->p[j],sizeof t->p[j]);return 1;
    }
    return 0;
}

/* Prefer recent crossings with real displacement. Select one short
   section, never the other soldier's target or combat instructions. */
static inline void bpt_consider(BPTExit *out,const BPTTrack *t,int team,unsigned serial,
                                unsigned frame,const float *p,const float *goal){
    if(t->n<6 || team!=t->team || t->serial!=serial || frame-t->last>=15)return;
    const float *end=t->p[t->n-1];
    if(bpl_range(p,end)<9)return;
    float before=bpl_range(p,goal);
    for(int i=t->n-5;i>=0;i--){
        const float *a=t->p[i];
        if(fabsf(a[1]-p[1])>.7f || bpl_range(a,p)>3.4f)continue;
        BPTExit c={0};
        const float *last=p;
        float walk=0;
        for(int j=i;j<t->n && c.n<BPT_LEGS;j++){
            const float *q=t->p[j];
            float leg=bpl_range(last,q);
            if(leg<1.15f)continue;
            if(leg>3.6f || fabsf(last[1]-q[1])>1.05f)break;
            walk+=leg;
            memcpy(c.p[c.n++],q,sizeof c.p[0]);
            last=q;
            float dist=bpl_range(p,q);
            if(dist<9)continue;
            float gain=before-bpl_range(q,goal);
            if(gain<2 || walk>1.65f*dist)break;
            if(isfinite(goal[1]))gain+=fabsf(p[1]-goal[1])-fabsf(q[1]-goal[1]);
            c.score=gain+.3f*dist-.5f*(walk-dist)-.07f*(t->n-1-i);
            if(c.score>out->score)*out=c;
            break;
        }
    }
}
