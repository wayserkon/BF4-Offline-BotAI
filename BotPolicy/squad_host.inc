/* Shared information is a dated position. Never put a teammate's target
   into the listener's fire controls. */
/* Two seconds of net travel. A runner can sprint while going in circles. */
typedef struct {
    float point[8][2];
    unsigned at,n;
    float dx,dz;
} BPMarch;
static void bp_march_sample(BPMarch *m,const float *p,unsigned f){
    if(f-m->at!=15)m->n=0;
    float *old=m->point[m->n%8];
    m->dx=m->n>=8?p[0]-old[0]:0;
    m->dz=m->n>=8?p[2]-old[1]:0;
    old[0]=p[0];old[1]=p[2];m->at=f;m->n++;
}
static int bp_march_leader(const BPMarch *m,const float *leader,const float *medic,
                           const float *goal,int paired){
    float dx=goal[0]-leader[0],dz=goal[2]-leader[2],len=hypotf(dx,dz);
    float gap=hypotf(goal[0]-medic[0],goal[2]-medic[2])-len;
    if(m->n<9 || len<1 || hypotf(m->dx,m->dz)>19)return 0;
    return gap>=(paired?5:10) && m->dx*dx+m->dz*dz>=(paired?2:4)*len;
}
typedef struct {
    BPMarch march;
    float position[3],contact[3];
    int team,squad,mobile,medic,front,partner;
    char *human;
    float trail[3];
    unsigned at,reported,logAt,mapLog,relief,checked;
    char *body,*reported_enemy;
    unsigned runningAt,escortAt;
    char *escortBody;
    float escortGoal[3];
} BPTeam;
static BPTeam bp_team[MAX_BOTS];
#ifdef BP_JOBS
#include "pass_trace.h"
static BPTTrack bpt_tracks[MAX_BOTS];
static int bpt_enabled;
#elif defined(BP_TEAM_TEST)
enum { bpt_enabled=1 };
#else
enum { bpt_enabled=0 };
#endif
#ifdef BP_ADVISOR
#include "advisor_host.inc"
#endif
#include "map_host.inc"
#include "objective_host.inc"
static void bp_report(int i,const float *p){
    BPTeam *s=bp_team+i;
    if(!s->mobile || (s->reported && H->frame-s->reported<20))return;
    memcpy(s->contact,p,12);s->reported=H->frame;s->reported_enemy=DRIVE(i)->enemy;
}
/* Only use a runner's velocity and objectives already known to the team.
   A sprint back to base or a turn in place does not request an escort. */
