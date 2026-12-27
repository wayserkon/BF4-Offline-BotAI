#include "formation.h"
#include "navigation_weights.h"
static BPFormation bpf_model;
static int bpf_trial;
typedef struct {char *body;unsigned until;int side,squad;char *mate;} BPSeparated;
static BPSeparated bpf_split[MAX_BOTS];
static int bpf_reunion(int i,int j){
    BPSeparated *last=bpf_split+i;
    BPTeam *a=bp_team+i,*b=bp_team+j;
    return last->body==a->body && last->mate && last->mate==b->body &&
           last->side==a->team && a->team==b->team && last->squad==a->squad &&
           a->squad>0 && a->squad==b->squad && H->frame<last->until;
}
static void bpf_init(void){
    bpf_model=(BPFormation){.arm={bp_nav_seed[0],bp_nav_seed[1]}};
    memset(bpf_split,0,sizeof bpf_split);
    bpf_trial=GetEnvironmentVariableA("BF4_TRIAL_STOP",NULL,0)>0;
}
static BPChoice bpf_context(int i,int j,const float *p,float hp,float height,float detour,int stairs){
    BPTeam *a=bp_team+i,*b=bp_team+j;
    int intel=(a->reported && H->frame-a->reported<240) ||
              (b->reported && H->frame-b->reported<240);
    BPChoice c={.x={1,bf_unit(hp/100),bf_unit(bp_metres(p,b->position)/32),
        bf_unit(fabsf(height)/9),intel,DRIVE(j)->enemy!=NULL,
        bf_unit(soldier_health(b->body)/100),fminf(1,fmaxf(-1,detour)),stairs}};
    int nearby=0;
    for(int k=0;k<H->botCount;k++)if(k!=i && bp_team[k].team==a->team &&
       bp_team[k].mobile && bp_metres(bp_team[k].position,p)<7)nearby++;
    int split=bpf_reunion(i,j);
    float x[]={c.x[1],c.x[2],c.x[3],c.x[4],c.x[5],c.x[6],c.x[7],c.x[8],
        bf_unit(nearby/4.f),a->medic || b->medic,bf_unit(1-fabsf(height)*.045f),split};
    c.prior=bpf_prior(x);
#if defined(BP_ADVISOR) && defined(BF_FIELD)
    if(a->team==b->team && a->squad==b->squad && (unsigned)(a->team-1)<2 && (unsigned)(a->squad-1)<32){
        BPCorridor *leg=&bp_march[a->team][a->squad];
        if(leg->epoch && H->frame-leg->epoch<=540 && leg->goal==bp_strategy_goal(a->team,a->squad))
            c.prior+=.15f*leg->join;
    }
#endif
#if BPF_PAIRED
    c.prior+=.4f*(BPF_RETURN(join,c.x)-BPF_RETURN(split,c.x));
#endif
    return c;
}
static void bpf_record(int i,int j,BPChoice c){
    if(!c.valid || (unsigned)j>=H->botCount)return;
    BPTeam *a=bp_team+i;
    if(!c.join)bpf_split[i]=(BPSeparated){a->body,H->frame+850,a->team,a->squad,bp_team[j].body};
    else if(c.x[2]<.32f)bpf_split[i].until=0;
}
static void bpf_feedback(BPChoice *c,float reward){
    if(bpf_update(&bpf_model,c,reward) && bpf_trial){
        float *x=c->x;
        bot_log("formation: sample %d %.4f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f",
            c->join,reward,x[0],x[1],x[2],x[3],x[4],x[5],x[6],x[7],x[8]);
    }
}
