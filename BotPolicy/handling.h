#ifndef BP_HANDLING_H
#define BP_HANDLING_H
#include "engagement.h"
#include "tracking.h"
typedef struct {
    uintptr_t target;
    uint32_t last, jump_at, roll_at, salt;
    float lateral, vertical, flick;
    int jumped, charging, tried, bad_aim, kick, missed;
    uintptr_t observed;
    uint32_t sample_at;
    float mx,mz,tx,tz,yaw,move,swing,cross,lag,lead_x,lead_z,vx,vz;
    unsigned aim_chance, kick_chance;
    int footwork;
    BPTMotion track;
    float lead_y,my,vy,pitch;
} BPHandling;

static inline float bp_unit(float a){return fminf(1.f,fmaxf(0,a));}
static inline float bp_angle(float a){return atan2f(sinf(a),cosf(a));}

/* The trigger gate and stick controller use the same projected point.
   Keep a small tracking error and finite stick speed, especially at range. */
typedef struct {float yaw,pitch;unsigned frame;uintptr_t enemy;} BPAim;
static inline BPAim bp_sight(const BPHandling *h,float dx,float dy,float dz,int pose,
                             float speed,float gravity,unsigned frame,uintptr_t enemy){
    float rise=pose==2?.35f:pose==1?.85f:1.2f;
    dx+=h->lead_x;dz+=h->lead_z;
    float span=hypotf(dx,dz),offset=h->lateral+h->flick+h->lag*span;
    float altitude=dy+rise-1.6f+h->lead_y;
    float t=hypotf(span,altitude)/speed;
    float az=atan2f(dx,dz)+atan2f(offset,fmaxf(.01f,span));
    float el=atan2f(altitude+.5f*gravity*t*t+h->vertical,hypotf(span,offset));
    return (BPAim){az,el,frame,enemy};
}
static inline float bp_turn_gain(float range){
    return 1.65f-.85f*bp_unit((range-12.f)/55.f);
}
static inline int bp_settled(float yaw_error,float pitch_error,float range){
    float close=bp_unit((18.f-range)/15.f);
    return fabsf(yaw_error)<.06f+.032f*close && fabsf(pitch_error)<.065f+.02f*close;
}

/* Motion samples are timestamped, not tied to a particular server tick rate.
   Follow the enemy in world space. Include our lateral movement only in
   tracking difficulty, never in the enemy's ballistic lead. */
