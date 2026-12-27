/* A short visibility fan for listening and holding a point. Cache both
   successes and failures. No target is acquired by looking down a lane. */
typedef struct {char *body;unsigned until;float goal,chosen,p[3];int ok,pose;} BPLane;
static int bp_open_bearing(int i,char *so,float want,int guard,float *out){
    static BPLane cache[3][MAX_BOTS];
    if((unsigned)guard>2)return 0;
    BPLane *c=&cache[guard][i];
    float p[3];unsigned f=H->frame;
    if(!so || !safe_read(so+OFF_SOLDIER_POS,p,12) || !sane_pos(p) ||
       !isfinite(want) || !rd64(EXE(RVA_RAYCASTER)))return 0;
    int pose=(int)rd32(so+OFF_SOLDIER_POSE);
    if(c->body==so && c->pose==pose && f<c->until && bp_metres(c->p,p)<1.2f &&
       fabsf(wrap_pi(c->goal-want))<.16f){*out=c->chosen;return c->ok;}
    *c=(BPLane){.body=so,.pose=pose,.goal=want,.until=f+(guard==2?9:guard?64:17)};
    memcpy(c->p,p,12);
    float h=p[1]+(pose==2?.43f:pose==1?1.05f:1.55f);
    for(int n=0;n<=(guard==2?0:guard?6:4);n++){
        float yaw=want+((n+1)/2)*.39f*((n+i)&1?1:-1);
        float x=sinf(yaw),z=cosf(yaw),r=guard==1?10.f:5.f;
        /* A wall can be closer than the old 35 cm origin offset. */
        float a[]={p[0],h,p[2]},b[]={p[0]+r*x,h,p[2]+r*z};
        if(ray_hit(a,b,NULL,NULL))continue;
        *out=c->chosen=yaw;c->ok=1;
        if(n && guard)bot_log("lane: redirect b=%d offset=%d",i,n);
        return 1;
    }
    return 0;
}
static void bp_guard_lane(int i,char *so,BotDrive *d,const float *pos){
    float *q=g_aimPt[i],dx=q[0]-pos[0],dz=q[2]-pos[2],yaw;
    unsigned f=H->frame;
    BPReact *b=bp_react+i;
    int risk=bp_since_hit(i)<110 || (b->dangerAt && f-b->dangerAt<120) ||
        (b->heard && f-b->heard<65) || (bp_team[i].reported && f-bp_team[i].reported<100);
    if(!risk && g_perchK[i]<0){
        /* No contact at the capture spot. Let the sector picker advance
           instead of aiming along a stale or random guard bearing. */
        g_aimPtOn[i]=d->aimOn=0;
        if(g_secUntil[i]>f+14)g_secUntil[i]=f+14;
        return;
    }
    int cover=bp_sheltered(i,pos,atan2f(dx,dz));
    unsigned cap=bp_since_hit(i)<90?22:cover?144+13*(i%7):48+5*(i%6);
    if(!b->guardAt || f-b->guardAt>=25){
        b->guardAt=f;
        BPEView view={.hp=soldier_health(so),.pressure=bp_since_hit(i)<90?1:.28f,
            .start=cover?.77f:0,.range=hypotf(dx,dz),.length=5,.progress=.54f,
            .wait=b->still?(f-b->still)/85.f:0,.target=.24f,.gap=.4f};
        float u[10];bpe_values(view,u);
        if(bpe_motion(u,15,bpe_roll(i,f))>=BPE_RUN)cap=cover?65:21;
    }
    if(g_secUntil[i]>f+cap)g_secUntil[i]=f+cap;
    if(!bp_open_bearing(i,so,atan2f(dx,dz),1,&yaw)){
        g_aimPtOn[i]=d->aimOn=0;d->turn=0;
        if(g_secUntil[i]>H->frame+150)g_secUntil[i]=H->frame+150;
        return;
    }
    float r=hypotf(dx,dz);
    if(r>4 && fabsf(wrap_pi(yaw-atan2f(dx,dz)))<.04f && g_perchK[i]>=0 &&
       can_see((float[]){pos[0],pos[1]+1.55f,pos[2]},q,r))return;
    q[0]=pos[0]+10*sinf(yaw);q[1]=pos[1]+1.4f;q[2]=pos[2]+10*cosf(yaw);
}
/* A small group may leave a secure point. An order persists across
   short gaps in reports. Leave at least two on site and limit arrivals. */
