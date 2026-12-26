/* Decisions are longitudinal only. The route planner retains the wheel. */
#include "pace.h"
typedef struct {
    BFHistory history;
    char *body,*other;
    float x,z,dx,dz;
    int team,buddy,action,slow;
    unsigned at;
} BFPace;
static BFPace bf_pace[MAX_BOTS];
#include "coop.inc"

/* Measure delayed outcomes in the unattended trial process only. No player
   positions, names or inputs are written to the trial stream. */
static void bf_outcome(int i,BPTeam *s,BotDrive *d){
    static int trial=-1;
    if(trial<0)trial=GetEnvironmentVariableA("BF4_TRIAL_STOP",NULL,0)>0;
    if(!trial)return;
    typedef struct {char *body;unsigned start;float x,z,dx,dz,hp;int action,contact;} Watch;
    static Watch pending[MAX_BOTS];
    Watch *w=pending+i;
    unsigned f=H->frame;
    if(w->start){
        if(d->enemy)w->contact=1;
        if(!s->mobile || s->body!=w->body || f-w->start>90){
            bot_log("field: interrupted b=%d plan=%d",i,w->action);w->start=0;
        }else if(f-w->start>=72){
            float gain=(s->position[0]-w->x)*w->dx+(s->position[2]-w->z)*w->dz;
            bot_log("field: followup b=%d plan=%d forward=%.2f hurt=%d contact=%d",
                i,w->action,gain,soldier_health(s->body)<w->hp-1,w->contact);
            w->start=0;
        }
    }
    BFPace *u=bf_pace+i;
    if(!w->start && u->at==f && u->body && u->action>=0)
        *w=(Watch){s->body,f,u->x,u->z,u->dx,u->dz,soldier_health(s->body),u->action,0};
}

static int bf_observe_pace(int i,BotDrive *d,BPTeam *s,BFPace *u){
    unsigned f=H->frame;
    float p[3],q[3],hp=soldier_health(s->body);
    if(!(hp>=44 && hp<=150) || !safe_read(s->body+OFF_SOLDIER_POS,p,12) || !sane_pos(p))return 0;
    float dx=d->tx-p[0],dz=d->tz-p[2],len=hypotf(dx,dz);
    if(!(len>7))return 0;
    dx/=len;dz/=len;
    int buddy=-1,pending=0,active=0;
    float rank=99,range=36,risk=0;
    for(int j=0;j<H->botCount;j++){
        BPTeam *m=bp_team+j;
        if(!m->mobile || m->team!=s->team)continue;
        float dist=bp_metres(m->position,p);
        if(dist>28 || fabsf(m->position[1]-p[1])>3)continue;
        if(j!=i && dist<=15){
            float cost=dist+(m->squad==s->squad?0:4)+(m->body==u->other?0:6);
            if(cost<rank){rank=cost;buddy=j;}
        }
        if(!m->reported || f-m->reported>=155 || fabsf(m->contact[1]-p[1])>3.5f)continue;
        float x=m->contact[0]-p[0],z=m->contact[2]-p[2],r=hypotf(x,z);
        if(r<5 || r>36 || x*dx+z*dz<.55f*r)continue;
        float confidence=(1-(f-m->reported)/175.f)*(.55f+.45f*(1-r/36));
        if(confidence>risk){risk=confidence;range=r;}
    }
    if(buddy<0)return 0;
    BPTeam *m=bp_team+buddy;
    if(m->body!=player_soldier(H->bots[buddy]) || !safe_read(m->body+OFF_SOLDIER_POS,q,12) ||
       !sane_pos(q) || bp_metres(p,q)>16 || fabsf(q[1]-p[1])>3)return 0;
    float goal[]={p[0]+dx*fminf(24,len),p[1],p[2]+dz*fminf(24,len)};
    for(int k=0;k<16;k++){
        BFArea *z=bf_zones+k;
        if(z->team!=s->team || z->kind!=BF_SMOKE || f>=z->end ||
           !bf_cloud(p,goal,z->p,5.7f))continue;
        if(f>=z->start)active=1;else if(z->start-f<=120)pending=1;
        if(!risk)range=fmaxf(5,bp_metres(z->p,p));
    }
    if(!risk && !pending && !active)return 0;
    if(u->other!=m->body || u->buddy!=buddy || f-u->at!=24 || dx*u->dx+dz*u->dz<.88f)
        u->history.count=0;
    float advance=u->history.count?bf_unit(((p[0]-u->x)*dx+(p[2]-u->z)*dz)/2.35f):d->sprint?.94f:.56f;
    float row[]={bf_unit(.5f+((q[0]-p[0])*dx+(q[2]-p[2])*dz)/32),advance,bf_unit(hp/100),
        risk,bf_unit(range/36),DRIVE(buddy)->enemy!=NULL,pending && !active,active};
    bf_append(&u->history,row);
    float x[12];
    if(!bf_features(&u->history,x))return 0;
    int plan=bf_coop_decide(i,buddy,x,p,q,hp,dx,dz,u->slow>=2);
    if(plan<0)return 0;
    /* Never string together more than two cautious intervals. */
    if(plan==0 && u->slow>=2)plan=1;
    u->slow=plan==0?u->slow+1:0;
    u->body=s->body;u->team=s->team;u->other=m->body;u->buddy=buddy;
    u->action=plan;u->at=f;u->dx=dx;u->dz=dz;u->x=p[0];u->z=p[2];
    int changed=plan==0 || (plan==2)!=!!d->sprint;
    bot_log("field: pace b=%d plan=%d history=%u smoke=%d changed=%d",i,plan,u->history.count,active,changed);
    return 1;
}
static int bf_advance(int i,BotDrive *d,BPTeam *s){
    BFPace *u=bf_pace+i;unsigned f=H->frame;
    if(u->team!=s->team || u->body!=s->body || f-u->at>24)*u=(BFPace){0};
    if(!bp_active || !s->mobile || !s->front || d->mode!=3 || d->manual || d->enemy ||
       d->nact || d->fwd<.9f || fabsf(d->turn)>.25f || fabsf(d->strafe)>.1f ||
       g_inCover[i] || g_giveOn[i] || g_placeAt[i] || g_boardUntil[i] || g_gliding[i] ||
       g_prone[i] || g_hold[i] || g_reviving[i] || g_aimPtOn[i] || g_nadeAt[i] ||
       g_inject[i].n || g_rocketVeh[i] || g_hideVeh[i] || g_repVeh[i] || g_passive[i] ||
       f<d->reloadUntil || f<d->sideUntil || f<d->backUntil || f<d->jumpUntil ||
       f<d->vaultUntil || f<d->nudgeUntil || bf_exit[i].until || bp_since_hit(i)<100 ||
       f-g_trapAt[i]>180 || s->body!=player_soldier(H->bots[i]) || player_vehicle(H->bots[i])){
        u->body=NULL;return 0;
    }
    if((f+7*i)%24==0 && !bf_observe_pace(i,d,s,u)){u->body=NULL;return 0;}
    if(!u->body || f-u->at>=24 || u->buddy>=H->botCount ||
       !bp_team[u->buddy].mobile || bp_team[u->buddy].body!=u->other)return 0;
    /* Normal advance should preserve an existing sprint on clear ground. */
    if(u->action!=1)d->sprint=u->action==2;
    if(!u->action)d->fwd=.29f;
    return 1;
}
