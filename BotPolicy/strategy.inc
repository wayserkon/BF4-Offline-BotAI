/* Refresh the shared front every 3 seconds. Tracks contain only dated
   reports and team spots. A vehicle is counted once regardless of crew. */
#include "command.h"
typedef struct {float infantry,opponents,vehicles,armor;int assigned;} BPFront;
#ifdef BF_FIELD
#include "strength.inc"
#else
#define bp_read_units(...) ((void)0)
#define bf_logistics(...) ((void)0)
#define bp_force_score(...) 0.f
#define bp_force_sample(...) ((void)0)
#endif
typedef struct {char *flag;int slot;unsigned since,updated;} BPIntent;
static BPIntent bp_orders[3][33];
#if defined(BF_FIELD) || defined(BP_LANE_TEST)
typedef struct {
    int from,to,goal,sign,altitude,join;
    unsigned epoch;
    char *start,*end;
} BPCorridor;
static BPCorridor bp_march[3][33];
static void bpl_reset(void);
#include "siege.inc"
#ifdef BF_FIELD
#include "relay.inc"
#endif
#include "lane_learning.inc"
#endif
static float bp_front_value(BPFront z,float deficit,float distance,int taking,
                            int contested,int engineer,int mobile,int prior,unsigned age){
    float over=fmaxf(0,z.infantry-3-z.opponents);
    float opposition=fminf(4,z.opponents);
    float armor=fminf(2,z.armor);
    float pressure=(engineer?8:-13)*armor+7*fminf(2,z.vehicles);
    float contact=opposition*(5-3*deficit)+contested*10+taking*15;
    float spread=z.assigned*(24-5*deficit)+over*5;
    float travel=distance*(mobile?.08f:.18f);
    return pressure+contact-spread-travel+deficit*12/(1+opposition+armor)+
           (prior?(age<540?32:11):0);
}
static int bp_strategy_goal(int team,int sq){
    if(team<1 || team>2 || sq<1 || sq>32)return -1;
    BPIntent *o=&bp_orders[team][sq];int k=o->slot;
    if(!o->flag || H->frame-o->updated>240 || k<0 || k>=32 || k>=g_flagN ||
       o->flag!=g_flag[k] || flag_ours(k,team) || bp_guarded(k,team))return -1;
    return k;
}
#if defined(BF_FIELD) || defined(BP_LANE_TEST)
/* Keep the axis anchored to actual flags instead of turning it with the
   soldiers. For a deep order, route through the first intervening sector
   without changing the capture objective. Never invent a waypoint. */
static BPCorridor bp_march_leg(float x,float z,int goal){
    BPCorridor m={.from=-1,.to=goal,.goal=goal};
    if(goal<0 || !bp_flags[goal].valid)return m;
    const float *end=bp_flags[goal].pos;
    float dx=end[0]-x,dz=end[2]-z,dist=hypotf(dx,dz);
    if(dist<24)return m;
    float best=170;
    for(int k=0;k<32;k++)if(k!=goal && bp_flags[k].valid){
        const float *p=bp_flags[k].pos;
        float u=p[0]-x,v=p[2]-z;
        float across=fabsf(u*dz-v*dx)/dist,along=(u*dx+v*dz)/dist;
        if(across>48 || along>fminf(96,dist*.56f))continue;
        float cost=hypotf(u,v)+.6f*across;
        if(cost<best){best=cost;m.from=k;}
    }
    if(m.from<0)return m;
    const float *p=bp_flags[m.from].pos;
    dx=end[0]-p[0];dz=end[2]-p[2];best=dist=hypotf(dx,dz);
    if(dist<40){m.from=-1;return m;}
    float here=((x-p[0])*dx+(z-p[2])*dz)/dist;
    for(int k=0;k<32;k++)if(k!=goal && k!=m.from && bp_flags[k].valid){
        float u=bp_flags[k].pos[0]-p[0],v=bp_flags[k].pos[2]-p[2];
        float t=(u*dx+v*dz)/dist;
        if(t>fmaxf(40,here+16) && t<best && fabsf(u*dz-v*dx)/dist<26){
            best=t;m.to=k;
        }
    }
    m.start=bp_flags[m.from].identity;m.end=bp_flags[m.to].identity;
    return m;
}
/* Reserve at most one already assigned squad per wave. Start biasing the
   next flag axis before the lost flag, while there is still room to split.
   No extra path jobs, new targets, or orders to soldiers on the other side. */
