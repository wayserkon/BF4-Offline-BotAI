#pragma once
#include <math.h>
typedef struct {
    unsigned frame,blocked,until;
    float goal;
    void *body;
} BPTurn;
/* Most headings can use the short arc. Only commit to going around if
   successive frames actually show the old engine's one-way yaw stop. */
static float bp_arc(BPTurn *s,void *body,unsigned f,float goal,float yaw,int required){
    if(!isfinite(goal)||!isfinite(yaw))return 0;
    float delta=remainderf(goal-yaw,6.2831853f);
    if(!required)return fabsf(delta)<.026f?0:delta;
    if(body!=s->body || f-s->frame>2 || fabsf(remainderf(goal-s->goal,6.2831853f))>.68f)
        *s=(BPTurn){.body=body};
    if(s->frame!=f){
        if(yaw>-.012f && yaw<=.001f && delta>.04f)s->blocked++;
        else s->blocked=0;
        s->frame=f;s->goal=goal;
    }
    if(s->blocked>=7){s->until=f+75;s->blocked=0;}
    if(delta<=0 || delta<.025f)s->until=0;
    if(f<s->until)delta-=6.2831853f;
    return fabsf(delta)<.004f?0:delta;
}
