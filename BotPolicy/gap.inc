#include "gap.h"
/* An optional shortcut across a real break in the floor. Require a dry
   take-off and landing, shoulder room along the arc and an onward route. */
static int bp_gap_floor(const float *p,float x,float z,float dist,float side,float *out){
    float a[]={p[0]+x*dist+z*side,p[1]+.56f,p[2]+z*dist-x*side},b[]={a[0],a[1]-2,a[2]};
    float normal[3];
    return ray_hit(a,b,out,normal)>0 && normal[1]>.78f && sane_pos(out);
}
/* Count a crossing only after seeing the same soldier past the lip on a
   supporting surface. Lost observations remain censored, never successes. */
typedef struct {
    char *body;
    unsigned at,map;
    float origin[3],x,z,lip,width,y;
} BPGapAttempt;
static BPGapAttempt bp_gap_attempt[MAX_BOTS];
static void bp_gap_review(int i,unsigned f){
    BPGapAttempt *a=bp_gap_attempt+i;
    if(!a->body || (f+i)%4 || f-a->at<20)return;
    if(f-a->at>76 || !g_nav || g_navBuilding || a->map!=g_nav->serial ||
       a->body!=player_soldier(H->bots[i]) || player_vehicle(H->bots[i])){
        a->body=NULL;return;
    }
    float p[3],hit[3];
    if(!safe_read(a->body+OFF_SOLDIER_POS,p,12) || !sane_pos(p) ||
       !bp_gap_floor(p,a->x,a->z,0,0,hit) || fabsf(hit[1]-p[1])>.17f)return;
    float x=p[0]-a->origin[0],z=p[2]-a->origin[2];
    float ahead=x*a->x+z*a->z,drift=fabsf(x*a->z-z*a->x);
    int crossed=ahead>=a->lip+.10f && ahead<=a->lip+a->width+.65f &&
        drift<=1.1f && fabsf(hit[1]-a->y)<.32f;
    if(!crossed && f-a->at<59)return;
    if(bpg_trial)bot_log("routes: landing b=%d supported=%d advance=%.2f drift=%.2f frames=%u",
        i,crossed,ahead,drift,f-a->at);
    a->body=NULL;
}
static void bp_gap_jump(int i,BotDrive *d){
    static unsigned after[MAX_BOTS];
    unsigned f=H->frame;
    bp_gap_review(i,f);
    BPReact *b=bp_react+i;
    if(!bp_active || (i+f)%6 || f<after[i] || d->mode!=3 || !d->sprint || d->fwd<.95f ||
       !bp_can_rotate(i) || !g_nav || g_navBuilding || g_hold[i] || g_prone[i] || d->aimOn ||
       d->nact || g_inject[i].n || g_repVeh[i] || g_hideVeh[i] || bf_exiting(i) ||
       f<d->jumpUntil || f<d->sideUntil || f<d->backUntil || f<d->vaultUntil ||
       (b->lastJump && f-b->lastJump<220) || b->speed<4.8f || b->speed>7.5f ||
       (bpr_walk[i].active && f-bpr_walk[i].active<20))return;
    float p[3],yaw;char *so=player_soldier(H->bots[i]);
    if(!so || b->body!=so || player_vehicle(H->bots[i]) ||
       !safe_read(so+OFF_SOLDIER_POS,p,12) || !sane_pos(p) ||
       !safe_read(so+OFF_SOLDIER_YAW,&yaw,4) || !isfinite(yaw))return;
    float err=bp_angle(atan2f(d->tx-p[0],d->tz-p[2])-yaw);
    if(fabsf(err)>.3f || hypotf(d->tx-p[0],d->tz-p[2])<6)return;
    float x=sinf(yaw),z=cosf(yaw),hit[3],q[3];
    if(bp_gap_floor(p,x,z,1.32f,0,hit))return;
    if(!bp_gap_floor(p,x,z,.42f,0,hit) || fabsf(hit[1]-p[1])>.2f ||
       nav_is_water(g_nav,p[0],p[1],p[2]))return;
    float edge=bp_gap_floor(p,x,z,.84f,0,hit)?.84f:.42f,lip=0;
    for(int j=0;j<=5;j++){
        float t=1.65f+j*.28f;
        if(bp_gap_floor(p,x,z,t,0,q)){lip=t;break;}
    }
    if(lip==0 || nav_is_water(g_nav,q[0],q[1],q[2]))return;
    float width=0;
    for(int j=1;j<=8;j++){
        float t=lip+j*.42f;
        if(!bp_gap_floor(p,x,z,t,0,hit) || fabsf(hit[1]-q[1])>.2f)break;
        width=j*.42f;
    }
    float chance=bp_gap_chance(b->speed,edge,lip,width,q[1]-p[1],err);
    if(chance<.87f)return;
    float land=lip+width*.5f;
    for(int sign=-1;sign<=1;sign+=2){
        if(!bp_gap_floor(p,x,z,land,sign*.37f,hit) || fabsf(hit[1]-q[1])>.2f)return;
        for(int k=0;k<2;k++){
            float a[]={p[0]+sign*.28f*z,p[1]+(k?1.75f:.25f),p[2]-sign*.28f*x};
            float end[]={a[0]+land*x,a[1]+q[1]-p[1],a[2]+land*z};
            float mid[]={a[0]+land*.5f*x,a[1]+(k?.73f:.34f),a[2]+land*.5f*z};
            if(!bf_line_open(a,mid) || !bf_line_open(mid,end))return;
        }
    }
    float center[]={p[0]+land*x,q[1],p[2]+land*z};
    if(!nav_snap(g_nav,center[0],center[1],center[2],hit) || bp_metres(center,hit)>1.35f ||
       !bpz_progress(p,hit,d->tx,d->tz))return;
    d->jumpStart=f;d->jumpUntil=f+5;b->lastJump=f;b->stepUntil=0;
    bp_hand[i].jumped=1;bp_hand[i].jump_at=GetTickCount();
    after[i]=f+330;
    if(bpg_trial)bp_gap_attempt[i]=(BPGapAttempt){so,f,g_nav->serial,
        {p[0],p[1],p[2]},x,z,lip,width,q[1]};
    if(bpg_trial)bot_log("routes: gap b=%d width=%.2f score=%.3f",i,lip-edge,chance);
}