static int bp_advancing(const BPWalker *w){
    float speed=hypotf(w->vx,w->vz);
    if(!(speed>=2.5f && speed<=9.5f) || !isfinite(w->yaw) ||
       w->vx*sinf(w->yaw)+w->vz*cosf(w->yaw)<.3f*speed)return 0;
    int known=0;
    for(int k=0;k<g_flagN && k<32;k++){
        BPFlag *a=bp_flags+k;
        if(!a->valid || a->state[w->team]==BP_OWN)continue;
        float x=a->pos[0]-w->pos[0],z=a->pos[2]-w->pos[2],d=hypotf(x,z);
        if(d<1)continue;
        known=1;
        if(w->vx*x+w->vz*z>.32f*speed*d)return 1;
    }
    for(int k=0;k<bp_mark_count;k++){
        BPMarker *m=bp_marks+k;
        if(m->team!=w->team || m->until<=H->frame || H->frame-m->recorded>150)continue;
        float x=m->pos[0]-w->pos[0],z=m->pos[2]-w->pos[2],d=hypotf(x,z);
        if(d>=1 && d<=65 && w->vx*x+w->vz*z>.42f*speed*d)return 1;
    }
    return !known && speed>=4.6f;
}
static void bp_team_update(void){
    unsigned f=H->frame;
    int metro=0;
#ifdef BP_JOBS
    bpt_enabled=g_nav && !g_navBuilding && bpt_map_enabled(g_nav->level);
    metro=g_nav && !g_navBuilding && !strcmp(g_nav->level,"XP0_Metro_ConquestLarge0");
#endif
    for(int k=0;k<bp_mark_count;k++)bp_marks[k].assigned=0;
    for(int i=0;i<H->botCount;i++){
        char *pl=H->bots[i],*so=player_soldier(pl);
        BPTeam *s=bp_team+i;BotDrive *d=DRIVE(i);
        int team=player_team(pl),squad=player_squad(pl);
        if(s->body!=so || s->team!=team || s->squad!=squad)
            *s=(BPTeam){.body=so,.team=team,.squad=squad};
        s->front=s->mobile=0;
        if(!so || team<1 || team>2 || player_vehicle(pl) || g_gliding[i] ||
           !safe_read(so+OFF_SOLDIER_POS,s->position,12))continue;
        s->mobile=1;
        if(metro)bp_march_sample(&s->march,s->position,f);
        if(!s->checked || f-s->checked>=180){
            s->medic=kit_gadget_action(pl,"defib")!=0;
            s->checked=f;
        }
        int defend=0;
        int flag=squad_objective(team,squad,&defend);
        s->front=flag>=0 && !defend && !s->medic && !d->manual && !g_giveOn[i] &&
            !g_placeAt[i] && (BOT_CLASS(i)&3)!=3;
#ifdef BF_FIELD
        if(bf_style(i,team)==BF_HOLD && !s->medic && (i&1))s->front=0;
#endif
    }
    bp_flag_update();
    /* All eligible leaders compete for the same medics. Reevaluate at
       4 Hz with a retention bonus instead of locking a pair for 8 seconds. */
    typedef struct {
        char *who;
        const float *pos;
        int team,squad,slot,moving,rush,taken;
        float x,z;
    } Leader;
    Leader leaders[MAX_BOTS+128];int count=0;
    int running[MAX_BOTS]={0};
    for(int k=0;k<bp_walk_count;k++){
        BPWalker *w=bp_walk+k;
        if(!w->who || !w->body || w->team<1 || w->team>2)continue;
        int j=bot_index(w->who);
        if(j>=0){
            if(w->body==bp_team[j].body && w->speed>=2.5f && w->speed<=9.5f){
                running[j]=1;
                bp_team[j].runningAt=f;
            }
            continue;
        }
        if(!bp_advancing(w) || player_soldier(w->who)!=w->body ||
           player_team(w->who)!=w->team || player_vehicle(w->who))continue;
        float speed=hypotf(w->vx,w->vz);
        leaders[count++]=(Leader){w->who,w->pos,w->team,player_squad(w->who),-1,1,1,0,
                                   w->vx/speed,w->vz/speed};
    }
    for(int j=0;j<H->botCount;j++){
        BPTeam *p=bp_team+j;
        if(!p->front || !p->mobile || DRIVE(j)->mode!=3)continue;
        int rush=bp_aggressive(j);
#ifdef BF_FIELD
        rush|=bf_style(j,p->team)==BF_RUSH;
#endif
        leaders[count++]=(Leader){H->bots[j],p->position,p->team,p->squad,j,running[j],rush,0,0,0};
    }
    for(int i=0;i<H->botCount;i++){
        BPTeam *s=bp_team+i;
        char *prev=s->human;
        if(s->partner>0 && s->partner<=H->botCount)prev=H->bots[s->partner-1];
        s->human=NULL;s->partner=0;
        if(!s->mobile || !s->medic || g_reviving[i] || DRIVE(i)->manual || DRIVE(i)->enemy ||
           g_giveOn[i] || g_inCover[i] || soldier_health(s->body)<40)continue;
        Leader *chosen=NULL;float best=1e6f;
        /* Far from the fight, stay on the objective route unless an
           actual advancing teammate is ahead. Human escorts and active
           contacts retain normal priority, as do rescues and alerts. */
        const float *march=NULL;
        if(metro){
            float nearest=1e6f;
            for(int j=0;j<g_flagN && j<32;j++){
                BPFlag *a=bp_flags+j;
                if(!a->valid || (a->state[s->team]==BP_OWN && !a->alert[s->team].directed))continue;
                float range=bp_metres(s->position,a->pos);
                if(range<nearest){nearest=range;march=a->pos;}
            }
            if(nearest<65 || (s->reported && f-s->reported<180))march=NULL;
        }
        for(int k=0;k<count;k++){
            Leader *p=leaders+k;
            if(p->taken || p->team!=s->team || fabsf(p->pos[1]-s->position[1])>5)continue;
            float d=bp_metres(s->position,p->pos);
            if(!(d<52))continue;
            if(march && p->slot>=0){
                BPTeam *runner=bp_team+p->slot;
                if(!(runner->reported && f-runner->reported<180) &&
                   (d>26 || !bp_march_leader(&runner->march,p->pos,s->position,march,prev==p->who)))continue;
            }
            float score=bp_escort_cost(d,s->squad>0 && p->squad==s->squad,prev==p->who,
                                       p->moving,p->rush,p->slot<0);
            /* A short brake at a bend should not make two medics swap
               runners. Keep the ordinary cost against an advancing player. */
            if(bpt_enabled && p->slot>=0 && prev==p->who && !p->moving && d<30 &&
               bp_team[p->slot].runningAt && f-bp_team[p->slot].runningAt<45 &&
               (!chosen || chosen->slot>=0))score-=12;
            if(score<best){best=score;chosen=p;}
        }
        if(!chosen)continue;
        chosen->taken=1;
        bp_escort[i]=chosen->who;bp_escort_at[i]=f;
        if(chosen->slot>=0)s->partner=chosen->slot+1;
        else{
            s->human=chosen->who;
            float side=(i&1)?2.f:-2.f;
            s->trail[0]=chosen->pos[0]-5*chosen->x+side*chosen->z;
            s->trail[1]=chosen->pos[1];
            s->trail[2]=chosen->pos[2]-5*chosen->z-side*chosen->x;
        }
        if(prev!=chosen->who && (!s->logAt || f-s->logAt>180)){
            if(s->human)bot_log("policy: escort_player medic=%d range=%.1f",i,bp_metres(chosen->pos,s->position));
            else bot_log("policy: escort medic=%d partner=%d squad=%d",i,chosen->slot,s->squad);
            s->logAt=f;
        }
    }
}
static int bp_team_move(int i,const float *pos){
    BotDrive *d=DRIVE(i);BPTeam *s=bp_team+i;
    if(!s->mobile || d->enemy || d->manual || g_placeAt[i] || g_reviving[i] ||
       g_rocketVeh[i] || g_nadeAt[i] || g_boardUntil[i] || g_giveOn[i] ||
       bp_since_hit(i)<100 || g_inCover[i] || g_aimPtOn[i]>1)return 0;
    float goal[3];int have=0;char *escort=NULL;
#ifdef BP_JOBS
    float approach[3];int following=0;
#endif
    BPMapOrder order=bp_read_map(i,pos,goal);
    if(order==BP_AVOID)have=1;
    else if(bp_point_order(i,pos,goal))have=1;
    else if(order==BP_PUSH||order==BP_FLANK)have=1;
    else if(s->human && s->medic){
        memcpy(goal,s->trail,12);have=1;
    }
    else if(s->medic && s->partner>0 && s->partner<=H->botCount){
        int j=s->partner-1;BPTeam *front=bp_team+j;
        BotDrive *leader=DRIVE(j);
        float dist=bp_metres(front->position,pos);
        if(!front->front || leader->mode!=3 || front->team!=s->team)return 0;
        if(bpt_enabled)escort=front->body;
        float dx=leader->tx-front->position[0],dz=leader->tz-front->position[2];
        if(front->reported && H->frame-front->reported<150){
            dx=front->contact[0]-front->position[0];dz=front->contact[2]-front->position[2];
        }
        float span=hypotf(dx,dz);
        if(span<1){dx=front->position[0]-pos[0];dz=front->position[2]-pos[2];span=hypotf(dx,dz);}
        if(span<.3f)return 0;
        float offset=(i&1)?2.f:-2.f, trail=dist>19?5.f:7.5f;
        goal[0]=front->position[0]+(offset*dz-trail*dx)/span;
        goal[2]=front->position[2]-(offset*dx+trail*dz)/span;
        goal[1]=front->position[1];have=1;
#ifdef BP_JOBS
        /* Only the ordinary bot escort branch uses the observed path.
           Player requests, squad orders and emergency actions take priority. */
        following=bpt_enabled && bpt_follow(bpt_tracks+j,front->body,s->team,H->frame,trail,approach);
#endif
    } else if(s->front && order==BP_NO_MARK && soldier_health(s->body)>=46 && H->frame>=d->reloadUntil){
        float best=1e6f;
        BPTeam *source=NULL;
        for(int j=0;j<H->botCount;j++){
            BPTeam *p=bp_team+j;
            if(!p->mobile || !p->reported || p->team!=s->team || H->frame-p->reported>235)continue;
            int own=s->squad>0 && s->squad==p->squad;
            if(!own || H->frame-p->reported>160)continue;
#ifdef BF_FIELD
            if(bpu_skip(i,p->contact))continue;
#endif
            float dist=bp_metres(pos,p->contact);
            if(dist<7 || dist>38 || fabsf(pos[1]-p->contact[1])>6)continue;
            float score=dist+.10f*(H->frame-p->reported);
            if(score>=best)continue;
            best=score;source=p;
            float dx=(p->contact[0]-pos[0])/dist,dz=(p->contact[2]-pos[2])/dist;
            float side=(i%3-1)*3.f;
            goal[0]=p->contact[0]-dx*3+side*dz;
            goal[2]=p->contact[2]-dz*3-side*dx;goal[1]=p->contact[1];have=1;
        }
#ifdef BP_ADVISOR
        if(have && source && bp_active){
            float dx=source->contact[0]-pos[0],dz=source->contact[2]-pos[2];
            float dist=hypotf(dx,dz);
            int nearby=0;
            for(int j=0;j<H->botCount;j++)
                if(j!=i && bp_team[j].mobile && s->team==bp_team[j].team &&
                   bp_metres(bp_team[j].position,source->contact)<13)nearby++;
            float flag[3];int at=g_secFlag[i]>=0 && g_secFlag[i]<g_flagN &&
                flag_pos(g_secFlag[i],flag) && bp_metres(flag,source->contact)<26;
            BPMapOrder plan=bp_suggest(i,source->body,1,(H->frame-source->reported)/160.f,
                dist,soldier_health(s->body),nearby,at,BP_PUSH);
#ifdef BF_FIELD
            if(plan==BP_PUSH && nearby>=2 && dist>10 && bf_style(i,s->team)==BF_FLANK)plan=BP_FLANK;
#endif
            if(plan==BP_WATCH || plan==BP_STAY){
                if(plan==BP_WATCH && H->frame>=bp_react[i].nextListen){
                    bp_react[i].bearing=atan2f(dx,dz);bp_react[i].lookAt=H->frame+8;
                    bp_react[i].elevation=atan2f(source->contact[1]-pos[1],fmaxf(4,dist));
                    bp_react[i].lookFor=41;bp_react[i].nextListen=H->frame+165;
                }
                have=0;
            }else if(plan==BP_FLANK && dist>=9){
                float side=(i&1?7.f:-7.f)/dist;
                goal[0]=source->contact[0]-dx*4/dist+side*dz;
                goal[2]=source->contact[2]-dz*4/dist-side*dx;
            }
        }
#endif
        if(have && (!s->at||H->frame-s->at>420)){
            bot_log("policy: push bot=%d squad=%d",i,s->squad);s->at=H->frame;
        }
    }
    if(!have || !g_nav || g_navBuilding)return 0;
    float p[3];int snapped=0;
#ifdef BP_JOBS
    /* A recorded position may be absent from the grid. Don't snap
       through the ceiling, fall back to the ordinary offset instead. */
    snapped=following && nav_snap(g_nav,approach[0],approach[1],approach[2],p) &&
            fabsf(p[1]-approach[1])<1.1f && bp_metres(approach,p)<2.2f;
#endif
    if(!snapped && (!nav_snap(g_nav,goal[0],goal[1],goal[2],p) || bp_metres(goal,p)>4))return 0;
    if(escort){
        /* Keep the current leg during a short update burst. Retarget
           immediately on approach, a floor change or a different order. */
        if(escort==s->escortBody && H->frame-s->escortAt<60 &&
           d->mode==3 && d->tx==s->escortGoal[0] && d->tz==s->escortGoal[2] &&
           fabsf(p[1]-s->escortGoal[1])<.8f && bp_metres(p,s->escortGoal)<8 &&
           bp_metres(pos,s->escortGoal)>5)
            memcpy(p,s->escortGoal,12);
        else{
            s->escortAt=H->frame;s->escortBody=escort;
            memcpy(s->escortGoal,p,12);
        }
    }else s->escortBody=NULL;
    if(d->mode!=3 || hypotf(p[0]-d->tx,p[2]-d->tz)>4.8f)g_pathN[i]=g_pathAt[i]=0;
    g_hold[i]=0;g_aimPtOn[i]=0;d->aimOn=0;d->on=1;d->mode=3;d->tx=p[0];d->tz=p[2];
    g_driveTy[i]=p[1];g_stopNear[i]=s->medic?2.25f:1.35f;return 1;
}
