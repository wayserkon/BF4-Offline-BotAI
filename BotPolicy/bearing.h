#pragma once
#include <math.h>
/* World bearing is atan2(dx,dz). The tangent towards increasing yaw
   points to the soldier's left. The host's positive strafe moves right.
   Convert only at the input boundary, never for turn or clearance math. */
static inline float bp_strafe_input(float tangent){
    return -tangent;
}
typedef struct {
    unsigned frame,blocked,until;
    float goal;
    void *body;
} BPTurn;
typedef struct {
    void *body;
    unsigned start,last,until;
    float x,z,yaw,arc;
} BPOrbit;
/* Accumulate actual yaw, including alternating left-right corrections.
   Crossing zero is a small change. One deliberate U-turn is allowed. */
static inline int bp_orbit(BPOrbit *o,void *body,unsigned f,float x,float z,float yaw){
    if(body!=o->body || f-o->last>3 || f-o->start>90 ||
       (x-o->x)*(x-o->x)+(z-o->z)*(z-o->z)>3.24f)
        *o=(BPOrbit){.body=body,.start=f,.x=x,.z=z,.yaw=yaw};
    o->arc+=fabsf(remainderf(yaw-o->yaw,6.2831853f));o->yaw=yaw;o->last=f;
    if(o->arc>4.2f && f-o->start>22 && !o->until)o->until=f+42;
    return o->until>f;
}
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
    if(s->blocked>=7 && f>=s->until){s->until=f+75;s->blocked=0;}
    if(delta<=0 || delta<.025f)s->until=0;
    if(f<s->until)delta-=6.2831853f;
    return fabsf(delta)<.004f?0:delta;
}
/* Save the steering direction after local path repair. The final objective
   can be on the other side of a wall or behind a flight of stairs. */
typedef struct {
    void *body;
    unsigned frame;
    float yaw,goal,error,range2;
    int seam;
} BPScanMove;
static inline float bp_scan_arc(BPScanMove *m,BPTurn *turn,void *body,unsigned f,
                                float goal,float yaw,float range2,int marching){
    if(!marching){
        m->body=NULL;
        return bp_arc(turn,body,f,goal,yaw,1);
    }
    float delta=remainderf(goal-yaw,6.2831853f);
    /* At the engine's one-sided yaw stop a small correction can be walked
       sideways. Never request a full revolution for a few degrees of drift. */
    int seam=yaw>=-.018f && yaw<=0 && delta>0 && delta<.72f;
    if(seam)*turn=(BPTurn){0};
    *m=(BPScanMove){body,f,yaw,goal,delta,range2,seam};
    return seam?0:bp_arc(turn,body,f,goal,yaw,1);
}
