/* Ownership and recent contacts are the only enemy information here.
   Counts use friendly infantry near a flag, not hidden enemies. */
/* Track successive reports of the same opponent, never the live actor position. */
typedef struct {
    char *target;
    int side;
    unsigned at,previous;
    float p[3],from[3];
} BPTrack;
static BPTrack bp_tracks[128+MAX_BOTS];
static void bp_track(BPTrack *t,char *target,int side,unsigned at,const float *pos){
    if(!target || !at || H->frame-at>150){*t=(BPTrack){0};return;}
    if(t->target!=target || t->side!=side || at-t->at>90)
        *t=(BPTrack){.target=target,.side=side};
    if(at==t->at)return;
    if(!t->previous || at-t->previous>=60){
        t->previous=t->at;memcpy(t->from,t->p,12);
    }
    t->at=at;memcpy(t->p,pos,12);
}
static int bp_closing(const BPTrack *t,const float *flag,float distance){
    if(!t->previous || H->frame-t->at>60 || t->at-t->previous>90 || distance>=52)return 0;
    float travel=bp_metres(t->from,t->p);
    return travel>=1.5f && travel<=15 && bp_metres(t->from,flag)-distance>travel*.58f;
}
#include "recall_weights.h"
static int bp_dispatch_count(int loss,int seen,int engaged,int available,float distance,
                            int elsewhere,int close,float owned,int passing){
    if(available<=0 || !isfinite(distance+owned))return 0;
    const float x[]={loss,fminf(8,seen),fminf(8,engaged),fminf(32,available),
        fminf(200,distance),fminf(4,elsewhere),close,owned,fminf(8,passing)};
    float result=bp_response_w[264];
    for(int j=0;j<24;j++){
        float hidden=bp_response_w[216+j];
        for(int k=0;k<9;k++)hidden+=x[k]*bp_response_w[k*24+j];
        result+=fmaxf(0,hidden)*bp_response_w[240+j];
    }
    return isfinite(result)?(int)fminf(available,fmaxf(0,floorf(result+.5f))):0;
}
static void bp_add_contact(char **seen,int *n,char *target){
    if(!target || *n>=8)return;
    for(int j=0;j<*n;j++)if(seen[j]==target)return;
    seen[(*n)++]=target;
}
typedef struct {
    unsigned seen,review;
    float entry[3];
    int directed,contacts,budget,breach,model;
} BPAlert;
typedef struct {
    char *identity;
    float pos[3],bearing[3][3];
    int last,valid,contact[3],close[3],friends[3],sent[3],flanks[3];
    unsigned owned_at;
    BPPointState state[3];
    BPAlert alert[3];
} BPFlag;
typedef struct {
    char *body,*flag;
    int index,phase,team;
    unsigned deadline,retry;
    float waypoint[2][3];
} BPRotate;
static BPFlag bp_flags[32];
static BPRotate bp_rotate[MAX_BOTS];
static int bp_reinforce[MAX_BOTS];
static int bp_recall[MAX_BOTS],bp_slot[MAX_BOTS];
static float bp_recall_goal[MAX_BOTS][3];
static int bp_intercept(int,int,const float *,float *);
static int bp_guarded(int k,int side){
    if(side<1 || side>2 || k<0 || k>=32 || k>=g_flagN)return 0;
    BPFlag *a=bp_flags+k;
    return a->valid && a->identity==g_flag[k] && a->last==side && H->frame-a->owned_at<=720 &&
        !flag_ours(k,3-side);
}
static int bp_can_rotate(int i){
    BPTeam *s=bp_team+i;
    return s->mobile && !s->medic && !DRIVE(i)->manual && !DRIVE(i)->enemy &&
        !g_giveOn[i] && !g_placeAt[i] && !g_boardUntil[i] && !g_reviving[i] &&
        !g_rocketVeh[i] && !g_nadeAt[i] && !g_inCover[i] && !g_gliding[i] &&
        bp_since_hit(i)>105 && DRIVE(i)->reloadUntil<=H->frame;
}
/* Several maps put the control-point marker at the top of the mast. Probe
   successively lower walkable layers and preserve the original x/z. Never
   infer a floor from the enemy roster or subtract a fixed height. */
