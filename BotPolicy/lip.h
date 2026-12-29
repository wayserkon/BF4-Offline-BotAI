#pragma once
#include <math.h>
#include <string.h>

/* Directional progress, sampled at 6 Hz. A soldier shuffling along the
   edge of a low obstacle can keep resetting the normal distance timer. */
typedef struct {
    const void *body;
    unsigned serial,last,after,attempt,accepted;
    float start[3],prev[3],axis[2],travel,goal[2];
    int count,riser;
} BPLip;

/* The lower C-side landing runs diagonally below the main walking route.
   Scope this to the known Metro grid at the call site. A match permits a
   quicker probe, never a vault without a checked landing. */
static inline int bp_lip_riser(const float *p,float gx,float gz){
    return p[1]>58.08f && p[1]<58.48f && p[2]>-241.1f && p[2]<-236.25f &&
        fabsf(p[0]+178.37f-.4142f*(p[2]+240.84f))<.38f &&
        gz<-250 && fabsf(gx-p[0])<1.4f*(p[2]-gz);
}
static inline int bp_lip_observe(BPLip *s,const void *body,unsigned serial,unsigned frame,
                                const float *p,const float *w,float gx,float gz,int riser){
    if(!body || !w || !isfinite(gx+gz+p[0]+p[1]+p[2]+w[0]+w[1]+w[2])){
        s->count=0;return 0;
    }
    if(s->body!=body || s->serial!=serial || frame<s->last)
        *s=(BPLip){.body=body,.serial=serial};
    if(frame<s->after || (s->count && frame-s->last<10))return 0;
    float x=w[0]-p[0],z=w[2]-p[2],len=hypotf(x,z);
    if(len<1.6f || hypotf(gx-p[0],gz-p[2])<5.f){
        s->count=0;return 0;
    }
    x/=len;z/=len;
    float step=hypotf(p[0]-s->prev[0],p[2]-s->prev[2]);
    if(!s->count || s->riser!=riser || frame-s->last>18 || step>2.3f ||
       fabsf(p[1]-s->start[1])>.32f || x*s->axis[0]+z*s->axis[1]<.85f ||
       hypotf(s->goal[0]-gx,s->goal[1]-gz)>4.f){
        memcpy(s->start,p,3*sizeof(float));
        s->axis[0]=x;s->axis[1]=z;s->goal[0]=gx;s->goal[1]=gz;
        s->travel=0;s->count=0;s->riser=riser;
    }else s->travel+=step;
    memcpy(s->prev,p,3*sizeof(float));s->last=frame;
    if(++s->count<(riser?3:7))return 0;
    s->count=0;
    float dx=p[0]-s->start[0],dz=p[2]-s->start[2];
    float forward=s->axis[0]*dx+s->axis[1]*dz;
    if(riser)return hypotf(dx,dz)<.42f && s->travel<.62f;
    /* Clear advances, retreats and broad flanks do not warrant a probe.
       Keep both a body pressed against a lip and a short lateral slide. */
    return fabsf(forward)<.54f && hypotf(dx,dz)<3.35f && s->travel<6.5f;
}
static inline int bp_lip_sample(BPLip *s,const void *body,unsigned serial,unsigned frame,
                               const float *p,const float *w,float gx,float gz){
    return bp_lip_observe(s,body,serial,frame,p,w,gx,gz,0);
}

static inline int bp_lip_landing(const float *p,const float *landing,float rise,
                                  float dx,float dz){
    float x=landing[0]-p[0],z=landing[2]-p[2],dy=landing[1]-p[1];
    return isfinite(rise+dy+x+z) && rise>=.55f && rise<=1.18f &&
           dy>=-1.45f && dy<=rise+.12f && x*dx+z*dz>=.78f &&
           hypotf(x,z)<=3.9f;
}