static inline void bp_follow3(BPHandling *h,const BPView *v,float mx,float my,float mz,
                             float tx,float ty,float tz,float yaw,float yaw_error,
                             float pitch,float pitch_error) {
    uint32_t ms=v->now-h->sample_at;
    float dx=tx-mx,dz=tz-mz,span=fmaxf(.1f,hypotf(dx,dz));
    float arc=bp_unit(hypotf(yaw_error,pitch_error)/1.15f);
    if(h->observed!=v->target || ms>300 || hypotf(tx-h->tx,tz-h->tz)>12 ||
       fabsf(ty-h->track.y)>4 || fabsf(my-h->my)>4) {
        h->observed=v->target; h->move=h->vx=h->vy=h->vz=h->cross=0;
        h->swing=arc;
        h->lag=fminf(.48f,fmaxf(-.48f,-yaw_error*.33f));
        h->track=(BPTMotion){.y=ty};
        h->lead_x=h->lead_y=h->lead_z=0;h->roll_at=v->now-2000;
    } else if(ms>=25) {
        float dt=ms*.001f, alpha=1.f-expf(-dt/.105f);
        float ux=(mx-h->mx)/dt,uy=(my-h->my)/dt,uz=(mz-h->mz)/dt;
        float vx=(tx-h->tx)/dt,vy=(ty-h->track.y)/dt,vz=(tz-h->tz)/dt;
        float sweep=hypotf(bp_angle(yaw-h->yaw),pitch-h->pitch);
        h->swing=fmaxf(h->swing*expf(-dt/.38f),fmaxf(arc,bp_unit(sweep/(dt*5.f))));
        h->move+=alpha*(bp_unit(sqrtf(ux*ux+uy*uy+uz*uz)/5.5f)-h->move);
        if(hypotf(vx,vz)<24) {
            h->vx+=alpha*(vx-h->vx);h->vz+=alpha*(vz-h->vz);
        }
        if(fabsf(vy)<=12)h->vy+=alpha*(vy-h->vy);
        else h->vy=0;
        /* Resolve relative motion across and up the sight picture. Closing
           straight along an inclined sightline is not transverse movement. */
        float rx=h->vx-ux,rz=h->vz-uz,lateral=(rx*dz-rz*dx)/span;
        float radial=(rx*dx+rz*dz)/span,range=hypotf(span,ty-my);
        float up=((h->vy-uy)*span-radial*(ty-my))/range;
        h->cross+=alpha*(bp_unit(hypotf(lateral,up)/5.f)-h->cross);
        h->lag*=expf(-dt/(.105f+.065f*h->swing));
        float lead[3];
        bpt_update(&h->track,dt,vx,ty,vz,range,lead);
        h->lead_x=lead[0];h->lead_y=lead[1];h->lead_z=lead[2];
    } else return;
    h->sample_at=v->now;h->mx=mx;h->my=my;h->mz=mz;h->tx=tx;h->tz=tz;h->yaw=yaw;h->pitch=pitch;
    unsigned skill=bp_difficulty(v->personality);
    h->aim_chance=(unsigned)fminf(80.f,6+skill+31*h->swing+17*h->move+13*h->cross+
                                     (h->charging?18:0)+8*bp_unit(v->distance/100.f));
    h->kick_chance=(unsigned)fminf(74.f,7+skill+12*h->swing+20*h->move+9*h->cross+
                                      (h->charging?17:0)+(v->gun && v->gun->hold>180?8:0));
    float bonus=bp_bonus(v->personality),tier=bp_tier(v->personality);
    float aim=(h->aim_chance*(1-.19f*tier)-1.5f*tier)*(1-.22f*bonus);
    float kick=(h->kick_chance*(1-.16f*tier)-tier)*(1-.16f*bonus);
    h->aim_chance=(unsigned)fminf(88,fmaxf(3,aim+.5f));
    h->kick_chance=(unsigned)fminf(85,fmaxf(3,kick+.5f));
}

static inline void bp_follow(BPHandling *h,const BPView *v,float mx,float mz,
                             float tx,float tz,float yaw,float yaw_error){
    bp_follow3(h,v,mx,0,mz,tx,0,tz,yaw,yaw_error,0,0);
}
/* A rushed first pull can overshoot or undershoot. Keep the same sign and
   draw through the first shot, then let tracking correct the aim point. */
static inline void bp_first_pull(BPHandling *h,BPState *s,const BPView *v,float turn){
    if(bp_contact(s,v)){
        float haste=bp_unit((340.f-s->delay)/185.f);
        float load=bp_unit(.68f*h->swing+.18f*h->move+.24f*h->cross);
        float chance=(.018f+.10f*load+haste*(.08f+.32f*load))*(1-.12f*bp_tier(v->personality));
        if(bp_draw(v,s->first+7831u)%10000u<(unsigned)(chance*10000)){
            float sign=turn<0?-1.f:1.f;
            if(bp_draw(v,s->first+9211u)&1u)sign=-sign;
            s->flick=sign*fminf(1.f,v->distance/8.f)*(.52f+.62f*load+.22f*haste);
        }
    }
    float age=(float)(v->now-s->first);
    h->flick=s->flick*bp_unit((s->delay+250.f-age)/235.f);
}

/* Decide once per approach. The cooldown survives a change of enemy. */
static inline int bp_approach(BPHandling *h, const BPView *v, int free_to_jump) {
    if(h->target!=v->target || v->now-h->last>350) {
        h->target=v->target; h->tried=0; h->lateral=h->vertical=0;
        h->roll_at=v->now-2000; h->charging=0;
    }
    h->last=v->now;
    if(h->charging && v->now-h->jump_at>=480)h->charging=0;
    if(!free_to_jump || !v->visible || v->distance<4 || v->distance>13 ||
       v->facing<.65f || v->kit==BP_RECON || h->tried)return 0;
    h->tried=1;
    unsigned urge=16u+((v->personality*31u)%15u);
    if(h->footwork==1)urge=0;
    if(h->footwork==2 || h->footwork==4)urge+=10;
    if((h->jumped && v->now-h->jump_at<8500) || bp_draw(v, v->now+901u)%100>=urge)return 0;
    h->jumped=h->charging=1; h->jump_at=v->now;
    return 1;
}

