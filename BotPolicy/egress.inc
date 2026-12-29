/* Local recovery owns steering only. Orders, combat and the deployment
   destination stay with the main game. Queue immutable jobs in the same
   pool as the regular path and squad planners. */
#include "egress_corner.inc"
static BPLState bpl_state[MAX_BOTS];
#include "wall_pass_host.inc"
static void bpt_record(void){
    for(int j=0;j<H->botCount;j++){
        BPTeam *s=bp_team+j;
        bpt_sample(bpt_tracks+j,s->mobile && !g_gliding[j]?s->body:NULL,s->team,
                   g_nav->serial,H->frame,s->position);
    }
}
static int bpt_link(const float *p,const float *q){
    return bpl_range(p,q)<=3.8f && bf_floor_link(p,q) && nav_segment_clear(nav_ray,p,q);
}
static int bpt_try(int i,BPLState *a,const float *p,const float *goal,unsigned f){
#ifndef BP_ROUTE_TRIAL
    return 0;
#else
    static unsigned spent;
    if(spent==f || f<a->retryTrack)return 0;
    spent=f;
    BPTExit best={0};
    for(int j=0;j<H->botCount;j++)if(j!=i && bp_team[j].mobile &&
        bpt_tracks[j].body==bp_team[j].body)
        bpt_consider(&best,bpt_tracks+j,bp_team[i].team,a->serial,f,p,goal);
    if(!best.n || !bpt_link(p,best.p[0]))return 0;
    memcpy(a->path,best.p,best.n*sizeof best.p[0]);
    a->n=best.n;a->observed=1;a->checked=0;a->retryTrack=f+600;
    return 1;
#endif
}
typedef struct {unsigned at,serial;int team;float from[3],to[3];} BPLPass;
static BPLPass bpl_passes[48];
static unsigned bpl_pass;
static int bp_jump_lane(int,BotDrive *,const float *,float,int);
/* Compare actual displacement with the requested movement axes over
   short, uninterrupted windows. Only enabled in unattended trials. */