typedef struct {char *body,*flag;unsigned end,next;int dest,side;float goal[3];} BPShift;
static BPShift bp_shifts[MAX_BOTS];
/* Anonymous coarse route summaries for local review. Never feed player
   positions into steering, targeting or the training trajectories. */
static void bp_travel_sample(void){
    static char *body;
    static float last[3],travel,rise;
    static unsigned samples;
    if(H->frame%60 || GetEnvironmentVariableA("BF4_TRIAL_STOP",NULL,0))return;
    for(int i=0;i<bp_walk_count;i++){
        BPWalker *w=bp_walk+i;
        if(!w->body || bot_index(w->who)>=0 || !sane_pos(w->pos))continue;
        float dist=bp_metres(last,w->pos);
        if(body!=w->body || dist>14){
            body=w->body;samples=0;travel=rise=0;
        }else{
            travel+=dist;rise+=w->pos[1]-last[1];samples++;
        }
        memcpy(last,w->pos,12);
        if(samples>=10){
            int flag=-1;float best=65;
            for(int k=0;k<32;k++)if(bp_flags[k].valid){
                float d=bp_metres(last,bp_flags[k].pos);
                if(d<best){flag=k;best=d;}
            }
            bot_log("travel: sector=%d meters=%.0f elevation=%.0f",flag,travel,rise);
            samples=0;travel=rise=0;
        }
        return;
    }
    body=NULL;
}
static int bp_shift(int i,const float *p){
    BPTeam *s=bp_team+i;BPShift *r=bp_shifts+i;unsigned f=H->frame;
    int side=s->team;
    if(!s->mobile || side<1 || side>2 || !bp_can_rotate(i) || is_pilot_bot(i) ||
       !g_nav || g_navBuilding || bp_reinforce[i] || bp_rotate[i].phase ||
       soldier_health(s->body)<60 || (!s->front && (i/2)%4!=1))return 0;
    if(r->body!=s->body || r->side!=side)*r=(BPShift){.body=s->body,.side=side};
    int home=-1;
    for(int k=0;k<32;k++){
        BPFlag *a=bp_flags+k;
        if(!a->valid || bp_metres(a->pos,p)>24 || fabsf(a->pos[1]-p[1])>5)continue;
        if(a->state[side]!=BP_OWN || a->contact[side] || a->friends[side]<3){
            r->end=0;return 0;
        }
        home=k;
    }
    if(r->end && (f>=r->end || r->flag!=g_flag[r->dest] ||
       !bp_flags[r->dest].valid || bp_metres(p,r->goal)<6 ||
       bp_flags[r->dest].state[side]==BP_OWN)){r->end=0;r->next=f+360;return 0;}
    if(!r->end){
        if(home<0 || f<r->next || (f/15+i)%4)return 0;
        r->next=f+150;
        int best=-1;float cost=1e6f;
        for(int k=0;k<32;k++){
            BPFlag *a=bp_flags+k;
            if(!a->valid || k==home || a->state[side]==BP_OWN)continue;
            float d=bp_metres(a->pos,p);
            if(d>210 || d<32)continue;
            int incoming=0,leaving=0;
            for(int j=0;j<H->botCount;j++){
                BPShift *m=bp_shifts+j;
                if(m->end<=f || m->side!=side || bp_team[j].body!=m->body)continue;
                incoming+=m->dest==k;
                leaving+=bp_metres(bp_flags[home].pos,bp_team[j].position)<24;
            }
            if(incoming>=2 || bp_flags[home].friends[side]-leaving<=2)continue;
            float rank=d+18*incoming+4*a->friends[side]-55*a->contact[side]-
                (a->state[side]==BP_LOSING?60:0);
            if(rank<cost){best=k;cost=rank;}
        }
        if(best<0 || !bp_side_node(p,bp_flags[best].pos,r->goal))return 0;
        r->dest=best;r->flag=g_flag[best];r->end=f+1500;
        bot_log("lanes: rotate b=%d from=%d to=%d",i,home,best);
    }
    BotDrive *d=DRIVE(i);
    if(d->mode!=3 || hypotf(r->goal[0]-d->tx,r->goal[2]-d->tz)>4)g_pathN[i]=g_pathAt[i]=0;
    g_hold[i]=g_aimPtOn[i]=d->aimOn=0;g_perchK[i]=-1;
    d->on=1;d->mode=3;d->tx=r->goal[0];d->tz=r->goal[2];g_driveTy[i]=r->goal[1];
    g_stopNear[i]=2.f;return 1;
}
static int bp_perch_ok(int i,int k,int flag,const float *p){
    if(k<0 || flag<0 || flag>=16 || k>=g_perchN[flag] || !g_nav || g_navBuilding)return 0;
    float *q=g_perch[flag][k];
    if(!g_twoLab)return 1;
    int a=nav_node_label(g_nav,g_twoLab,p[0],p[1],p[2]);
    return a>0 && a==nav_node_label(g_nav,g_twoLab,q[0],q[1],q[2]);
}
/* Shared by run, dodge and offensive leap. Check actual travel direction. */
static int bp_jump_lane(int i,BotDrive *d,const float *p,float yaw,int urgent){
    unsigned f=H->frame;
    BPReact *b=bp_react+i;BPHandling *h=bp_hand+i;
    unsigned now=GetTickCount();
    if(f<d->jumpUntil || (b->lastJump && f-b->lastJump<(urgent?122:335)) ||
       (h->jumped && now-h->jump_at<(urgent?2020:5600)))return 0;
    float x=sinf(yaw),z=cosf(yaw);
    for(int k=1;k<=2;k++){
        float a[]={p[0],p[1]+1.16f*k,p[2]},t[]={p[0]+4*x,a[1],p[2]+4*z};
        if(ray_hit(a,t,NULL,NULL))return 0;
        float up[]={p[0]+2*k*x,p[1]+2.3f,p[2]+2*k*z},low[]={up[0],p[1]-.7f,up[2]};
        float hit[3],normal[3],land[3];
        if(!ray_hit(up,low,hit,normal) || normal[1]<.78f || fabsf(hit[1]-p[1])>.52f ||
           !nav_snap(g_nav,hit[0],hit[1],hit[2],land) || bp_metres(hit,land)>.95f)return 0;
    }
    d->jumpStart=f;d->jumpUntil=f+5;b->lastJump=f;h->jumped=1;h->jump_at=now;
    if(bpg_trial)bot_log("exposure: jump b=%d urgent=%d",i,urgent);
    return 1;
}
#include "gap.inc"
/* The navigation grid cannot plan an airborne leg. Only initiate a leap
   from a real lip facing a lower objective, over a checked landing. */