static int bp_gap_plan(int t,float pressure,float context[][BF_DIM]){
    BPBreakout *b=bp_breakout+t;
    BPRaidTeam *r=bp_raiders+t;
    if(!b->wave || pressure<.55f || !r->home || (unsigned)r->index>=32 ||
       !bp_flags[r->index].valid || bp_flags[r->index].identity!=r->home ||
       (unsigned)b->front>=32 || !bp_flags[b->front].valid)return -1;
    /* Neutralisation and local defence orders may leave the first enemy
       objective one sector ahead even when our home is no longer ours. */
    if(!b->isolated && (b->held!=1 || !flag_ours(r->index,t)))return -1;
    int goal=b->front==r->index?b->deep:b->front;
    if((unsigned)goal>=32 || !bp_flags[goal].valid || flag_ours(goal,t))return -1;
    const float *p=bp_flags[r->index].pos;
    BPCorridor leg=bp_march_leg(p[0],p[2],goal);
    if(!leg.start || leg.from!=r->index)return -1;
    if(b->gapWave==b->wave)return leg.to;
    int left=0,right=0,pastLeft=0,pastRight=0;
    unsigned char ready[2][33]={{0}};
    for(int i=0;i<H->botCount;i++){
        BPTeam *m=bp_team+i;
        if(!m->mobile || m->team!=t || player_vehicle(H->bots[i]))continue;
        float pos[3],length=bpl_project(leg,m->position,pos);
        int lane=bp_gate_side(pos,length);
        left+=lane<0;right+=lane>0;
        if(pos[0]>=8){pastLeft+=lane<0;pastRight+=lane>0;}
        int q=m->squad;
        if(bp_siege_role(t,q)<BP_SPLIT || !bp_siege_push(i) || DRIVE(i)->manual ||
           DRIVE(i)->enemy || bp_since_hit(i)<120)continue;
        int k=bp_raid_goal(i);
        if(k<0)k=bp_strategy_goal(t,q);
        if(k<0 || (k!=leg.to && k!=b->deep))continue;
        for(int arm=0;arm<2;arm++)
            if(bp_gap_runner(pos,2*arm-1))ready[arm][q]=1;
    }
    int side=bp_gap_side(left,right);
    if(!side && pressure>=.7f)side=bp_gap_side(pastLeft,pastRight);
    if(!side)return -1;
    int used=bpl_covered(&bpl_coverage[t][leg.from][leg.to],1+side,H->frame);
    unsigned seed=bf_mix(b->wave+t*93u);
    /* Prefer an already assigned wing. If no such runner is available,
       allow a squad still near the fork to fill an entirely vacant side. */
    int matched=0;
    for(int q=1;q<=32;q++)matched+=ready[side>0][q] && b->wing[q]==side;
    if(!matched && (pressure<.7f || (side>0?pastRight:pastLeft)))return -1;
    for(int j=0;j<32;j++){
        int q=1+(seed+j)%32;
        if(!ready[side>0][q] || (matched && b->wing[q]!=side))continue;
        float value=bpl_value(&bpl_route[1+side],context[q]);
        float odds=bp_gap_odds(pressure,value,used);
        if((bf_mix(seed+q*419u)>>8)>=16777216.f*odds)continue;
        b->gapWave=b->wave;b->gapSide=side;b->gapSquad=q;
        if(bpg_trial)bot_log("siege: gap team=%d squad=%d frame=%u from=%d to=%d wing=%d left=%d right=%d p=%.3f",
            t,q,H->frame,leg.from,leg.to,side,left,right,odds);
        return leg.to;
    }
    return -1;
}
/* Use the common flag axis even if the squad centroid is behind an
   entrance. The worker still has to find a connected, affordable path.
   A soldier split from the group cannot earn its formation bonus. */
