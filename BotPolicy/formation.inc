#include "formation.h"
#include "navigation_weights.h"
static BPFormation bpf_model;
static int bpf_trial;
static void bpf_init(void){
    bpf_model=(BPFormation){.arm={bp_nav_seed[0],bp_nav_seed[1]}};
    bpf_trial=GetEnvironmentVariableA("BF4_TRIAL_STOP",NULL,0)>0;
}
static BPChoice bpf_context(int i,int j,const float *p,float hp,float height,float detour,int stairs){
    BPTeam *a=bp_team+i,*b=bp_team+j;
    int intel=(a->reported && H->frame-a->reported<240) ||
              (b->reported && H->frame-b->reported<240);
    return (BPChoice){.x={1,bf_unit(hp/100),bf_unit(bp_metres(p,b->position)/32),
        bf_unit(fabsf(height)/9),intel,DRIVE(j)->enemy!=NULL,
        bf_unit(soldier_health(b->body)/100),fminf(1,fmaxf(-1,detour)),stairs}};
}
static void bpf_feedback(BPChoice *c,float reward){
    if(bpf_update(&bpf_model,c,reward) && bpf_trial){
        float *x=c->x;
        bot_log("formation: sample %d %.4f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f",
            c->join,reward,x[0],x[1],x[2],x[3],x[4],x[5],x[6],x[7],x[8]);
    }
}
