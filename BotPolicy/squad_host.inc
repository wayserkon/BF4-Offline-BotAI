/* Shared information is a dated position. Never put a teammate's target
   into the listener's fire controls. */
typedef struct {
    float position[3],contact[3];
    int team,squad,mobile,medic,front,partner;
    char *human;
    float trail[3];
    unsigned at,reported,logAt,mapLog,relief,paired,checked;
    char *body,*reported_enemy;
} BPTeam;
static BPTeam bp_team[MAX_BOTS];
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
static void bp_team_update(void){
    unsigned f=H->frame;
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
    /* Keep a single available defibrillator near each human on foot.
       Reserve the medic before matching AI partners. Never write a human
       pointer into a bot index, or use a stale snapshot after a death. */
    char *previous[MAX_BOTS];
    for(int i=0;i<H->botCount;i++){previous[i]=bp_team[i].human;bp_team[i].human=NULL;}
    for(int k=0;k<bp_walk_count;k++){
        BPWalker *w=bp_walk+k;
        if(!w->body || bot_index(w->who)>=0 || w->team<1 || w->team>2 ||
           player_soldier(w->who)!=w->body || !isfinite(w->yaw))continue;
        int squad=player_squad(w->who),chosen=-1;float best=1e6f;
        for(int i=0;i<H->botCount;i++){
            BPTeam *s=bp_team+i;
            if(s->team!=w->team || !s->mobile || !s->medic || s->human || g_reviving[i] ||
               DRIVE(i)->manual || DRIVE(i)->enemy || g_giveOn[i] || g_inCover[i] ||
               fabsf(w->pos[1]-s->position[1])>5 || soldier_health(s->body)<40)continue;
            float r=bp_metres(w->pos,s->position);
            if(!(r<55))continue;
            float cost=r-(squad>0 && s->squad==squad?12:0)-(previous[i]==w->who?10:0);
            if(cost<best){best=cost;chosen=i;}
        }
        if(chosen<0)continue;
        BPTeam *s=bp_team+chosen;
        s->human=w->who;s->partner=0;
        bp_escort[chosen]=w->who;bp_escort_at[chosen]=f;
        float x=sinf(w->yaw),z=cosf(w->yaw),side=(chosen&1)?2.f:-2.f;
        s->trail[0]=w->pos[0]-5*x+side*z;s->trail[1]=w->pos[1];
        s->trail[2]=w->pos[2]-5*z-side*x;
        if(previous[chosen]!=w->who && f-s->logAt>180){
            bot_log("policy: escort_player medic=%d range=%.1f",chosen,bp_metres(w->pos,s->position));
            s->logAt=f;
        }
    }
    bp_flag_update();
    int taken[MAX_BOTS]={0};
    for(int i=0;i<H->botCount;i++){
        BPTeam *s=bp_team+i;
        int j=s->partner-1;
        if(!s->mobile || !s->medic || j<0 || j>=H->botCount || f-s->paired>480)continue;
        BPTeam *p=bp_team+j;
        if(!taken[j] && p->mobile && p->team==s->team && !p->medic &&
           bp_metres(s->position,p->position)<42 && fabsf(s->position[1]-p->position[1])<6)
            taken[j]=i+1;
    }
    for(int i=0;i<H->botCount;i++){
        BPTeam *s=bp_team+i;
        if(!s->mobile || !s->medic || s->human || g_reviving[i] || DRIVE(i)->manual)continue;
        int prev=s->partner-1,chosen=-1;float best=1e6f;
        for(int j=0;j<H->botCount;j++){
            BPTeam *p=bp_team+j;
            if(taken[j]==i+1){chosen=j;break;}
            if(!p->front || taken[j] || p->team!=s->team)continue;
            float d=bp_metres(s->position,p->position);
            if(d>52 || fabsf(p->position[1]-s->position[1])>6)continue;
            float score=bp_partner_cost(d,s->squad>0 && p->squad==s->squad,j==prev);
            if(bp_aggressive(j))score*=.68f;
#ifdef BF_FIELD
            if(bf_style(j,p->team)==BF_RUSH)score*=.82f;
#endif
            if(score<best){best=score;chosen=j;}
        }
        s->partner=chosen+1;
        if(chosen>=0){
            taken[chosen]=i+1;
            if(chosen!=prev)s->paired=f;
            bp_escort[i]=H->bots[chosen];bp_escort_at[i]=f;
            if(chosen!=prev && (!s->logAt || f-s->logAt>300)){
                bot_log("policy: escort medic=%d partner=%d squad=%d",i,chosen,s->squad);
                s->logAt=f;
            }
        }
    }
}
static int bp_team_move(int i,const float *pos){
    BotDrive *d=DRIVE(i);BPTeam *s=bp_team+i;
    if(!s->mobile || d->enemy || d->manual || g_placeAt[i] || g_reviving[i] ||
       g_rocketVeh[i] || g_nadeAt[i] || g_boardUntil[i] || g_giveOn[i] ||
       bp_since_hit(i)<100 || g_inCover[i] || g_aimPtOn[i]>1)return 0;
    float goal[3];int have=0;
    BPMapOrder order=bp_read_map(i,pos,goal);
    if(order==BP_AVOID)have=1;
    else if(s->human && s->medic && bp_metres(s->trail,pos)>4 && soldier_health(s->body)>=40){
        memcpy(goal,s->trail,12);have=1;
    }
    else if(bp_point_order(i,pos,goal))have=1;
    else if(order==BP_PUSH||order==BP_FLANK)have=1;
    else if(s->medic && s->partner>0 && s->partner<=H->botCount){
        int j=s->partner-1;BPTeam *front=bp_team+j;
        BotDrive *leader=DRIVE(j);
        float dist=bp_metres(front->position,pos);
        if(!front->front || leader->mode!=3 || front->team!=s->team)return 0;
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
    } else if(s->front && order==BP_NO_MARK && soldier_health(s->body)>=46 && H->frame>=d->reloadUntil){
        float best=1e6f;
        BPTeam *source=NULL;
        for(int j=0;j<H->botCount;j++){
            BPTeam *p=bp_team+j;
            if(!p->mobile || !p->reported || p->team!=s->team || H->frame-p->reported>235)continue;
            int own=s->squad>0 && s->squad==p->squad;
            if(!own || H->frame-p->reported>160)continue;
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
    float p[3];
    if(!nav_snap(g_nav,goal[0],goal[1],goal[2],p) || bp_metres(goal,p)>4)return 0;
    if(d->mode!=3 || hypotf(p[0]-d->tx,p[2]-d->tz)>4.8f)g_pathN[i]=g_pathAt[i]=0;
    g_hold[i]=0;g_aimPtOn[i]=0;d->aimOn=0;d->on=1;d->mode=3;d->tx=p[0];d->tz=p[2];
    g_driveTy[i]=p[1];g_stopNear[i]=s->medic?2.25f:1.35f;return 1;
}