static void bp_outer_plan(int t,float context[][BF_DIM]){
    BPRaidTeam *r=bp_raiders+t;
    float pressure=bp_siege_level(t);
    BPBreakout *b=bp_breakout+t;
    int gap=bp_gap_plan(t,pressure,context);
    for(int i=0;i<H->botCount;i++){
        BPTeam *s=bp_team+i;
        if(s->team!=t)continue;
        BPRush *u=bp_rush+i;
        u->outer=(BPCorridor){0};
        int q=s->squad,role=bp_siege_role(t,q);
        if(pressure<.45f || role<BP_SPLIT || !s->mobile || !bp_siege_push(i) ||
           !r->home || (unsigned)r->index>=32 || bp_flags[r->index].identity!=r->home ||
           !bp_flags[r->index].valid || DRIVE(i)->manual || player_vehicle(H->bots[i]))continue;
        int goal=bp_raid_goal(i);
        if(goal<0)goal=bp_strategy_goal(t,q);
        if(goal<0 || goal==r->index)continue;
        const float *origin=bp_flags[r->index].pos;
        BPCorridor a=bp_march_leg(origin[0],origin[2],goal);
        if(!a.start || a.from!=r->index)continue;
        float pos[3],len=bpl_project(a,s->position,pos);
        int sign=pos[2]>0?1:-1,assigned=bp_breakout[t].wing[q];
        if(gap==a.to && q==b->gapSquad &&
           bp_gap_runner(pos,b->gapSide) && !DRIVE(i)->enemy && bp_since_hit(i)>=120){
            a.sign=b->gapSide;a.epoch=H->frame;u->outer=a;u->spawn=bp_spawned[i];
            continue;
        }
        if(fabsf(pos[1])>9 || fabsf(pos[2])<23)continue;
        float x[BF_DIM];memcpy(x,context[q],sizeof x);
        x[3]=sign;
        float value=bpl_value(&bpl_route[1+sign],x)-bpl_value(&bpl_route[1+assigned],x);
        int used=bpl_covered(&bpl_coverage[t][a.from][a.to],sign+1,H->frame);
        float odds=bp_outer_odds(pos[2],pos[0],len,pressure,role,value,used);
        unsigned seed=bf_mix(bp_breakout[t].wave+bp_spawned[i]*953u+i*1733u);
        if((seed>>8)>=16777216.f*odds)continue;
        a.sign=sign;a.epoch=H->frame;u->outer=a;u->spawn=bp_spawned[i];
        if(bpg_trial)bot_log("siege: outer team=%d squad=%d b=%d frame=%u goal=%d assigned=%d wing=%d p=%.3f",
            t,q,i,H->frame,goal,assigned,sign,odds);
    }
}
static const BPCorridor *bp_outer_order(int i,int goal){
    BPRush *u=bp_rush+i;
    BPCorridor *a=&u->outer;
    if(!a->sign || goal!=a->goal || H->frame-a->epoch>210 || u->spawn!=bp_spawned[i] ||
       bp_siege_role(u->side,u->squad)<BP_SPLIT || !bp_siege_push(i) ||
       !bp_flags[a->from].valid || !bp_flags[a->to].valid ||
       a->start!=bp_flags[a->from].identity || a->end!=bp_flags[a->to].identity)return NULL;
    return a;
}
static BPFlank bp_flank_axis(int i,const float *p){
    BPTeam *s=bp_team+i;
    int t=s->team,q=s->squad;
    BPFlank none={0};
    if(bp_siege_role(t,q)<BP_SPLIT || bp_since_hit(i)<105 || DRIVE(i)->manual ||
       !s->mobile || (s->medic && (s->human || s->partner)))return none;
    float drive=bp_siege_push(i);
    if(!(drive>.18f))return none;
    int goal=bp_raid_goal(i);
    if(goal<0)goal=bp_strategy_goal(t,q);
    if(goal<0)return none;
    const BPCorridor *a=bp_outer_order(i,goal);
    if(!a)a=&bp_march[t][q];
    if(!a->sign || a->goal!=goal || !a->start || !a->end ||
       (unsigned)a->from>=32 || (unsigned)a->to>=32 ||
       !bp_flags[a->from].valid || !bp_flags[a->to].valid ||
       a->start!=bp_flags[a->from].identity || a->end!=bp_flags[a->to].identity)return none;
    float v[3],len=bpl_project(*a,p,v);
    if(!(len>=65 && v[0]>=-22 && v[0]<len-26 && v[2]*a->sign>=9 &&
         fabsf(v[1])<5 && fabsf(v[2])<68))return none;
    float *u=bp_flags[a->from].pos,*w=bp_flags[a->to].pos;
    return (BPFlank){(w[0]-u[0])/len,(w[2]-u[2])/len,drive};
}
#endif
#ifdef BF_FIELD
static BPFlank bp_flank_window(int i,const float *p){
    BPTeam *s=bp_team+i;
    BPFlank a=bp_flank_axis(i,p);
    if(!a.drive || bp_since_hit(i)<150 || !(soldier_health(s->body)>=64))return (BPFlank){0};
    BPLRun *r=&bpl_runs[s->team][s->squad];
    float value=r->since && H->frame-r->since<720 && r->leg.sign?
        bpl_value(&bpl_route[1+r->leg.sign],r->x):.5f;
    unsigned seed=bf_mix(1879u*i+bp_spawned[i]*457u+H->frame/150);
    int keep=bp_focus_roll(a,value,seed);
#ifdef BP_NAV_RECORD
    static unsigned recorded[MAX_BOTS];
    if(recorded[i]!=seed){
        recorded[i]=seed;
        bot_log("siege: focus b=%d frame=%u team=%d squad=%d keep=%d drive=%.3f value=%.3f",
                i,H->frame,s->team,s->squad,keep,a.drive,value);
    }
#endif
    return keep?a:(BPFlank){0};
}
static int bp_crosses_flank(int i,const float *p,const float *dest){
    if(!bp_rush[i].outer.sign)return 0;
    int goal=bp_raid_goal(i);
    if(goal<0)goal=bp_strategy_goal(bp_team[i].team,bp_team[i].squad);
    const BPCorridor *a=bp_outer_order(i,goal);
    if(!a)return 0;
    float one[3],two[3];
    bpl_project(*a,p,one);bpl_project(*a,dest,two);
    return bp_outer_recall(one[0],two[0],one[2],two[2]);
}
static void bp_march_plan(int t){
    BPCorridor legs[33]={0};BPWave squad[33]={0};float sx[33]={0},sz[33]={0};
    float lateral[33]={0},context[33][BF_DIM]={{0}};
    for(int i=0;i<H->botCount;i++){
        BPTeam *s=bp_team+i;int q=s->squad;
        if(!s->mobile || s->team!=t || q<1 || q>32 || DRIVE(i)->manual ||
           player_vehicle(H->bots[i]))continue;
        sx[q]+=s->position[0];sz[q]+=s->position[2];
        squad[q].n++;squad[q].odds+=bf_unit(soldier_health(s->body)/100.f);
        context[q][6]+=DRIVE(i)->enemy || bp_since_hit(i)<120;
        context[q][7]+=s->medic!=0;
    }
    for(int q=1;q<=32;q++)if(squad[q].n){
        int n=squad[q].n;
        BPCorridor a=bp_march_leg(sx[q]/n,sz[q]/n,bp_strategy_goal(t,q));
        if(!a.start || !a.end)continue;
        legs[q]=a;
        const float *p=bp_flags[a.from].pos,*g=bp_flags[a.to].pos;
        float dx=g[0]-p[0],dz=g[2]-p[2];
        lateral[q]=((sx[q]-n*p[0])*dz-(sz[q]-n*p[2])*dx)/fmaxf(1,hypotf(dx,dz));
        float *x=context[q];
        x[0]=1;x[1]=bf_unit(n*.2f);x[2]=squad[q].odds/n;
        x[3]=fmaxf(-1,fminf(1,lateral[q]/(26*n)));
        x[4]=fmaxf(-1,fminf(1,(g[1]-p[1])/9));
        x[5]=bf_unit(hypotf(sx[q]/n-g[0],sz[q]/n-g[2])/180);
        x[6]/=n;x[7]/=n;x[8]=bp_siege_level(t);
        if(bp_siege_role(t,q)){
            legs[q].sign=bp_breakout[t].wing[q];squad[q].n=0;continue;
        }
        BPLCoverage *c=&bpl_coverage[t][a.from][a.to];
        for(int arm=0;arm<3;arm++){
            float value=bpl_value(bpl_route+arm,x);
            squad[q].value[arm]=.56f*value-.21f*bpl_covered(c,arm,H->frame);
        }
    }
    for(int q=1;q<=32;q++)if(legs[q].start && squad[q].n){
        signed char wing[33]={0};BPWave wave[33]={0};
        for(int j=q;j<=32;j++)if(legs[j].start==legs[q].start && legs[j].end==legs[q].end){
            BPCorridor old=bp_march[t][j];
            if(old.start==legs[j].start && old.end==legs[j].end)wing[j]=(signed char)old.sign;
            wave[j]=squad[j];squad[j].n=0;
        }
        bp_march_wings(wave,lateral,wing,1777u*t+409u*legs[q].from+89u*legs[q].to+H->frame/1800);
        for(int j=q;j<=32;j++)if(wave[j].n)legs[j].sign=wing[j];
    }
    for(int q=1;q<=32;q++)if(legs[q].start)bpl_begin(t,q,legs+q,context[q]);
    memcpy(bp_march[t],legs,sizeof legs);
    bp_outer_plan(t,context);
}
static BPCorridor *bp_march_order(int t,int q,int goal){
    if(t<1 || t>2 || q<1 || q>32 || goal<0 || bp_siege_role(t,q))return NULL;
    BPCorridor *m=&bp_march[t][q];
    return m->sign && m->goal==goal && m->start==bp_flags[m->from].identity &&
        m->end==bp_flags[m->to].identity && bp_flags[m->from].valid && bp_flags[m->to].valid?m:NULL;
}
/* Keep a long, navigable destination for the attacking wave. Otherwise
   repeated short local decisions around our last flag can consume the
   entire order. Leave active fights, rescues and close approaches alone. */