static void bp_point_floor(float *p){
    if(!g_nav || g_navBuilding)return;
    for(int n=0;n<=3;n++){
        float q[3];
        if(nav_snap(g_nav,p[0],p[1]-5*n,p[2],q) && isfinite(q[1]) &&
           hypotf(q[0]-p[0],q[2]-p[2])<=4.8f && fabsf(p[1]-q[1])<=16){
            p[1]=q[1];return;
        }
    }
}
static void bp_flag_update(void){
    unsigned f=H->frame;
    int prior[MAX_BOTS];memcpy(prior,bp_recall,sizeof prior);
    memset(bp_recall,0,sizeof bp_recall);
    memset(bp_reinforce,0,sizeof bp_reinforce);
    for(int j=0;j<bp_mark_count;j++){
        BPMarker *m=bp_marks+j;
        bp_track(bp_tracks+j,m->until>f?m->owner:NULL,m->team,m->recorded,m->pos);
    }
    for(int j=0;j<H->botCount;j++){
        BPTeam *p=bp_team+j;
        bp_track(bp_tracks+128+j,p->reported_enemy,p->team,p->reported,p->contact);
    }
    for(int k=0;k<32;k++){
        BPFlag *a=bp_flags+k;
        if(k>=g_flagN || !flag_pos(k,a->pos)){*a=(BPFlag){0};continue;}
        if(a->identity!=g_flag[k] || a->owned_at>f){
            memset(a->alert,0,sizeof a->alert);
            a->identity=g_flag[k];a->last=a->owned_at=0;
        }
        a->valid=1;bp_point_floor(a->pos);
        int first=(int)rd32(g_flag[k]+OFF_FLAG_OWNER);
        if(first!=1 && first!=2)first=0;
        int full=first && flag_ours(k,first)?first:0;
        if(full){a->last=full;a->owned_at=f;}
        else if(f-a->owned_at>720)a->last=0;
        for(int side=1;side<=2;side++){
            a->close[side]=a->friends[side]=a->sent[side]=a->flanks[side]=a->contact[side]=0;
            float best=21,incoming=52;
            const float *approach=NULL;
            char *targets[8];int n=0;
            for(int j=0;j<bp_walk_count;j++){
                BPWalker *w=bp_walk+j;
                if(w->team!=side || fabsf(w->pos[1]-a->pos[1])>5)continue;
                float d=bp_metres(w->pos,a->pos);
                a->friends[side]+=d<24;a->close[side]+=d<13;
            }
            for(int j=0;j<bp_mark_count;j++){
                BPMarker *m=bp_marks+j;
                if(m->team!=side || m->until<=f || f-m->recorded>150)continue;
                float d=bp_metres(a->pos,m->pos);
                if(d<best){memcpy(a->bearing[side],m->pos,12);best=d;}
                int toward=bp_closing(bp_tracks+j,a->pos,d);
                if(d<21 || toward)bp_add_contact(targets,&n,m->owner);
                if(d<incoming && toward){incoming=d;approach=m->pos;}
            }
            for(int j=0;j<H->botCount;j++){
                BPTeam *p=bp_team+j;
                if(p->team!=side || !p->reported || f-p->reported>150)continue;
                float d=bp_metres(a->pos,p->contact);
                if(d<best){memcpy(a->bearing[side],p->contact,12);best=d;}
                int toward=bp_closing(bp_tracks+128+j,a->pos,d);
                if(d<21 || toward)bp_add_contact(targets,&n,p->reported_enemy);
                if(d<incoming && toward){incoming=d;approach=p->contact;}
            }
            int contact=best<21;a->contact[side]=contact;
            BPPointState state=bp_point_state(side,first,full,a->last,contact);
            BPAlert *alert=a->alert+side;
            if(a->last!=side)*alert=(BPAlert){0};
            else if(contact || approach){
                memcpy(alert->entry,contact?a->bearing[side]:approach,12);
                alert->seen=f;alert->directed=1;alert->contacts=n?n:1;
            }else if(f-alert->seen>135){
                alert->directed=alert->contacts=0;
                if(state!=BP_LOSING)alert->review=alert->budget=0;
            }
            if(state!=a->state[side]){
                static const char *name[]={"neutral","owned","enemy","taking","losing","contested"};
                bot_log("policy: point flag=%d team=%d state=%s near=%d contact=%d friends=%d walkers=%d",k,side,name[state],a->close[side],contact,a->friends[side],bp_walk_count);
#ifdef BF_RECALL_STUDY
                float nearest=999,dy=0,wd=999,wy=0;
                for(int j=0;j<H->botCount;j++){
                    BPTeam *p=bp_team+j;
                    if(p->mobile && p->team==side){
                        float d=hypotf(p->position[0]-a->pos[0],p->position[2]-a->pos[2]);
                        if(d<nearest){nearest=d;dy=p->position[1]-a->pos[1];}
                    }
                }
                for(int j=0;j<bp_walk_count;j++)if(bp_walk[j].team==side){
                    float *p=bp_walk[j].pos;
                    float d=hypotf(p[0]-a->pos[0],p[2]-a->pos[2]);
                    if(d<wd){wd=d;wy=p[1]-a->pos[1];}
                }
                bot_log("study: f=%d team=%d last=%d full=%d horizontal=%.1f dy=%.1f walker=%.1f wy=%.1f",k,side,a->last,full,nearest,dy,wd,wy);
#endif
            }
            a->state[side]=state;
        }
    }
    for(int i=0;i<H->botCount;i++){
        BPRotate *r=bp_rotate+i;
        if(!r->phase)continue;
        BPFlag *a=bp_flags+r->index;
        if(!a->valid || r->flag!=a->identity || f>=r->deadline || bp_team[i].body!=r->body ||
           !bp_team[i].mobile || r->team!=bp_team[i].team || a->close[r->team]<2 ||
           a->state[r->team]==BP_LOSING || a->alert[r->team].directed || DRIVE(i)->manual){
            r->phase=0;r->retry=f+240;continue;
        }
        a->flanks[r->team]++;
    }
    /* First fill actual breaches, then intercept approaches, then support attacks. */
    for(int pass=0;pass<3;pass++)for(int k=0;k<32;k++){
        BPFlag *a=bp_flags+k;if(!a->valid)continue;
        for(int side=1;side<=2;side++){
            BPPointState state=a->state[side];
            int losing=state==BP_LOSING, incoming=a->alert[side].directed;
            int recall=losing||incoming,under=state==BP_CONTEST && a->contact[side];
            if(pass!=(losing?0:incoming?1:2))continue;
            if(!recall && !under && state!=BP_TAKING)continue;
            BPAlert *alert=a->alert+side;
            const float *where=incoming?alert->entry:a->pos;
            int available=0,engaged=0,candidates[MAX_BOTS];float cost[MAX_BOTS],nearest=1e5f;
            for(int j=0;j<H->botCount;j++){
                    BPTeam *p=bp_team+j;
                    if(!p->mobile || p->team!=side)continue;
                    float dist=bp_metres(p->position,where);
                    if(!isfinite(dist))continue;
                    if(DRIVE(j)->enemy && (dist<22 || bp_metres(p->position,a->pos)<15))engaged++;
                    if(!bp_can_rotate(j) || bp_reinforce[j] || bp_rotate[j].phase ||
                       soldier_health(p->body)<40 || g_aimPtOn[j]>1)continue;
#ifdef BP_ADVISOR
                    /* Don't pull a breakaway soldier back through the same
                       choke if there are enough local defenders. */
                    if(dist>28 && a->friends[side]>=4 && bp_raid_drive(j)>0)continue;
#endif
                    if(!recall && (dist<24 || dist>=(under?82:52)))continue;
                    int pinned=0;
                    for(int q=0;q<32;q++){
                        BPFlag *home=bp_flags+q;
                        if(q==k || !home->valid || bp_metres(p->position,home->pos)>16)continue;
                        if(home->state[side]==BP_LOSING || home->state[side]==BP_TAKING ||
                            (home->state[side]==BP_CONTEST && home->close[side]<5))pinned=1;
                    }
                    if(pinned)continue;
                    nearest=fminf(nearest,dist);
                    candidates[available]=j;
                    cost[available++]=dist-(recall && prior[j]==k+1?18.f:0);
            }
            int budget=0,review=0;
            if(recall){
                if(!alert->review || f>=alert->review || alert->breach!=losing || alert->model!=bp_active){
                    review=1;
                    int owned=0,total=0,other=0;
                    for(int q=0;q<32;q++){
                        BPFlag *home=bp_flags+q;
                        if(!home->valid)continue;
                        total++;owned+=home->last==side;
                        if(q!=k && (home->state[side]==BP_LOSING || home->alert[side].directed))other++;
                    }
                    int passing=a->friends[side];
                    for(int j=0;j<H->botCount && passing>0;j++){
                        BPTeam *p=bp_team+j;
                        if(p->mobile && p->team==side && (DRIVE(j)->enemy || prior[j]==k+1)
                            && bp_metres(p->position,a->pos)<24)passing--;
                    }
                    alert->model=bp_active;
                    if(bp_active){
                        alert->budget=bp_dispatch_count(losing,alert->contacts,engaged,available,nearest,
                            other,a->contact[side],(float)owned/total,passing);
                    }else{
                        /* The launcher's rules-only setting disables inference. */
                        int missing=(alert->contacts?alert->contacts:losing)-engaged;
                        alert->budget=missing<=0?0:missing>available?available:missing;
                    }
#ifdef BP_ADVISOR
                    /* A real defence order raises the priority of an
                       observed breach. Never camp a quiet owned flag. */
                    if(bp_directed(side,k,a->identity,1,f) && alert->budget<available &&
                       engaged<alert->contacts+losing)alert->budget++;
#endif
                    alert->review=f+120;alert->breach=losing;
                    bot_log("response: %s flag=%d team=%d lost=%d seen=%d busy=%d free=%d range=%.0f other=%d count=%d near=%d",
                        bp_active?"model":"rules",k,side,losing,alert->contacts,engaged,available,
                        nearest,other,alert->budget,a->friends[side]);
                }
                budget=alert->budget;
            }else{
                int need=under?4:3,cap=under?2:1;
                budget=need-a->friends[side];
                if(budget>cap)budget=cap;
            }
            while(available && a->sent[side]<budget){
                int at=0;
                for(int j=1;j<available;j++)if(cost[j]<cost[at])at=j;
                int pick=candidates[at];
                available--;cost[at]=cost[available];candidates[at]=candidates[available];
                if(recall){
                    /* A responder making contact should not drain another
                       squad by triggering a new replacement every 250 ms. */
                    if(!review && prior[pick]!=k+1)continue;
                    if(review)bp_slot[pick]=a->sent[side];
                    if(!bp_intercept(pick,k,bp_team[pick].position,bp_recall_goal[pick]))continue;
                    bp_recall[pick]=k+1;
                    if(prior[pick]!=k+1)bot_log("response: recall b=%d flag=%d losing=%d entry=%d",pick,k,losing,incoming);
                }
                bp_reinforce[pick]=k+1;
                a->sent[side]++;
            }
        }
    }
    for(int i=0;i<H->botCount;i++)if(prior[i] && !bp_recall[i])
        bot_log("response: release b=%d flag=%d",i,prior[i]-1);
}
static int bp_side_node(const float *pos,const float *goal,float *out){
    if(!g_nav || g_navBuilding || !nav_snap(g_nav,goal[0],goal[1],goal[2],out) ||
        bp_metres(goal,out)>4.8f || fabsf(out[1]-goal[1])>2.6f)return 0;
    if(!g_twoLab)return 1;
    int here=nav_node_label(g_nav,g_twoLab,pos[0],pos[1],pos[2]);
    return here>=0 && here==nav_node_label(g_nav,g_twoLab,out[0],out[1],out[2]);
}
/* Search between the observed approach and the flag. A single responder
   can enter a draining capture area while the others cut across the route. */