static void bp_ledge(int i,BotDrive *d){
    static unsigned next[MAX_BOTS];
    unsigned f=H->frame;
    if((i/2)%4!=1 || (f+i)%9 || f<next[i] || !g_nav || g_navBuilding ||
       !bp_can_rotate(i) || g_hold[i] || d->mode!=3 || !d->sprint || d->fwd<.9f ||
       d->aimOn || f<d->jumpUntil || f<d->vaultUntil || g_inject[i].n)return;
    char *so=player_soldier(H->bots[i]);float p[3],yaw;
    if(!so || so!=bp_team[i].body || !safe_read(so+OFF_SOLDIER_POS,p,12) ||
       !safe_read(so+OFF_SOLDIER_YAW,&yaw,4) || !sane_pos(p) || !isfinite(yaw))return;
    float dx=d->tx-p[0],dz=d->tz-p[2],r=hypotf(dx,dz);
    if(r<15 || cosf(yaw-atan2f(dx,dz))<.95f)return;
    float dest[3];
    if(!nav_snap(g_nav,d->tx,g_driveTy[i],d->tz,dest) || p[1]-dest[1]<13)return;
    float x=sinf(yaw),z=cosf(yaw),hit[3],n[3],land[3];
    for(int k=1;k<=2;k++){
        float a[]={p[0],p[1]+k,p[2]},b[]={p[0]+x*5,p[1]+k,p[2]+z*5};
        if(ray_hit(a,b,NULL,NULL))return;
    }
    for(int k=0;k<2;k++){
        float a[]={p[0]+x*(2.f+4*k),p[1]+.4f,p[2]+z*(2.f+4*k)},b[]={a[0],p[1]-38,a[2]};
        if(!ray_hit(a,b,hit,n) || n[1]<.7f || p[1]-hit[1]<13 ||
           !nav_snap(g_nav,hit[0],hit[1],hit[2],land) || bp_metres(hit,land)>1.8f)return;
    }
    d->jumpStart=f;d->jumpUntil=f+5;next[i]=f+720;
    bot_log("lanes: leap b=%d drop=%.1f",i,p[1]-hit[1]);
}
