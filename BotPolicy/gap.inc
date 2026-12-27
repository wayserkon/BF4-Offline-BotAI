#include "gap.h"
/* An optional shortcut across a real break in the floor. Require a dry
   take-off and landing, shoulder room along the arc and an onward route. */
static int bp_gap_floor(const float *p,float x,float z,float dist,float side,float *out){
    float a[]={p[0]+x*dist+z*side,p[1]+.56f,p[2]+z*dist-x*side},b[]={a[0],a[1]-2,a[2]};
    float normal[3];
    return ray_hit(a,b,out,normal)>0 && normal[1]>.78f && sane_pos(out);
}
#include "gap_scan.h"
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
    static struct {char *body;unsigned until;float yaw,tx,tz;} approach[MAX_BOTS];
    unsigned f=H->frame;
    bp_gap_review(i,f);
    BPReact *b=bp_react+i;
    int guided=approach[i].body && f<approach[i].until;
    if(!bp_active || (!guided && (i+f)%6) || f<after[i] || d->mode!=3 || !d->sprint || d->fwd<.95f ||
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
    float x=sinf(yaw),z=cosf(yaw),ground[3];
    BPGapLine line;
    if(guided && (approach[i].body!=so || hypotf(d->tx-approach[i].tx,d->tz-approach[i].tz)>3)){
        approach[i].until=0;return;
    }
    if(!bp_gap_scan(p,yaw,err,b->speed,d->tx,d->tz,&line)){
        if(!guided){
            /* Preview the next stride only when there is a break ahead. */
            if(bp_gap_floor(p,x,z,2.10f,0,ground) ||
               !bp_gap_floor(p,x,z,.78f,0,ground) || fabsf(ground[1]-p[1])>.15f)return;
            float best=0,chosen=0;
            for(int j=-1;j<=1;j++){
                float a=yaw+.14f*j;
                BPGapLine option;
                if(!bp_gap_scan(ground,a,err-.14f*j,b->speed,d->tx,d->tz,&option))continue;
                float score=option.chance-.09f*fabsf(err-.14f*j);
                if(score>best){best=score;chosen=a;}
            }
            if(!best)return;
            approach[i].body=so;approach[i].until=f+11;
            approach[i].yaw=chosen;approach[i].tx=d->tx;approach[i].tz=d->tz;
        }
        float angle=bp_angle(approach[i].yaw-yaw);
        if(fabsf(angle)<.24f)d->turn=TURN_SIGN*angle*1.8f;
        return;
    }
    approach[i].until=0;
    d->jumpStart=f;d->jumpUntil=f+5;b->lastJump=f;b->stepUntil=0;
    bp_hand[i].jumped=1;bp_hand[i].jump_at=GetTickCount();
    after[i]=f+330;
    if(bpg_trial)bp_gap_attempt[i]=(BPGapAttempt){so,f,g_nav->serial,
        {p[0],p[1],p[2]},x,z,line.lip,line.width,line.height};
    if(bpg_trial)bot_log("routes: gap b=%d width=%.2f score=%.3f deep=%d preview=%d",i,line.lip-line.edge,line.chance,line.deep,guided);
}