static int bp_intercept(int i,int k,const float *pos,float *goal){
    BPFlag *a=bp_flags+k;int side=bp_team[i].team;
    BPAlert *u=a->alert+side;
    int losing=a->state[side]==BP_LOSING,slot=bp_slot[i];
    if(!a->valid || a->last!=side || (!losing && !u->directed))return 0;
    if(u->directed && !(losing && slot==0 && !a->close[side])){
        float x=u->entry[0]-a->pos[0],z=u->entry[2]-a->pos[2],span=hypotf(x,z);
        if(span>1){
            x/=span;z/=span;
            float along=span>16?span-5:span+3;
            float sign=slot%2?1.f:-1.f;
            for(int n=0;n<3;n++){
                float w=n==2?0:sign*(n?-1.f:1.f)*(4.f+3.f*(slot/2));
                float pt[]={a->pos[0]+x*along+z*w,u->entry[1],a->pos[2]+z*along-x*w};
                if(bp_side_node(pos,pt,goal))return 1;
            }
        }
        if(bp_side_node(pos,u->entry,goal))return 1;
    }
    if(!losing)return 0;
    float angle=i*2.4f,dist=slot?10.f:3.f;
    float pt[]={a->pos[0]+dist*sinf(angle),a->pos[1],a->pos[2]+dist*cosf(angle)};
    return bp_side_node(pos,pt,goal)||bp_side_node(pos,a->pos,goal);
}
static int bp_retask(int i,const float *goal){
    BotDrive *d=DRIVE(i);
    if(d->mode!=3 || hypotf(goal[0]-d->tx,goal[2]-d->tz)>4)g_pathN[i]=g_pathAt[i]=0;
    g_hold[i]=0;g_perchK[i]=-1;g_secFlag[i]=-1;
    if(g_aimPtOn[i]==1)g_aimPtOn[i]=d->aimOn=0;
    d->on=1;d->mode=3;d->tx=goal[0];d->tz=goal[2];g_driveTy[i]=goal[1];g_stopNear[i]=1.6f;
    return 1;
}
static int bp_respond(int i){
    if(!bp_recall[i] || !bp_can_rotate(i) || g_aimPtOn[i]>1)return 0;
    return bp_retask(i,bp_recall_goal[i]);
}
/* When all flags are ours, keep moving between reachable sectors. */
static int bp_sweep(int i,int start,const float *pos){
    static int next[MAX_BOTS];
    int side=bp_team[i].team;
    if(!bp_team[i].mobile || DRIVE(i)->enemy || g_aimPtOn[i]>1 || !g_flagN)return 0;
    int begin=next[i]?next[i]-1:start;
    for(int j=0;j<g_flagN && j<32;j++){
        int k=(begin+j)%g_flagN;
        if(k<0 || k>=32)continue;
        BPFlag *a=bp_flags+k;
        if(!a->valid || !flag_ours(k,side) || bp_metres(pos,a->pos)<17)continue;
        float angle=2.4f*i,pt[]={a->pos[0]+9*sinf(angle),a->pos[1],a->pos[2]+9*cosf(angle)},q[3];
        if(bp_side_node(pos,pt,q)||bp_side_node(pos,a->pos,q)){
            next[i]=k+1;return bp_retask(i,q);
        }
    }
    return 0;
}
static int bp_try_side(int i,int k,const float *pos){
    BPFlag *a=bp_flags+k;BPTeam *s=bp_team+i;int side=s->team;
    BPRotate *r=bp_rotate+i;
    if(!s->front || H->frame<r->retry || a->flanks[side]>=bp_flank_slots(a->state[side],a->friends[side],a->close[side]) ||
       a->state[side]==BP_LOSING || soldier_health(s->body)<60)return 0;
    float *tgt=a->contact[side]?a->bearing[side]:NULL,nearest=1e6f;
    if(!tgt)for(int j=0;j<32;j++){
        BPFlag *b=bp_flags+j;
        if(j==k||!b->valid||b->state[side]==BP_OWN)continue;
        float d=bp_metres(a->pos,b->pos);
        if(d<nearest){tgt=b->pos;nearest=d;}
    }
    if(!tgt)return 0;
    float dx=tgt[0]-a->pos[0],dz=tgt[2]-a->pos[2],length=hypotf(dx,dz);
    if(length<3){dx=a->pos[0]-pos[0];dz=a->pos[2]-pos[2];length=hypotf(dx,dz);}
    if(length<1)return 0;
    dx/=length;dz/=length;r->retry=H->frame+210;
    for(int n=0;n<4;n++){
        float sign=((i/2+n+a->flanks[side]+H->frame/720)&1)?1:-1,w=sign*(n<2?14:10);
        float bend[]={a->pos[0]+dx*3+dz*w,a->pos[1],a->pos[2]+dz*3-dx*w};
        float back[]={a->pos[0]+dx*19+dz*w*.42f,a->pos[1],a->pos[2]+dz*19-dx*w*.42f};
        if(!bp_side_node(pos,bend,r->waypoint[0]) || !bp_side_node(pos,back,r->waypoint[1]))continue;
        r->index=k;r->body=s->body;r->flag=a->identity;r->phase=1;r->deadline=H->frame+840;r->team=side;
        a->flanks[side]++;
        bot_log("policy: detour bot=%d flag=%d close=%d side=%.0f",i,k,a->close[side],w);
        return 1;
    }
    return 0;
}
static int bp_point_order(int i,const float *pos,float *goal){
    BPTeam *s=bp_team+i;int side=s->team;
    if(!bp_can_rotate(i) || soldier_health(s->body)<40)return 0;
    BPRotate *r=bp_rotate+i;
    if(bp_reinforce[i]){
        int k=bp_reinforce[i]-1;
        if(bp_recall[i]){memcpy(goal,bp_recall_goal[i],12);return 1;}
        memcpy(goal,bp_flags[k].pos,12);
        goal[0]+=(i%3-1)*2.5f;goal[2]+=((i/3)%3-1)*2.5f;
        if(H->frame-s->relief>240){
            bot_log("policy: reinforce bot=%d flag=%d",i,k);s->relief=H->frame;
        }
        return 1;
    }
    if(!r->phase)for(int k=0;k<32;k++){
        BPFlag *a=bp_flags+k;
        if(!a->valid || bp_metres(pos,a->pos)>18)continue;
        if(a->last==side && (a->alert[side].directed || a->state[side]==BP_LOSING))continue;
        if(bp_try_side(i,k,pos))break;
        if(a->state[side]==BP_TAKING || a->state[side]==BP_CONTEST){
            memcpy(goal,a->pos,12);goal[0]+=4*sinf(i*2.4f);goal[2]+=4*cosf(i*2.4f);return 1;
        }
    }
    if(!r->phase)return 0;
    if(bp_metres(pos,r->waypoint[r->phase-1])<4.5f){
        if(++r->phase>2){r->phase=0;r->retry=H->frame+720;return 0;}
        bot_log("policy: rear bot=%d flag=%d",i,r->index);
    }
    memcpy(goal,r->waypoint[r->phase-1],12);return 1;
}
