#include "coop.h"
/* BF_LEAGUE=1 explores only in the unattended harness. A normal build
   contains neither stochastic actions nor the rollout recorder. */
#if BF_LEAGUE
typedef struct{
    unsigned start;
    char *self,*mate;
    int buddy,team,seen,cover;
    float p[3],q[3],hp,mhp,dx,dz;
} BFPair;
static BFPair bf_pair[MAX_BOTS];
static int bf_recording;
#if BF_PROXY >= 0
#include "horizon.inc"
#endif
static void bf_coop_tick(void){
    static int checked;
    if(!checked){
        bf_recording=GetEnvironmentVariableA("BF4_TRIAL_STOP",NULL,0)>0;
        checked=1;
    }
    if(!bf_recording)return;
#if BF_PROXY >= 0
    bf_finish_windows();
#endif
    for(int i=0;i<H->botCount;i++){
        BFPair *w=bf_pair+i;
        if(!w->start)continue;
        unsigned elapsed=H->frame-w->start;int b=w->buddy;
        if(b>=H->botCount || elapsed>24 || !bp_active){w->start=0;continue;}
        if(DRIVE(i)->enemy)w->seen=1;
        if(DRIVE(b)->enemy)w->cover=1;
        if(elapsed<24)continue;
        unsigned at=w->start;w->start=0;
        char *a=H->bots[i],*c=H->bots[b];
        if(!a || !c || player_team(a)!=w->team || player_team(c)!=w->team ||
           player_vehicle(a) || player_vehicle(c))continue;
        int lost=player_soldier(a)!=w->self,other=player_soldier(c)!=w->mate;
        float p[3],q[3];memcpy(p,w->p,12);memcpy(q,w->q,12);
        if((!lost && !safe_read(w->self+OFF_SOLDIER_POS,p,12)) ||
           (!other && !safe_read(w->mate+OFF_SOLDIER_POS,q,12)) ||
           !sane_pos(p) || !sane_pos(q) || bp_metres(w->p,p)>7 || bp_metres(w->q,q)>7)continue;
        float gain=(p[0]-w->p[0])*w->dx+(p[2]-w->p[2])*w->dz;
        float ally=(q[0]-w->q[0])*w->dx+(q[2]-w->q[2])*w->dz;
        float hit=lost?1:bf_unit((w->hp-soldier_health(w->self))/100);
        float hurt=other?1:bf_unit((w->mhp-soldier_health(w->mate))/100);
        bot_log("coopR %u %d %.4f %.4f %.4f %.4f %.4f %d %d %d %d",
            at,i,gain,ally,bp_metres(p,q),hit,hurt,w->seen,w->cover,lost,other);
    }
}
#else
static void bf_coop_tick(void){}
#endif
static int bf_coop_decide(int i,int buddy,const float *features,const float *p,
                           const float *q,float hp,float dx,float dz,int mask){
    BotDrive *d=DRIVE(buddy);
    float x[16],prob[3];int base;
    memcpy(x,features,12*sizeof(float));
    x[12]=bf_unit(bp_metres(p,q)/16);
    x[13]=bf_unit(d->fwd);
    x[14]=d->sprint!=0;
    x[15]=bp_team[buddy].squad>0 && bp_team[buddy].squad==bp_team[i].squad;
    int act=bf_actor(x,mask,prob,&base);
    if(act<0)return -1;
#if BF_LEAGUE
    if(bf_recording){
        unsigned f=H->frame;
        float mhp=soldier_health(bp_team[buddy].body);
        if(!(mhp>0 && mhp<=150))return base;
#if BF_LEAGUE == 1
        float dice=(bf_mix(f*7307u+19937u*(i+1)+BF_SEED)>>8)*(1.f/16777216);
        act=dice<prob[0]?0:dice<prob[0]+prob[1]?1:2;
#endif
        BFPair *w=bf_pair+i;
        *w=(BFPair){.start=f,.self=bp_team[i].body,.mate=bp_team[buddy].body,
            .buddy=buddy,.team=bp_team[i].team,.hp=hp,.mhp=mhp,.dx=dx,.dz=dz};
        memcpy(w->p,p,12);memcpy(w->q,q,12);
#if BF_PROXY >= 0
        bf_begin_window(i,w);
#endif
#if BF_LEAGUE == 1
#define BF_COOP_LABEL "coopA "
#else
#define BF_COOP_LABEL "coopV "
#endif
        bot_log(BF_COOP_LABEL "%u %d %d %d %d %d %d %.7f %.7f %.7f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.4f",
           f,i,buddy,w->team,mask,base,act,prob[0],prob[1],prob[2],
           x[0],x[1],x[2],x[3],x[4],x[5],x[6],x[7],x[8],x[9],x[10],x[11],x[12],x[13],x[14],x[15],mhp);
    }
#endif
    return act;
}
