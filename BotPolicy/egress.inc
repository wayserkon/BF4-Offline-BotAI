/* Local recovery owns steering only. Orders, combat and the deployment
   destination stay with the main game. Queue immutable jobs in the same
   pool as the regular path and squad planners. */
typedef struct {
    char *life;
    unsigned serial,sample,seen,after,until,advanced,failedAt,published;
    int n,k;
    unsigned dodge,probe;
    float side[3];
    float path[2*(BPL_STEPS+1)][3];
    float failed[3],dest[3],origin[3],point[3],best;
    BPLTrail trail;
} BPLState;
static BPLState bpl_state[MAX_BOTS];
typedef struct {unsigned at,serial;int team;float from[3],to[3];} BPLPass;
static BPLPass bpl_passes[48];
static unsigned bpl_pass;
static void bpl_finish(int i,BPLState *a,unsigned f,const float *p,int ok){
    if(!ok){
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
    if(f<a->after || f<d->vaultUntil || f<d->backUntil || f<d->sideUntil)return 0;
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
        /* Keep each tread through a floor change. A clear ray across a
           stairwell says nothing about support under the straight line. */
        if(fabsf(bpn_map.v[q->path[q->n-1]].y-p[1])>1.75f){
            a->n=q->n;
            for(int k=0;k<q->n;k++)bpn_pos(&bpn_map,q->path[k],a->path[k]);
        }else a->n=bp_nav_smooth(g_nav,nav_ray,p[0],p[1],p[2],q->path,q->n,
                                 a->path[0],2*(BPL_STEPS+1),~0ULL);
        if(a->n<1){a->n=0;a->after=f+65;return 0;}
        a->k=0;a->best=1000;a->dodge=0;
        memcpy(a->origin,p,12);memcpy(a->dest,a->path[a->n-1],12);
        a->advanced=f;a->until=f+fminf(1060,180+24*q->n);
        bf_exit[i].until=0;
        bot_log("egress: start b=%d peers=%d steps=%d rise=%.1f",i,q->peers,a->n,a->dest[1]-p[1]);
    }
    if(a->n){
        for(;a->k<a->n;a->k++){
            memcpy(a->point,a->path[a->k],12);
            float r=bpl_range(p,a->point),dy=fabsf(a->point[1]-p[1]);
            int last=a->k+1==a->n;
            int bend=!last && r>.54f && r<=1.32f &&
                     !nav_segment_clear(nav_ray,p,a->path[a->k+1]);
            if(r>(last?2.f:1.32f) || dy>1.15f || bend){
                if(r+dy+.55f<a->best){a->best=r+dy;a->advanced=f;}
                if(f>a->until || f-a->advanced>144 || r>55 || dy>8){
                    bpl_finish(i,a,f,p,0);return 0;
                }
                /* A 2 m nav cell can put a waypoint just inside a corner.
                   Try only physics-checked offsets with an onward exit. */
                if(f-a->advanced>=33 && f>=a->probe && r>.45f && dy<1.45f){
                    a->probe=f+58;
                    float dx=(a->point[0]-p[0])/r,dz=(a->point[2]-p[2])/r;
                    float q[]={p[0]+dx*2.4f,p[1],p[2]+dz*2.4f};
                    if(r<2.4f && a->k+1<a->n && bpl_range(p,a->path[a->k+1])<4 &&
                       bf_floor_link(p,a->path[a->k+1])){
                        a->advanced=f;a->best=1000;continue;
                    }
                    for(int j=0;j<2;j++){
                        float offset=(i+j)&1?1.18f:-1.18f;
                        float u[]={p[0]+.63f*dx+offset*dz,p[1]+.65f,p[2]+.63f*dz-offset*dx};
                        float v[]={u[0],p[1]-.75f,u[2]},hit[3],normal[3];
                        if(ray_hit(u,v,hit,normal)<=0 || normal[1]<.72f || !sane_pos(hit) ||
                           nav_is_water(g_nav,hit[0],hit[1],hit[2]) || !bf_floor_link(p,hit) ||
                           !bf_floor_link(hit,r>2.4f?q:a->point))continue;
                        memcpy(a->side,hit,12);a->dodge=f+26;break;
                    }
                }
                if(f<a->dodge && bp_metres(p,a->side)>.45f){
                    *x=a->side[0];*z=a->side[2];return 1;
                }
                *x=a->point[0];*z=a->point[2];return 1;
            }
            a->advanced=f;a->best=1000;a->dodge=0;
        }
        bpl_finish(i,a,f,p,1);return 0;
    }
    if(f-a->sample<15)return 0;
    if(f-a->sample>45)a->trail.n=0;
    a->sample=f;
    if(!sane_pos(p) || player_vehicle(H->bots[i]) ||
       (hypotf(d->tx-p[0],d->tz-p[2])<4 && (!isfinite(g_driveTy[i]) || fabsf(g_driveTy[i]-p[1])<1.8f))){
        a->trail.n=0;return 0;
    }
    int count=0;
    for(int j=0;j<H->botCount;j++)if(i!=j && bp_team[j].mobile &&
        bp_team[j].team==bp_team[i].team && bp_metres(p,bp_team[j].position)<6)count++;
    if(!bpl_loop(&a->trail,p,count>=2) || InterlockedCompareExchange(&slot->task.state,0,0)==1)return 0;
    int root=nav_nearest_node(g_nav,p[0],p[1],p[2]);
    if(root<0 || fabsf(bpn_map.v[root].y-p[1])>1.6f)return 0;
    bpn_note_jam(i,p);
    BPLQuery *q=&slot->task.exit;
    *q=(BPLQuery){.root=root,.seed=i%8,.trail=a->trail,.goal={d->tx,p[1],d->tz}};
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
    if(a->failedAt && f-a->failedAt<960){q->avoid=1;memcpy(q->failed,a->failed,12);}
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