typedef struct {char *life;unsigned last;int n;float p[3],fx,fz,sx,sz;} BPLProbe;
static BPLProbe bpl_probes[MAX_BOTS];
static void bpl_motion(int i,char *so,const float *p,BotDrive *d,float yaw,float tangent){
    if(!bpg_trial)return;
    BPLProbe *a=bpl_probes+i;
    if(a->last+1!=H->frame || a->life!=so)a->n=0;
    if(a->n==12){
        float dx=p[0]-a->p[0],dz=p[2]-a->p[2];
        if(hypotf(dx,dz)<2.5f)
            bot_log("egress: axes %.3f %.3f %.3f %.3f %.3f %.3f",a->fx/12,a->fz/12,a->sx/12,a->sz/12,dx,dz);
        a->n=0;
    }
    if(!a->n){*a=(BPLProbe){.life=so};memcpy(a->p,p,12);}
    a->last=H->frame;a->n++;
    a->fx+=d->fwd*sinf(yaw);a->fz+=d->fwd*cosf(yaw);
    a->sx+=tangent*cosf(yaw);a->sz-=tangent*sinf(yaw);
}
static void bpl_finish(int i,BPLState *a,unsigned f,const float *p,int ok){
    if(!ok){
        if(bpg_trial)bot_log("egress: stall b=%d k=%d/%d p=%.1f,%.1f,%.1f w=%.1f,%.1f,%.1f clear=%d",
            i,a->k,a->n,p[0],p[1],p[2],a->point[0],a->point[1],a->point[2],
            nav_segment_clear(nav_ray,p,a->point));
        /* Penalize the actual obstruction, not a distant waypoint behind it. */
        float t=fminf(1,2.5f/fmaxf(.01f,bpl_range(p,a->point)));
        for(int j=0;j<3;j++)a->failed[j]=p[j]+t*(a->point[j]-p[j]);
        a->failedAt=f;
        bpn_note_jam(i,p);
    }else{
        BPLPass *r=bpl_passes+(bpl_pass++%48);
        r->at=f;r->serial=a->serial;r->team=bp_team[i].team;
        memcpy(r->from,a->origin,12);memcpy(r->to,p,12);
    }
    bot_log("egress: end b=%d reached=%d advance=%.1f dy=%.1f",i,ok,
        bpl_range(a->origin,p),p[1]-a->origin[1]);
    a->after=f+(ok?210:60);a->trail.n=a->n=0;
    g_pathN[i]=g_pathAt[i]=0;
}
static int bpl_edge(int u,int v){
    for(int d=0;d<8;d++)if(bpn_next(&bpn_map,u,d)==v)
        return nav_step_node(g_nav,u,d)==v || bpo_validate(u,v);
    return 0;
}
static int bpl_steer(int i,char *so,BotDrive *d,const float *p,float *x,float *z){
    BPLState *a=bpl_state+i;
    unsigned f=H->frame;
    if(!bpn_ready() || !bp_active || d->mode!=3 || d->manual || d->enemy || d->nact ||
       g_hold[i] || g_reviving[i] || g_giveOn[i] || g_placeAt[i] || g_repVeh[i] ||
       g_boardUntil[i] || g_aimPtOn[i] || g_gliding[i] || g_inCover[i] || !so ||
       !bp_team[i].mobile || bp_team[i].body!=so){
        a->n=a->published=a->trail.n=0;return 0;
    }
    if(a->life!=so || a->serial!=g_nav->serial || f-a->seen>30)
        *a=(BPLState){.life=so,.serial=g_nav->serial};
    a->seen=f;
    if(bpw_walk[i].plan.n && bpw_walk[i].life==so && f-bpw_walk[i].seen<=6)return 0;
    if(f<d->vaultUntil || f<d->backUntil || f<d->sideUntil)return 0;
    if(f>=d->jumpUntil && !g_prone[i] && !g_rocketVeh[i] &&
       (!g_hitAt[i] || f-g_hitAt[i]>70) &&
       bpl_metro_bends(a,g_nav,f,p,d->tx,d->tz,x,z)){
        /* A pending loop exit can send the soldier back to the same
           obstruction. Retire it without modifying the worker's task. */
        a->n=a->published=a->trail.n=0;
        bf_exit[i].until=0;
        return 1;
    }
    if(f<a->after)return 0;
    BPNSlot *slot=bpn_exits+i;
    if(a->published){
        BPNTask *task=&slot->task;
        if(InterlockedCompareExchange(&task->state,0,0)!=2)return 0;
        InterlockedExchange(&task->state,0);
        unsigned sent=a->published;a->published=0;
        BPLQuery *q=&task->exit;
        if(task->at!=sent || !bpn_fresh(slot,so,p,12) || task->result<2 ||
           q->n>BPL_STEPS+1 || player_vehicle(H->bots[i])){a->after=f+80;return 0;}
        for(int k=1;k<q->n;k++)if(!bpl_edge(q->path[k-1],q->path[k])){a->after=f+65;return 0;}
        a->observed=0;
        /* Keep each tread through a floor change. A clear ray across a
           stairwell says nothing about support under the straight line. */
        if(bpt_try(i,a,p,q->goal,f)){
            if(bpg_trial)bot_log("egress: observed b=%d steps=%d",i,a->n);
        }else if(bpl_layered(&bpn_map,q,p[1])){
            a->n=q->n;
            for(int k=0;k<q->n;k++)bpn_pos(&bpn_map,q->path[k],a->path[k]);
        }else a->n=bp_nav_smooth(g_nav,bpn_path_ray(),p[0],p[1],p[2],q->path,q->n,
                                 a->path[0],2*(BPL_STEPS+1),~0ULL);
        if(a->n<1){a->n=0;a->after=f+65;return 0;}
        a->k=0;a->best=1000;a->repairs=a->probe=a->hop=a->look=0;
        memcpy(a->origin,p,12);memcpy(a->dest,a->path[a->n-1],12);
        a->advanced=f;a->until=f+fminf(1060,180+24*(a->observed?a->n:q->n));
        bf_exit[i].until=0;
        bot_log("egress: start b=%d peers=%d steps=%d rise=%.1f",i,q->peers,a->n,a->dest[1]-p[1]);
    }
    if(a->n){
        for(;a->k<a->n;a->k++){
            memcpy(a->point,a->path[a->k],12);
            float r=bpl_range(p,a->point),dy=fabsf(a->point[1]-p[1]);
            int last=a->k+1==a->n;
            if(a->observed && a->checked!=a->k){
                if(r<.55f && dy<.65f){a->advanced=f;a->best=1000;continue;}
                if(!bpt_link(p,a->point)){
                    /* Leave the loop history intact so the next query
                       can immediately use the regular route search. */
                    a->n=0;g_pathAt[i]=0;return 0;
                }
                a->checked=a->k;
            }
            if(!last && r<3.2f && dy<1 && f>=a->look){
                a->look=f+10;
                float *q=a->path[a->k+1];
                /* Rejoin the next leg as soon as both shoulders fit.
                   Check support so this cannot shortcut across a pit. */
                if(fabsf(q[1]-p[1])<.8f && fabsf(q[1]-a->point[1])<.8f &&
                   bpl_range(p,q)<=4.5f && bf_floor_link(p,q) &&
                   nav_segment_clear(bpn_path_ray(),p,q)){
                    a->advanced=f;a->best=1000;continue;
                }
            }
            int bend=!last && r>.54f && r<=1.32f &&
                     !nav_segment_clear(bpn_path_ray(),p,a->path[a->k+1]);
            if(r>(a->observed?.55f:last?2.f:1.32f) || dy>(a->observed?.65f:1.15f) || bend){
                if(r+dy+.55f<a->best){a->best=r+dy;a->advanced=f;}
                if(f>a->until || f-a->advanced>144 || r>55 || dy>8){
                    bpl_finish(i,a,f,p,0);return 0;
                }
                if(f-a->advanced>=27 && f>=a->probe){
                    a->probe=f+15;
                    if(!last && r<1.55f && p[1]-a->point[1]>.85f &&
                       bpl_descent(p,a->path[a->k+1])){
                        if(bpg_trial)bot_log("egress: descent b=%d",i);
                        a->advanced=f;a->best=1000;continue;
                    }
                    if(!a->hop && r>1.3f && dy<.7f && !g_prone[i] &&
                       bp_jump_lane(i,d,p,atan2f(a->point[0]-p[0],a->point[2]-p[2]),1)){
                        a->hop=1;a->probe=f+42;
                    }else if(!a->observed && a->repairs<2 && bpl_bridge(i,a,p,f)){
                        a->advanced=f;a->best=1000;a->repairs++;
                        a->k--;continue;
                    }
                }
                *x=a->point[0];*z=a->point[2];return 1;
            }
            a->advanced=f;a->best=1000;
        }
        bpl_finish(i,a,f,p,1);return 0;
    }
    if(f-a->sample<15)return 0;
    if(f-a->sample>45)a->trail.n=0;
    a->sample=f;
    if(!sane_pos(p) || player_vehicle(H->bots[i])){
        a->trail.n=0;return 0;
    }
    const float *target=g_pathK[i]>=0 && g_pathK[i]<g_pathN[i]?g_path[i]+3*g_pathK[i]:NULL;
    if(bpn_watch(bpn_watchers+i,so,f,p,target)){
        g_pathAt[i]=0;
        if(bpg_trial)bot_log("egress: retry floor b=%d",i);
    }
    if(hypotf(d->tx-p[0],d->tz-p[2])<4 && (!isfinite(g_driveTy[i]) || fabsf(g_driveTy[i]-p[1])<1.8f)){
        a->trail.n=0;return 0;
    }
    int count=0;
    for(int j=0;j<H->botCount;j++)if(i!=j && bp_team[j].mobile &&
        bp_team[j].team==bp_team[i].team && bp_metres(p,bp_team[j].position)<6)count++;
    int loop=bpl_loop(&a->trail,p,count>=2);
    int pinned=!loop && target && !g_prone[i] && f>=d->jumpUntil &&
        (!g_hitAt[i] || f-g_hitAt[i]>=180) &&
        (bpl_pinned(&a->trail,p,target,d->tx,d->tz) ||
         (g_pathK[i]+1<g_pathN[i] && g_pathN[i]<=BOT_PATH_MAX &&
          bpl_stair_pin(&a->trail,p,target,d->tx,d->tz))) &&
        !strcmp(g_nav->level,"XP0_Metro_ConquestLarge0");
    if((!loop && !pinned) || InterlockedCompareExchange(&slot->task.state,0,0)==1)return 0;
    int root=nav_nearest_node(g_nav,p[0],p[1],p[2]);
    if(root<0 || fabsf(bpn_map.v[root].y-p[1])>1.6f)return 0;
    bpn_note_jam(i,p);
    BPLQuery *q=&slot->task.exit;
    *q=(BPLQuery){.root=root,.seed=i%8,.trail=a->trail,.goal={d->tx,p[1],d->tz}};
    q->transition=bpn_recent(bpn_watchers+i,so,f);
    int flag=bp_strategy_goal(bp_team[i].team,bp_team[i].squad);
    if(flag>=0)q->goal[1]=bp_flags[flag].pos[1];
    else if(isfinite(g_driveTy[i]))q->goal[1]=g_driveTy[i];
    if(fabsf(q->goal[1]-p[1])<1.8f){
        float nearest=120;
        for(int k=0;k<g_flagN && k<32;k++)if(bp_flags[k].valid){
            float dist=bpl_range(p,bp_flags[k].pos);
            if(dist<nearest){nearest=dist;q->goal[1]=bp_flags[k].pos[1];}
        }
    }
    if(pinned){
        q->avoid=1;memcpy(q->failed,target,12);
#ifdef BP_NAV_RECORD
        bot_log("navigation: pinned b=%d tick=%u",i,f);
#endif
    }else if(a->failedAt && f-a->failedAt<960){q->avoid=1;memcpy(q->failed,a->failed,12);}
    for(unsigned k=0;k<48 && q->successes<4;k++){
        BPLPass *r=bpl_passes+(bpl_pass+47-k)%48;
        if(r->serial!=a->serial || r->team!=bp_team[i].team || f-r->at>1350 ||
           fabsf(r->from[1]-p[1])>1.5f || bpl_range(r->from,p)>9)continue;
        memcpy(q->proven[q->successes++],r->to,12);
    }
    for(int j=0;j<H->botCount && q->peers<BPL_PEERS;j++){
        if(i==j || !bp_team[j].mobile || bp_team[j].team!=bp_team[i].team)continue;
        BPLState *other=bpl_state+j;
        if(other->n && other->serial==a->serial && f-other->seen<15 && bp_metres(p,other->origin)<16)
            memcpy(q->crowd[q->peers++],other->dest,12);
        if(q->peers<BPL_PEERS && bp_metres(p,bp_team[j].position)<15)
            memcpy(q->crowd[q->peers++],bp_team[j].position,12);
    }
    memcpy(slot->origin,p,12);slot->life=so;
    a->published=f;bpn_post(&slot->task,2);
    return 0;
}