/* A correlated error on the aim point, in metres. No changes to player
   input, projectile damage, weapon stats or hit registration. */
static inline void bp_control(BPHandling *h, const BPView *v, const BPState *s) {
    if(s->target!=v->target || s->gun!=v->gun) { h->lateral=h->vertical=0; return; }
    uint32_t now=v->now;
    if(now-h->roll_at>=1500 || (s->started && h->salt!=s->phase)) {
        h->roll_at=now; h->salt=s->started?s->phase:now;
        h->bad_aim=(bp_draw(v,h->salt+13)%100u)<h->aim_chance;
        h->kick=(bp_draw(v,h->salt+29)%100u)<h->kick_chance;
        h->missed=h->bad_aim || h->kick;
    }
    float progress=(now-h->roll_at)/440.f;
    float fade=progress>1?0:1-progress;
    float hand=(bp_draw(v,h->salt+91)&1u)?1.f:-1.f;
    float scale=fminf(1.f,v->distance/9.f)*(1-.105f*bp_tier(v->personality));
    float rise=s->started?fminf(1.f,(now-s->phase)/190.f):0;
    if(s->started && now-s->phase>s->on)rise*=fmaxf(0,1.f-(now-s->phase-s->on)/220.f);
    h->lateral=hand*scale*((h->bad_aim?.68f:.075f)*fade+(h->kick?.21f:.035f)*rise);
    h->vertical=scale*((h->kick?.98f:.065f)*rise+(h->charging?.23f:0));
}
typedef struct {
    BPHandling motion;
    unsigned changed, last, kind, chance;
    float side, up, desired_side, desired_up;
    uintptr_t seat;
} BPTurret;
/* Keep the original ballistic calculation. Change the gun's desired angles
   smoothly. The driver/flight controls do not use these offsets. */
static inline void bp_turret(BPTurret *g,unsigned id,uintptr_t seat,uintptr_t who,
        unsigned kind,unsigned now,const float *pos,const float *enemy,
        float yaw,float *az,float *el) {
    float range=hypotf(enemy[0]-pos[0],enemy[2]-pos[2]);
    if(!isfinite(range)||range<.1f)return;
    BPView v={now,id,who,BP_SUPPORT,range,1,0,1,1,NULL};
    unsigned elapsed=now-g->last;
    if(g->motion.observed!=who || g->kind!=kind || g->seat!=seat || elapsed>550){
        *g=(BPTurret){0}; g->seat=seat;g->kind=kind;g->changed=now-1000;elapsed=30;
    }
    g->last=now;
    float altitude=enemy[1]-pos[1];
    if(!isfinite(altitude+*el))return;
    bp_follow3(&g->motion,&v,pos[0],pos[1],pos[2],enemy[0],enemy[1],enemy[2],
               yaw,*az,atan2f(altitude,range)-*el,*el);
    BPHandling *h=&g->motion;
    float lateral=(h->vx*(enemy[2]-pos[2])-h->vz*(enemy[0]-pos[0]))/range;
    if(kind==2){
        /* The main and coaxial weapons already lead vertically upstream.
           Passenger guns only have gravity compensation in the host. */
        float t=fminf(hypotf(range,altitude)/600.f+.07f,.50f);
        float radial=(h->vx*(enemy[0]-pos[0])+h->vz*(enemy[2]-pos[2]))/range;
        *az+=atan2f(lateral*t,range);
        *el+=atan2f(altitude+h->vy*t,fmaxf(.1f,range+radial*t))-atan2f(altitude,range);
    }
    if(now-g->changed>=(kind==0?890u:390u)){
        g->changed=now;
        g->chance=(unsigned)fminf(76.f,(8+20*h->move+26*h->swing+14*h->cross+(id%7))*(1-.13f*bp_tier(id)));
        int slip=bp_draw(&v,now+47)%100<g->chance;
        float amount=(kind==0?.014f:kind==1?.009f:.012f)*(slip?1.f:.10f);
        g->desired_side=(bp_draw(&v,now+91)&1?1.f:-1.f)*amount;
        g->desired_up=(bp_draw(&v,now+103)&1?.55f:-.38f)*amount;
    }
    float a=1-expf(-(float)elapsed/115.f);
    g->side+=a*(g->desired_side-g->side);
    g->up+=a*(g->desired_up-g->up);
    *az+=g->side+.16f*h->lag;
    *el+=g->up;
}
#endif
