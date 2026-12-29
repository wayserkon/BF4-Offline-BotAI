#ifndef BP_ZOOM_H
#define BP_ZOOM_H
#include "burst.h"
#include "route_model.h"

/* A choice concerns the zoom button only. The weapon's actual zoom phase
   is observed separately (if available) by the cadence controller. */
typedef struct {
    const BPGun *gun;
    char *body;
    uintptr_t target;
    unsigned start,last,hold;
    int want;
    float x[BF_DIM],prior,p;
} BPZoomChoice;

/* The initial preference is deliberately weak at intermediate distances.
   The two round-local models learn the relative return of requesting zoom
   and leaving the weapon alone, not a change in its mechanical accuracy. */
static inline int bp_zoom_choose(BPZoomChoice *s,const BFRouter *arms,unsigned frame,
                                 char *body,const BPView *v,float speed,int precise,
                                 int threat,int firing){
    const BPGun *gun=v->gun;
    if(!body || !gun || !v->visible || !v->target || !isfinite(v->distance+speed) ||
       v->distance<4 || speed<0 || (unsigned)gun->style>=BP_COUNT){
        *s=(BPZoomChoice){0};
        return 0;
    }
    int same=s->body==body && s->target==v->target && s->gun==gun && frame-s->last<=1;
    if(same && (frame-s->start<s->hold || firing)){
        s->last=frame;
        return 0;
    }
    float sticky=same?(s->want?.55f:-.35f):0;
    *s=(BPZoomChoice){.body=body,.target=v->target,.gun=gun,.start=frame,.last=frame,
        .hold=42+bp_draw(v,frame+9217u)%25,
        .x={1,bp_unit((v->distance-4)/28),bp_unit((v->distance-32)/50),
            bp_unit(speed/5.5f),!!precise,!!threat,bp_unit(gun->active/175.f),
            gun->style==BP_RECON || (gun->style==BP_RIFLE && gun->hold<=90),
            gun->style==BP_PISTOL || gun->style==BP_CARBINE}};
    float *x=s->x;
    float logit=-2.05f+4.75f*x[1]+.75f*x[2]-1.35f*x[3]+.74f*x[4]-
        .84f*x[5]+.8f*x[6]+.52f*x[7]-.52f*x[8]+sticky;
    s->prior=1/(1+expf(-logit));
    float delta=(float)(bf_rank(arms+1,x)-bf_rank(arms,x));
    s->p=1/(1+expf(-logit-fmaxf(-1,fminf(1,2.2f*delta))));
    s->want=(bp_draw(v,frame+631087u)>>8)/16777216.f<s->p;
    return 1;
}
#endif
