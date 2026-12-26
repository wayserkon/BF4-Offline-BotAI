#include "route_field.h"
#include "formation.inc"
#include "wall.inc"
static BPRGrid bpr_grid;
typedef struct {
    char *body;
    int side,sq,lane,best,reached;
    unsigned active,seen,progress,avoid[3],report;
    float aim[3],prior;
    BPChoice choice;
    int started;
    unsigned decision;
    float hp;
} BPRWalk;
static BPRWalk bpr_walk[MAX_BOTS];
static int bpr_trial;
static void bpr_start(void){
    static unsigned serial;
    if(!g_nav || g_navBuilding || g_nav->serial==serial)return;
    serial=g_nav->serial;
    bpf_init();
    bpc_reset();
    bpg_trial=bpf_trial;
    bp_wall_init();
    free(bpr_grid.nodes);bpr_grid=(BPRGrid){0};
    memset(bpr_walk,0,sizeof bpr_walk);
    char path[100];snprintf(path,sizeof path,"BotMod_routes_%s.bin",g_navName);
    FILE *f=fopen(path,"rb");
    if(!f)return;
    bpr_trial=GetEnvironmentVariableA("BF4_TRIAL_STOP",NULL,0)>0;
    if(bpr_load(&bpr_grid,f,g_navName))
        bot_log("routes: %s states=%u lanes=%u",g_navName,bpr_grid.h.rows,bpr_grid.h.lanes);
    fclose(f);
}
static int bpr_target(int k){
    float q[3],*p=bpr_grid.h.goal;
    return bpr_grid.nodes && flag_pos(k,q) && fabsf(q[1]-p[1])<1.6f && bp_metres(p,q)<3;
}
static int bpr_order(int i,const float *pos,int k){
    if(!bpr_grid.nodes || !g_nav || g_navBuilding || !bp_active || !bpr_target(k))return 0;
    BotDrive *d=DRIVE(i);BPTeam *m=bp_team+i;
    int side=m->team,sq=player_squad(H->bots[i]);
    unsigned f=H->frame;
    BPRWalk *s=bpr_walk+i;
    if(side<1 || side>2 || !br_free(i,side) || d->nact || g_aimPtOn[i]>1 || flag_ours(k,side))return 0;
    if(s->body!=m->body || s->side!=side || s->sq!=sq || f-s->seen>210)
        *s=(BPRWalk){.body=m->body,.side=side,.sq=sq,.lane=-1,.prior=pos[1]};
    if(f-s->seen>30)s->choice.valid=0;
    s->seen=f;
    float *goal=bpr_grid.h.goal;
    if(fabsf(pos[1]-goal[1])<1.5f && bp_metres(pos,goal)<5){
        bpf_feedback(&s->choice,1);
        if(!s->reached && bpr_trial && s->lane>=0)bot_log("routes: arrival b=%d team=%d lane=%d climbed=%.1f",i,side,s->lane,pos[1]-s->prior);
        s->reached=1;
        return bp_retask(i,goal);
    }
    int node=bpr_near(&bpr_grid,pos);
    if(node<0)return 0;
    BPRNode *n=bpr_grid.nodes+node;
    if(s->choice.valid && s->lane>=0 && f-s->decision>=165){
        float gain=(s->started-(int)(n->way[s->lane]&65535))/120.f;
        bpf_feedback(&s->choice,bf_unit(gain)*(1-bf_unit((s->hp-soldier_health(m->body))/100)));
    }
    if(s->lane>=0 && (f-s->progress>180 || bpr_next(&bpr_grid,node,s->lane)<0)){
        if(bpr_trial)bot_log("routes: retry b=%d lane=%d at=%.1f,%.1f,%.1f",i,s->lane,pos[0],pos[1],pos[2]);
        bpf_feedback(&s->choice,0);
        s->avoid[s->lane]=f+600;s->lane=-1;
    }
    if(s->lane<0){
        int peer=-1;float range=35;
        for(int j=0;j<H->botCount;j++){
            BPRWalk *w=bpr_walk+j;
            if(i==j || !sq || w->side!=side || w->sq!=sq || w->lane<0 ||
               f-w->seen>90 || !bp_team[j].mobile || w->body!=bp_team[j].body)continue;
            float dist=bp_metres(pos,bp_team[j].position);
            if(dist<range){range=dist;peer=j;}
        }
        int pick[2]={-1,-1},mask=0;float best[2]={1150,1150};
        for(int a=0;a<(int)bpr_grid.h.lanes;a++){
            if(s->avoid[a]>f || bpr_next(&bpr_grid,node,a)<0)continue;
            float score=(n->way[a]&65535)+bf_mix(i*337u+a*517u+f/600)%65;
            for(int j=0;j<H->botCount;j++){
                BPRWalk *w=bpr_walk+j;
                if(i==j || w->side!=side || w->lane!=a || f-w->seen>90 || !bp_team[j].mobile)continue;
                score+=18;
            }
            int arm=peer>=0 && bpr_walk[peer].lane==a;
            if(score<best[arm]){best[arm]=score;pick[arm]=a;mask|=1<<arm;}
        }
        if(!mask)return 0;
        s->choice=(BPChoice){0};
        s->hp=soldier_health(m->body);
        if(mask==3)s->choice=bpf_context(i,peer,pos,s->hp,goal[1]-pos[1],(best[1]-best[0])/400,1);
        float roll=(bf_mix(f+i*13451u+99)>>8)/16777216.f;
        s->lane=pick[bpf_pick(&bpf_model,&s->choice,mask,roll)];
        bpf_record(i,peer,s->choice);
        s->started=n->way[s->lane]&65535;s->decision=f;
        s->best=65535;s->progress=f;
    }
    int cost=n->way[s->lane]&65535;
    if(cost+6<s->best){s->best=cost;s->progress=f;}
    if(!bpr_aim(&bpr_grid,node,s->lane,s->aim))return 0;
    if(bpr_trial && f-s->report>=120){
        bot_log("routes: go b=%d team=%d sq=%d lane=%d cost=%d at=%.1f,%.1f,%.1f aim=%.1f,%.1f,%.1f",
            i,side,sq,s->lane,cost,pos[0],pos[1],pos[2],s->aim[0],s->aim[1],s->aim[2]);
        s->report=f;
    }
    s->active=f;
    if(f-s->progress<=110)bf_exit[i].until=0;
    return bp_retask(i,goal);
}
static int bpr_steer(int i,char *so,BotDrive *d,const float *p,float *x,float *z){
    BPRWalk *s=bpr_walk+i;
    if(!bpr_grid.nodes || !g_nav || g_navBuilding || !s->active || H->frame-s->active>=15 || s->body!=so ||
       d->mode!=3 || d->manual || d->enemy || g_gliding[i] || g_inCover[i] ||
       d->tx!=bpr_grid.h.goal[0] || d->tz!=bpr_grid.h.goal[2])return 0;
    if(H->frame-s->progress>110)return 0;
    if((H->frame-s->active)%4==0){
        int v=bpr_near(&bpr_grid,p);
        if(v>=0)bpr_aim(&bpr_grid,v,s->lane,s->aim);
    }
    *x=s->aim[0];*z=s->aim[2];return 1;
}
