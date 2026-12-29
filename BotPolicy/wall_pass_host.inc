#include "wall_pass.inc"
#include "lip.h"
typedef struct {
    char *life;
    unsigned serial,seen,sample,retry,advance,stepAt;
    float anchor[3],best;
    BPWPath plan;
    unsigned pending;
    BPWSearch search;
} BPWWalk;
static BPWWalk bpw_walk[MAX_BOTS];
static BPWProgress bpw_progress[MAX_BOTS];
static int bpw_off_grid(int i,const float *p){
    BPTTrack *t=bpt_tracks+i;
    if(!bpn_ready() || t->serial!=g_nav->serial || t->body!=bp_team[i].body ||
       t->n<9 || H->frame-t->last>=15 || bpw_mapped(&bpn_map,p))return 0;
    for(int k=t->n-9;k<t->n;k++){
        const float *q=t->p[k];
        if(fabsf(q[1]-p[1])>.65f || bpl_range(q,p)>4.5f || bpw_mapped(&bpn_map,q))return 0;
    }
    return 1;
}
/* The native stuck timer resets on small forward input even when a
   soldier has been pushing sideways for several seconds. Give a short
   verified step precedence over an idle glance, never over an action. */
static void bpw_release(int i,BotDrive *d){
    BPWProgress *s=bpw_progress+i;
    unsigned f=H->frame;
    if(!bp_active || !g_nav || g_navBuilding || d->mode!=3 || d->manual || d->enemy ||
       d->nact || g_hold[i] || g_reviving[i] || g_giveOn[i] || g_gliding[i] || g_inCover[i] ||
       g_boardUntil[i] || g_repVeh[i] || g_rocketVeh[i] || g_placeAt[i] || g_aimPtOn[i]>1 ||
       !bp_team[i].mobile){
        s->life=NULL;return;
    }
    char *so=bp_team[i].body;
    const float *p=bp_team[i].position;
    if(!so || !sane_pos(p) || hypotf(d->tx-p[0],d->tz-p[2])<4.5f){s->life=NULL;return;}
    /* Keep measuring across failed attempts. Only shorten the tail of
       repeated sidesteps off the grid, never a jump or vault. */
    int stalled=bpw_stalled(s,so,p,f);
    if(bpw_yield_side(f,d->sideUntil,s->since,d->stuckN) &&
       bpw_no_path(g_nav->level,g_pathN[i]) && !g_aimPtOn[i] &&
       f>=d->vaultUntil && f>=d->jumpUntil && f>=d->backUntil && !bf_exiting(i) &&
       bpn_ready() && !bpw_mapped(&bpn_map,p) && !player_vehicle(H->bots[i])){
        d->sideUntil=f;d->progAt=f;
#ifdef BP_NAV_RECORD
        bot_log("navigation: yield b=%d tick=%u failures=%d",i,f,d->stuckN);
#endif
    }
    if(f<d->vaultUntil || f<d->jumpUntil || f<d->sideUntil || f<d->backUntil ||
       bpw_walk[i].plan.n || bf_exiting(i)){
        if(!bpt_enabled && (!bpw_no_path(g_nav->level,g_pathN[i]) || d->stuckN<1))s->life=NULL;
        s->until=0;return;
    }
    if(bpw_walk[i].life==so && bpw_walk[i].pending && bpw_walk[i].search.rejoin &&
       bpw_walk[i].search.exits>1 && f-bpw_walk[i].seen<=6)return;
    if(!stalled && f>=s->until)return;
    float yaw,actual[3];
    if(player_soldier(H->bots[i])!=so || player_vehicle(H->bots[i]) ||
       !safe_read(so+OFF_SOLDIER_POS,actual,12) || !sane_pos(actual) ||
       !safe_read(so+OFF_SOLDIER_YAW,&yaw,4) || !isfinite(yaw)){s->life=NULL;return;}
    if(f>=s->until){
        static unsigned spent;
        if(spent==f || bpl_range(actual,p)>.65f)return;
        spent=f;s->retry=f+78;
        float angle=atan2f(d->tx-actual[0],d->tz-actual[2]);
        int found=0;
        for(int j=0;j<8;j++){
            float t=angle+((j+3*s->attempt)&7)*.78539816f;
            if(!bpl_step(actual,actual[0]+2.45f*sinf(t),actual[2]+2.45f*cosf(t),s->target))continue;
            found=1;break;
        }
        s->attempt++;
        if(bpg_trial)bot_log("wallpass: immobile b=%d found=%d aim=%d wait=%u at=%.1f,%.1f,%.1f",
            i,found,g_aimPtOn[i],f-s->since,actual[0],actual[1],actual[2]);
        g_pathN[i]=g_pathAt[i]=0;
        if(!found)return;
        s->until=f+60;
        if(g_aimPtOn[i]==1)g_aimPtOn[i]=d->aimOn=0;
    }
    float dx=s->target[0]-actual[0],dz=s->target[2]-actual[2],len=hypotf(dx,dz);
    if(!(len>.49f && len<3.5f) || fabsf(actual[1]-s->target[1])>1.2f){
        s->until=0;g_pathN[i]=g_pathAt[i]=0;return;
    }
    d->fwd=(dx*sinf(yaw)+dz*cosf(yaw))/len;
    d->strafe=bp_strafe_input((dx*cosf(yaw)-dz*sinf(yaw))/len);
    float err=remainderf(atan2f(dx,dz)-yaw,6.2831853f);
    d->turn=fmaxf(-1,fminf(1,TURN_SIGN*err*.52f));d->sprint=0;
}
static int bpw_follow(BPWWalk *a,const float *p,float *x,float *z){
    BPWPath *r=&a->plan;
    unsigned f=H->frame;
    while(r->k<r->n){
        float *q=r->path[r->k];
        int last=r->k+1==r->n;
        float d=bpl_range(p,q);
        if(d<(last?.68f:.44f) && fabsf(p[1]-q[1])<.85f){
            if(!last && !bf_floor_link(p,r->path[r->k+1])){
                if(d>.14f){*x=q[0];*z=q[2];break;}
                return 0;
            }
            r->k++;a->best=100;a->advance=f;
            if(last)return 2;
            continue;
        }
        if(d>5 || fabsf(q[1]-p[1])>1.65f)return 0;
        if(d+.27f<a->best){a->best=d;a->advance=f;}
        *x=q[0];*z=q[2];break;
    }
    return f-a->advance<=48;
}
static int bpw_pass(int i,char *so,BotDrive *d,const float *p,float *x,float *z){
    BPWWalk *a=bpw_walk+i;
    unsigned f=H->frame;
    if(!bp_active || !g_nav || g_navBuilding || !so || !sane_pos(p) || d->mode!=3 ||
       d->enemy || d->manual || d->nact || g_hold[i] || g_gliding[i] || g_inCover[i] ||
       g_giveOn[i] || g_placeAt[i] || g_boardUntil[i] || g_reviving[i] || g_repVeh[i] ||
       g_aimPtOn[i] || f<d->vaultUntil || f<d->sideUntil || f<d->backUntil ||
       f<d->jumpUntil || bf_exiting(i) || hypotf(p[0]-d->tx,p[2]-d->tz)<4){
        a->life=NULL;return 0;
    }
    if(a->life!=so || a->serial!=g_nav->serial || f-a->seen>6){
        *a=(BPWWalk){.life=so,.serial=g_nav->serial,.seen=f,.sample=f};
        memcpy(a->anchor,p,12);return 0;
    }
    a->seen=f;
    if(a->plan.n){
        int status=bpw_follow(a,p,x,z);
        if(status==1)return 1;
        if(bpg_trial)bot_log("wallpass: end b=%d reached=%d step=%d/%d",i,status==2,a->plan.k,a->plan.n);
        a->plan.n=0;a->retry=f+45;
        g_pathN[i]=g_pathAt[i]=0;
        memcpy(a->anchor,p,12);a->sample=f;
        return 0;
    }
    static unsigned spent;
    /* Allow an isolated soldier to walk back out of a cul-de-sac. Only
       search when no route exists and the nearest floor has no dry exit.
       Share the normal wall-search budget, including its per-frame cap. */
    BPWProgress *st=bpw_progress+i;
    if(f!=spent && !a->pending && f>=a->retry && st->life==so && f-st->seen<=8 &&
       f-st->since>=126 && d->stuckN>=2 && f>=st->until &&
       bpw_no_path(g_nav->level,g_pathN[i]) && bpn_ready() &&
       !bpw_mapped(&bpn_map,p) && !bpr_guided(i,so,p) && !player_vehicle(H->bots[i])){
        float dx=d->tx-p[0],dz=d->tz-p[2],len=hypotf(dx,dz);
        if(len>4 && isfinite(len)){
            spent=f;a->retry=f+110;a->pending=f;
            /* Align probes with the dominant axis in narrow corridors. */
            if(fabsf(dx)<.45f*fabsf(dz))dx=0;
            if(fabsf(dz)<.45f*fabsf(dx))dz=0;
            len=hypotf(dx,dz);
            bpw_begin(&a->search,p,dx/len,dz/len,0,i&1?1:-1);
            a->search.rejoin=&bpn_map;a->search.live=0;a->search.exits=2;
        }
    }
#ifdef BP_ROUTE_TRIAL
    if(!a->pending && f>=a->retry && f!=spent && (f+i)%15==0 && bpw_off_grid(i,p)){
        float dx=d->tx-p[0],dz=d->tz-p[2],len=hypotf(dx,dz);
        if(len>4 && !player_vehicle(H->bots[i])){
            spent=f;a->retry=f+90;a->pending=f;
            bpw_begin(&a->search,p,dx/len,dz/len,0,i&1?1:-1);
            a->search.rejoin=&bpn_map;a->search.live=0;
        }
    }
#endif
    if(!(a->pending && a->search.rejoin) &&
       (bpl_range(a->anchor,p)>.52f || fabsf(p[1]-a->anchor[1])>.5f)){
        memcpy(a->anchor,p,12);a->sample=f;return 0;
    }
    if(a->pending){
        static unsigned at;
        static int remaining;
        BPWSearch *s=&a->search;
        if((s->rejoin && s->exits>1 && (g_pathN[i] || !bpn_ready() || bpw_mapped(&bpn_map,p))) ||
           f-a->pending>55 || bpl_range(p,s->cell[0].p)>.76f || fabsf(p[1]-s->cell[0].p[1])>.65f ||
           (!s->rejoin && bpr_guided(i,so,p))){
            a->pending=0;return 0;
        }
        if(at!=f){at=f;remaining=12;}
        if(!remaining)return 0;
        remaining-=4;
        int result=bpw_search(s,&a->plan,4);
        if(!result)return 0;
        a->pending=0;
        if(bpg_trial)bot_log("wallpass: search b=%d found=%d cells=%d at=%.1f,%.1f,%.1f",
            i,result>0,s->n,p[0],p[1],p[2]);
        if(result<0 || !bf_floor_link(p,a->plan.path[0])){
            a->plan.n=0;a->retry=f+90;return 0;
        }
        goto commit;
    }
    /* The ordinary timer may start while still falling. Start the short
       priority window only on the lower floor. A failed vault must still
       give way to a walking detour even if the soldier keeps shuffling. */
    if(bp_lip_riser(p,d->tx,d->tz) && bpn_metro_grid(g_nav)){
        if(!a->stepAt)a->stepAt=f;
        if(f-a->stepAt<39)return 0;
    }else a->stepAt=0;
    if(f-a->sample<23 || f<a->retry || f==spent)return 0;
    if(bpr_guided(i,so,p)){a->retry=f+25;return 0;}
    float dx=*x-p[0],dz=*z-p[2],len=hypotf(dx,dz);
    if(!(len>.32f) || !isfinite(len) || player_vehicle(H->bots[i]))return 0;
    a->retry=f+26;
    dx/=len;dz/=len;
    float dist=fminf(len+.24f,1.82f);
    float eye[]={p[0],p[1]+1.17f,p[2]},to[]={p[0]+dist*dx,eye[1],p[2]+dist*dz};
    float hit[3],normal[3];
    int mask=g_rayMask,flags=g_rayFlags;
    g_rayMask=0xffff;g_rayFlags=0x34;
    int wall=ray_hit(eye,to,hit,normal);
    g_rayMask=mask;g_rayFlags=flags;
    if(wall<=0 || !sane_pos(hit) || !(fabsf(normal[1])<.42f))return 0;
    float l=hypotf(normal[0],normal[2]);
    if(!(l>.5f && l<1.5f))return 0;
    float nx=normal[0]/l,nz=normal[2]/l;
    if(nx*dx+nz*dz<0){nx=-nx;nz=-nz;}
    float gap=(hit[0]-p[0])*nx+(hit[2]-p[2])*nz;
    if(!(gap>.04f && gap<1.8f))return 0;
    spent=f;
    float preference=(d->tx-p[0])*nz-(d->tz-p[2])*nx;
    int first=fabsf(preference)<1.5f?(i&1?1:-1):(preference>0?1:-1);
    a->search.rejoin=NULL;
    if(!bpw_find(&a->plan,p,nx,nz,gap,first)){
        if(bpg_trial)bot_log("wallpass: miss b=%d at=%.1f,%.1f,%.1f normal=%.2f,%.2f",i,p[0],p[1],p[2],nx,nz);
        bpw_begin(&a->search,p,nx,nz,gap,first);
        a->pending=f;return 0;
    }
commit:
#ifdef BP_NAV_RECORD
    if(a->search.rejoin && a->search.exits>1)
        bot_log("navigation: reconnect b=%d tick=%u at=%.2f,%.2f,%.2f steps=%d",i,f,p[0],p[1],p[2],a->plan.n);
#endif
    if(bpg_trial)bot_log("wallpass: start b=%d at=%.1f,%.1f,%.1f steps=%d",i,p[0],p[1],p[2],a->plan.n);
    a->advance=f;a->best=100;
    bpl_state[i].n=bpl_state[i].published=bpl_state[i].trail.n=0;
    bpl_state[i].after=f+150;
    bf_exit[i].next=f+240;
    *x=a->plan.path[0][0];*z=a->plan.path[0][2];return 1;
}