static int bp_break_march(int i,const float *p){
    int raid=bp_raid_goal(i);
    float push=raid>=0?1:bp_siege_push(i);
    if(!g_nav || g_navBuilding)return 0;
    BPTeam *s=bp_team+i;
    int t=s->team,q=s->squad,role=bp_siege_role(t,q);
    int k=raid>=0?raid:bp_strategy_goal(t,q);
    int march=raid<0 && bp_active && bp_march_order(t,q,k)!=NULL;
    if(!march && (push<.24f || (!role && raid<0)))return 0;
    BPBreakout *b=bp_breakout+t;
    int escort=s->medic && s->partner && raid<0;
    if(escort && (unsigned)(s->partner-1)<H->botCount &&
       bp_crosses_flank(i,p,bp_team[s->partner-1].position))escort=0;
    if(escort || (s->medic && s->human) || g_aimPtOn[i]>1 ||
       g_prone[i] || g_passive[i] || g_inject[i].n || g_repVeh[i] || g_hideVeh[i] ||
       g_rocketVeh[i] || g_gliding[i] || g_boardUntil[i] || g_inCover[i] ||
       g_giveOn[i] || g_placeAt[i] || g_reviving[i] || g_nadeAt[i] || bp_recall[i] ||
       DRIVE(i)->manual || DRIVE(i)->enemy || DRIVE(i)->nact || H->frame<DRIVE(i)->reloadUntil ||
       bp_since_hit(i)<105 || soldier_health(s->body)<45 || bf_exit[i].until)return 0;
    if(k<0 || (raid<0 && bp_metres(p,bp_flags[k].pos)<32))return 0;
    float pGo=(role==BP_RAID?.74f:role==BP_FRONT?.48f:.35f)+.58f*push;
    if(role>=BP_SPLIT && b->wing[q])pGo=fmaxf(pGo,.76f+.23f*push);
    if(!march && raid<0 && (bf_mix(b->wave+373u*i)%1000)>=1000*pGo)return 0;
    if(g_secFlag[i]>=0 && g_secFlag[i]<32 && bp_flags[g_secFlag[i]].valid &&
        bp_flags[g_secFlag[i]].state[t]==BP_TAKING &&
        bp_metres(p,bp_flags[g_secFlag[i]].pos)<14)return 0;
    /* Feed the ordinary path planner. Never steer directly through walls. */
    return bp_retask(i,bp_flags[k].pos);
}
#endif
static int bp_sector(const float *p,float radius){
    int best=-1;
    for(int k=0;k<32;k++){
        BPFlag *a=bp_flags+k;
        if(!a->valid || fabsf(a->pos[1]-p[1])>15)continue;
        float d=bp_metres(p,a->pos);
        if(d<radius){radius=d;best=k;}
    }
    return best;
}
static void bp_brief(int side,BPFront *z,int gap,float centreX,float centreZ,float *progress){
    BPCommand *c=bp_command+side;unsigned f=H->frame;
    int native=bp_occupied(side);
    if(!c->ready || c->native!=native || c->since>f){
        *c=(BPCommand){.ready=1,.native=native,.main=-1,.other=-1,.rescue=-1};
        bot_log("command: side=%d source=%s",side,native?"native":"planner");
    }
    BPDirective *d=bp_directive+side;
    int k0=d->slot;
    if(d->holder && ((unsigned)k0>=32 || !bp_flags[k0].valid ||
       !bp_directed(side,k0,bp_flags[k0].identity,d->defend,f) ||
       !!(flag_ours(k0,side) || bp_guarded(k0,side))!=d->defend))
        *d=(BPDirective){0};
    float score[32],danger=0;int rescue=-1;
    for(int k=0;k<32;k++){
        score[k]=-INFINITY;
        BPFlag *a=bp_flags+k;if(!a->valid)continue;
        BPAlert *alert=a->alert+side;
        float reinforcements=alert->model && alert->review>=f?fminf(4,alert->budget):0;
        float pressure=alert->contacts+2*z[k].armor-z[k].infantry*.36f+reinforcements;
        if(bp_guarded(k,side)){
            if(a->state[side]==BP_LOSING)pressure+=4;
            if((a->alert[side].directed || a->state[side]==BP_LOSING) && pressure>danger){
                danger=pressure;rescue=k;
            }
            continue;
        }
        if(flag_ours(k,side))continue;
        int taking=a->state[side]==BP_TAKING,contest=a->state[side]==BP_CONTEST;
        progress[k]=bp_progress(z[k].infantry,z[k].opponents,z[k].vehicles,z[k].armor,gap,taking,contest);
        float distance=hypotf(a->pos[0]-centreX,a->pos[2]-centreZ);
        float prior=c->objective==a->identity?(f-c->since<720?18:6):0;
        score[k]=prior+BP_COMMAND_LIVE*11*progress[k]+8*taking+5*contest+3*fminf(2,z[k].vehicles)-
            5*fminf(2,z[k].armor)-.046f*distance-2*fmaxf(0,z[k].infantry-7)+
            (gap>0?7/(1+z[k].opponents):2*fminf(3,z[k].opponents));
        score[k]+=bp_force_score(side,0,z[k],k,distance,gap);
    }
    unsigned seed=f/540+side*1097u;
    int primary=native?(d->holder && !d->defend?d->slot:-1):bp_pick_front(score,-1,seed,3.1f);
    if(native && d->holder && d->defend)rescue=d->slot;
    bp_force_sample(side,0,z,primary,primary<0?0:
        hypotf(bp_flags[primary].pos[0]-centreX,bp_flags[primary].pos[2]-centreZ),gap);
    int other=native?-1:bp_pick_front(score,primary,seed+43,2.6f);
    if(primary!=c->main || rescue!=c->rescue){
        if(primary!=c->main)c->since=f;
        c->pending=!native;
        bot_log("command: side=%d native=%d main=%d alternate=%d relief=%d predicted=%.3f",
            side,native,primary,other,rescue,primary>=0?progress[primary]:0);
    }
    c->main=primary;c->other=other;c->rescue=rescue;
    c->objective=primary<0?NULL:bp_flags[primary].identity;
}
static void bp_strategy(void){
    static unsigned at;
    unsigned f=H->frame;
#ifdef BF_FIELD
    static uint64_t level;
    uint64_t map=current_level();
    if(level!=map || f<at){
        bp_siege_reset();level=map;at=0;
    }
#endif
    if(f-at<180 || g_flagN<2)return;
    at=f;
    for(int side=1;side<=2;side++){
        BPFront z[32]={0};
        struct {int count,engineer,ride,busy;float x,y,hp;} group[33]={0};
        float cx=0,cz=0,progress[32]={0};int units=0;
        char *seen[MAX_BOTS+256];int n=0,held=0,other=0,total=0;
        for(int k=0;k<32;k++)if(bp_flags[k].valid){
            total++;held+=!!flag_ours(k,side);other+=!!flag_ours(k,3-side);
        }
        if(total<2)continue;
        for(int i=0;i<H->botCount;i++){
            BPTeam *s=bp_team+i;
            if(s->team!=side)continue;
            int sq=s->squad,k;
            const float *p=s->position;float vp[3];
            char *v=player_vehicle(H->bots[i]);
            if(v){
                if(!vehicle_pos(v,vp) || !sane_pos(vp))continue;
                p=vp;
                int j=0;while(j<n && seen[j]!=v)j++;
                if(j==n){
                    seen[n++]=v;k=bp_sector(p,65);
                    if(k>=0)z[k].vehicles++;
                }
            }else if(!s->mobile)continue;
            if(sq<1 || sq>32)continue;
            cx+=p[0];cz+=p[2];units++;
            group[sq].hp+=s->body?soldier_health(s->body):75;
            group[sq].busy+=DRIVE(i)->enemy!=NULL || bp_since_hit(i)<105;
            group[sq].x+=p[0];group[sq].y+=p[2];group[sq].count++;
            group[sq].engineer|=(BOT_CLASS(i)&3)==1;
            group[sq].ride|=v!=NULL;
        }
        for(int i=0;i<bp_walk_count;i++)if(bp_walk[i].team==side){
            int k=bp_sector(bp_walk[i].pos,43);
            if(k>=0)z[k].infantry++;
        }
        n=0;
        for(int j=0;j<bp_mark_count+H->botCount;j++){
            char *id;const float *p;int armor=0;
            if(j<bp_mark_count){
                BPMarker *m=bp_marks+j;
                if(m->team!=side || m->until<=f || f-m->recorded>150)continue;
                armor=m->armor;id=armor?m->entity:m->owner;p=m->pos;
            }else{
                BPTeam *s=bp_team+j-bp_mark_count;
                if(s->team!=side || !s->reported || f-s->reported>150)continue;
                id=s->reported_enemy;p=s->contact;
            }
            int k=bp_sector(p,armor?68:43);if(k<0 || !id)continue;
            int h=0;while(h<n && seen[h]!=id)h++;
            if(h<n)continue;
            seen[n++]=id;
            if(armor)z[k].armor++;else z[k].opponents++;
        }
        float deficit=(other-held)/(float)total;
#ifdef BF_FIELD
        bpl_review(side);
        bp_break_plan(side,total,held,other,z,cx/fmaxf(1,units),cz/fmaxf(1,units));
        bp_raid_update(side,z);
#endif
        if(!units){
#ifdef BF_FIELD
            memset(bp_march[side],0,sizeof bp_march[side]);
#endif
            continue;
        }
        bp_read_units(side);
        bf_logistics(side);
        bp_brief(side,z,other-held,cx/units,cz/units,progress);
        BPCommand *command=bp_command+side;
        for(int sq=1;sq<=32;sq++){
            BPIntent *o=&bp_orders[side][sq];int count=group[sq].count;
            if(!count){*o=(BPIntent){0};continue;}
            float scores[32],pressure=group[sq].busy/(float)count;
            float readiness=bp_authority(count,group[sq].hp/count,pressure,bp_captain[side][sq]!=NULL);
            for(int k=0;k<32;k++){
                scores[k]=-INFINITY;
                BPFlag *a=bp_flags+k;
                if(!a->valid || flag_ours(k,side) || bp_guarded(k,side))continue;
                float d=hypotf(a->pos[0]-group[sq].x/count,a->pos[2]-group[sq].y/count);
                float value=bp_front_value(z[k],deficit,d,a->state[side]==BP_TAKING,
                    a->state[side]==BP_CONTEST,group[sq].engineer,group[sq].ride,
                    a->identity==o->flag,f-o->since);
                float direction=k==command->main?(command->native?74.f:22.f):k==command->other?10.f:0;
                value+=bp_force_score(side,sq,z[k],k,d,other-held);
#ifdef BF_FIELD
                value+=bp_siege_target(side,sq,k,z[k],o);
#endif
                scores[k]=value+readiness*direction+BP_COMMAND_LIVE*6*progress[k]-
                    (1-readiness)*d*.09f+pressure*(a->identity==o->flag?10:0);
            }
            int best=bp_pick_front(scores,-1,side*191u+sq*113u+f/540,2.8f);
            bp_force_sample(side,sq,z,best,best<0?0:hypotf(bp_flags[best].pos[0]-group[sq].x/count,
                bp_flags[best].pos[2]-group[sq].y/count),other-held);
            if(best<0){*o=(BPIntent){0};continue;}
            BPFront *a=z+best;
            if(o->flag!=g_flag[best]){
                *o=(BPIntent){g_flag[best],best,f,f};
                bot_log("strategy: side=%d squad=%d flag=%d owned=%d enemy=%d foot=%.0f seen=%.0f vehicles=%.0f spotted=%.0f",
                    side,sq,best,held,other,a->infantry,a->opponents,a->vehicles,a->armor);
            }
            o->updated=f;a->assigned++;
        }
#ifdef BF_FIELD
        bp_march_plan(side);
#endif
    }
}
