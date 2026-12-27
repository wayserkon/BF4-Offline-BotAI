#ifndef BP_GAZE_H
#define BP_GAZE_H
#include "handling.h"
#include "burst.h"
#include "gaze_policy.h"
#include "gaze_weights.h"
typedef struct {
    void *body;
    uintptr_t target;
    unsigned frame,tracked;
    float yaw,pitch,vx,vy,speed,tx,ty,ax,ay,range,ex,ey;
    float peak;
    int flick;
} BPGaze;

static inline void bpg_observe(BPGaze *s,void *body,unsigned frame,float yaw,float pitch){
    unsigned dt=frame-s->frame;
    if(!isfinite(yaw+pitch) || !body){*s=(BPGaze){0};return;}
    if(s->body!=body || dt>6){
        *s=(BPGaze){.body=body,.frame=frame,.yaw=yaw,.pitch=pitch};
        return;
    }
    if(!dt)return;
    float a=1-powf(.68f,(float)dt);
    float vx=remainderf(yaw-s->yaw,6.2831853f)*60/dt,vy=(pitch-s->pitch)*60/dt;
    s->vx+=a*(12*bpg_clip(vx/12)-s->vx);
    s->vy+=a*(16*bpg_clip(vy/16)-s->vy);
    s->peak=bpg_impulse(s->peak,hypotf(vx,vy),(float)dt);
    s->speed=fmaxf(s->peak,hypotf(s->vx,s->vy));
    if(s->speed<2.5f)s->flick=0;
    s->yaw=yaw;s->pitch=pitch;s->frame=frame;
}
/* Keep the random direction across an acquisition. A faster turn expands
   its magnitude on both axes without adding white noise or changing weapons. */
static inline void bpg_project(BPGaze *s,BPAim *a,const BPView *v,float az,float el){
    unsigned dt=a->frame-s->tracked;
    if(a->enemy!=s->target || dt>3){
        s->target=a->enemy;s->tx=s->ty=0;
        unsigned r=bp_draw(v,a->frame+7361u);
        s->ex=(r&65535)/32767.5f-1;s->ey=(r>>16)/32767.5f-1;
    }else if(dt){
        float vx=remainderf(az-s->ax,6.2831853f)*60/dt,vy=(el-s->ay)*60/dt;
        float alpha=1-powf(.76f,(float)dt);
        if(fabsf(vx)<3 && fabsf(vy)<3){
            s->tx+=alpha*(vx-s->tx);s->ty+=alpha*(vy-s->ty);
        }else s->tx=s->ty=0;
    }
    s->tracked=a->frame;s->ax=az;s->ay=el;s->range=v->distance;
    /* One roll per fast sweep, even when crossing several targets. */
    if(s->speed>=6 && !s->flick){
        unsigned r=bp_draw(v,a->frame+14771u);
        s->flick=bpg_flick_scale((r>>8)/16777216.f)<1?2:1;
    }
    float noise=bpg_error(s->speed)*bpg_direction_scale(s->ex,s->ey)*(s->flick==2?.16f:1.f);
    a->yaw+=noise*s->ex;a->pitch+=noise*s->ey;
}
#endif
