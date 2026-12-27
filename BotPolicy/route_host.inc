#include "route_field.h"
#include "formation.inc"
#include "wall.inc"
#ifdef BP_JOBS
static int bpr_guided(int,char *,const float *);
#include "egress.inc"
#include "lip.inc"
#endif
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
typedef struct {
    char *body;
    unsigned at,progress,retry,avoid[3],lastJam,probe,until;
    int first,best,lane,entered,passed;
    float point[3],jam[3],via[3];
} BPRTransit;
static BPRTransit bpr_transit[MAX_BOTS];
#ifdef BP_JOBS
/* A crossing of a single wall plane says nothing about the next floor.
   Leave live stair approaches to the surveyed route and its lane retries. */
static int bpr_guided(int i,char *so,const float *p){
    if(!bpr_grid.nodes)return 0;
    unsigned f=H->frame;
    if(bpr_grid.h.magic[3]=='2'){
        BPRTransit *s=bpr_transit+i;
        return s->body==so && s->at && f-s->at<15 && !s->passed && s->lane>=0;
    }
    BPRWalk *s=bpr_walk+i;
    if(bpl_range(p,bpr_grid.h.goal)<30 && bpr_near(&bpr_grid,p)>=0)return 1;
    if(s->body!=so || !s->seen || f-s->seen>90)return 0;
    return (s->active && f-s->active<18 && f-s->progress<110) ||
        (bpl_range(p,bpr_grid.h.goal)<28 && fabsf(p[1]-bpr_grid.h.goal[1])>1.5f);
}
#endif
static int bpr_trial;
static void bpr_start(void){
    static unsigned serial;
#ifdef BP_JOBS
    if(bpt_enabled && bp_active)bpt_record();
#endif
    if(!g_nav || g_navBuilding || g_nav->serial==serial)return;
    serial=g_nav->serial;
    bpf_init();
    bpc_reset();
    bpg_trial=bpf_trial;
    bp_wall_init();
    free(bpr_grid.nodes);bpr_grid=(BPRGrid){0};
    memset(bpr_walk,0,sizeof bpr_walk);
    memset(bpr_transit,0,sizeof bpr_transit);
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
    if(!bpr_grid.nodes || bpr_grid.h.magic[3]=='2' || !g_nav || g_navBuilding || !bp_active || !bpr_target(k))return 0;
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
/* When a short waypoint pins a soldier against a corner, test two segments
   to a later point on the same walking route. Budget one search per tick. */
static void bpr_probe(int i,BPRTransit *s,int node,const float *p){
    static unsigned spent;
    unsigned f=H->frame;
    if(f-s->progress<18 || f<s->probe || f==spent)return;
    spent=f;s->probe=f+55;
    float q[3];
    if(!bpr_beyond(&bpr_grid,node,s->lane,p,q))return;
    float dx=q[0]-p[0],dz=q[2]-p[2],len=hypotf(dx,dz);
    for(int j=0;j<3;j++){
        float side=j==0?0:((i+j)&1?1.04f:-1.04f);
        float a[]={p[0]+.5f*dx+side*dz/len,p[1]+.76f,p[2]+.5f*dz-side*dx/len};
        float b[]={a[0],p[1]-.76f,a[2]},hit[3],normal[3];
        if(ray_hit(a,b,hit,normal)<=0 || normal[1]<.76f || !sane_pos(hit) ||
           nav_is_water(g_nav,hit[0],hit[1],hit[2]))continue;
        if(j?(!bf_floor_link(p,hit) || !bf_floor_link(hit,q)):!bf_floor_link(p,q))continue;
        memcpy(s->via,j?hit:q,sizeof s->via);s->until=f+(j?23:29);
        if(bpr_trial)bot_log("routes: clearance b=%d side=%.2f",i,side);
        return;
    }
}
static int bpr_passage(int i,char *so,BotDrive *d,const float *p,float *x,float *z){
    BPRTransit *s=bpr_transit+i;
    unsigned now=H->frame;
    float *via=bpr_grid.h.goal;
    if(!bp_active || d->mode!=3 || d->manual || d->enemy || d->nact ||
       g_gliding[i] || g_inCover[i] || g_giveOn[i] || g_reviving[i] || g_hold[i] ||
       g_repVeh[i] || g_aimPtOn[i]>1 || !so)return 0;
    if(s->body!=so)*s=(BPRTransit){.body=so,.lane=-1};
    if(s->entered && !s->passed && bp_metres(p,via)<7 && fabsf(p[1]-via[1])<1.6f){
        s->passed=1;
        if(bpr_trial)bot_log("routes: passage b=%d from=%d lane=%d",i,s->first,s->lane);
    }
    if(s->passed || now<s->retry || now<d->vaultUntil || now<d->sideUntil || now<d->backUntil ||
       bf_exiting(i) || !bpr_aligned(p,via,d->tx,d->tz))return 0;
    if(s->until && (now-s->at>5 || bp_metres(p,s->via)<.42f))s->until=0;
    if(!s->at || now-s->at>=4){
        int node=bpr_near(&bpr_grid,p);
        if(node<0){s->retry=now+12;return 0;}
        if(s->lane<0 || now-s->at>90 || bpr_next(&bpr_grid,node,s->lane)<0){
            BPTeam *self=bp_team+i;
            int sq=self->squad,side=self->team;
            float split=side>=1 && side<=2 && sq>0 && sq<=32 &&
                        bp_siege_role(side,sq)>=BP_SPLIT?bp_siege_level(side):0;
            int lane=-1,best=split>0?INT_MAX:3600;
            for(int j=0;j<(int)bpr_grid.h.lanes;j++){
                if(bpr_next(&bpr_grid,node,j)<0)continue;
                if(now<s->avoid[j] && bp_metres(p,s->jam)<3 && fabsf(p[1]-s->jam[1])<1.5f)continue;
                int others=0,mates=0;
                for(int k=0;k<H->botCount;k++)if(k!=i && bpr_transit[k].lane==j &&
                    now-bpr_transit[k].at<15 && !bpr_transit[k].passed){
                    BPTeam *peer=bp_team+k;
                    if(split>0 && (!peer->mobile || peer->team!=side || bpr_transit[k].body!=peer->body))continue;
                    if(sq && sq==peer->squad)mates++;else others++;
                }
                unsigned seed=split>0?2371u*sq+123u*side:31u*i+now/240;
                int price=bpr_lane_price(bpr_grid.nodes[node].way[j]&65535,j,
                                         bf_mix(seed+73u*j)%85,others,mates,split);
                if(price<best){lane=j;best=price;}
            }
            if(lane<0){s->retry=now+12;return 0;}
            s->lane=lane;s->best=65535;
        }
        int cost=bpr_grid.nodes[node].way[s->lane]&65535;
        if(!s->entered){
            s->entered=1;s->first=cost;
            if(bpr_trial)bot_log("routes: enter b=%d cost=%d lane=%d",i,cost,s->lane);
        }
        if(cost+7<s->best){s->best=cost;s->progress=now;}
        if(now-s->progress>100 || !bpr_aim(&bpr_grid,node,s->lane,s->point)){
            if(bpr_trial)bot_log("routes: bypass b=%d from=%d left=%d lane=%d at=%.1f,%.1f,%.1f",
                i,s->first,cost,s->lane,p[0],p[1],p[2]);
            int repeated=s->lastJam && now-s->lastJam<1000 && bp_metres(p,s->jam)<4 &&
                fabsf(p[1]-s->jam[1])<1.5f;
            s->lastJam=now;memcpy(s->jam,p,sizeof s->jam);
            for(int j=0;j<(int)bpr_grid.h.lanes;j++)
                s->avoid[j]=bpr_shared_exit(&bpr_grid,node,s->lane,j)?now+(repeated?480:180):0;
            s->retry=now+70;s->lane=-1;s->at=0;
            g_pathN[i]=g_pathAt[i]=0;return 0;
        }
        bpr_probe(i,s,node,p);
        s->at=now;
    }
    if(now<s->until){*x=s->via[0];*z=s->via[2];return 1;}
    *x=s->point[0];*z=s->point[2];
    /* Give the original vault and sidestep detector a chance to run when
       the grid cost stops decreasing. Keep its destination on the field. */
    return now-s->progress>30?2:1;
}
static int bpr_steer(int i,char *so,BotDrive *d,const float *p,float *x,float *z){
#ifdef BP_JOBS
    if(bp_lip_try(i,so,d,p,x,z))return 2;
    int mode=bpl_steer(i,so,d,p,x,z);
    if(mode)return mode;
#endif
    if(bpr_grid.nodes && g_nav && !g_navBuilding && bpr_grid.h.magic[3]=='2')
        return bpr_passage(i,so,d,p,x,z);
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
