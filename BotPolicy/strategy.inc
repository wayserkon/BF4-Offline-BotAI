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
#ifdef BF_FIELD
#include "siege.inc"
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
#ifdef BF_FIELD
/* Keep a long, navigable destination for the attacking wave. Otherwise
   repeated short local decisions around our last flag can consume the
   entire order. Leave active fights, rescues and close approaches alone. */
static int bp_break_march(int i,const float *p){
    int raid=bp_raid_goal(i);
    float push=raid>=0?1:bp_siege_push(i);
    if(push<.24f || !g_nav || g_navBuilding)return 0;
    BPTeam *s=bp_team+i;
    int t=s->team,q=s->squad,role=bp_siege_role(t,q);
    BPBreakout *b=bp_breakout+t;
    if((!role && raid<0) || (s->medic && (s->human || (s->partner && raid<0))) || g_aimPtOn[i]>1 ||
       g_prone[i] || g_passive[i] || g_inject[i].n || g_repVeh[i] || g_hideVeh[i] ||
       g_rocketVeh[i] || g_gliding[i] || g_boardUntil[i] || g_inCover[i] ||
       g_giveOn[i] || g_placeAt[i] || g_reviving[i] || g_nadeAt[i] || bp_recall[i] ||
       DRIVE(i)->manual || DRIVE(i)->enemy || DRIVE(i)->nact || H->frame<DRIVE(i)->reloadUntil ||
       bp_since_hit(i)<105 || soldier_health(s->body)<45 || bf_exit[i].until)return 0;
    int k=raid>=0?raid:bp_strategy_goal(t,q);
    if(k<0 || (raid<0 && bp_metres(p,bp_flags[k].pos)<32))return 0;
    float pGo=(role==BP_RAID?.74f:role==BP_FRONT?.48f:.35f)+.58f*push;
    if(role>=BP_SPLIT && b->wing[q])pGo=fmaxf(pGo,.76f+.23f*push);
    if(raid<0 && (bf_mix(b->wave+373u*i)%1000)>=1000*pGo)return 0;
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
    int who=-1;unsigned rank=0;
    for(int i=0;i<H->botCount;i++){
        char *p=H->bots[i];
        if(!p || player_team(p)!=side)continue;
        if(p==c->owner){who=i;break;}
        unsigned r=bf_mix(i+side*997u);
        if(who<0 || r>rank){who=i;rank=r;}
    }
    if(who<0){*c=(BPCommand){.slot=-1,.main=-1,.other=-1,.rescue=-1};return;}
    if(c->owner!=H->bots[who] || c->since>f){
        *c=(BPCommand){.owner=H->bots[who],.main=-1,.other=-1,.rescue=-1};
        bot_log("command: side=%d chief=%d",side,who);
    }
    c->slot=who;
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
    unsigned seed=f/540+side*1097u+who*413u;
    int primary=bp_pick_front(score,-1,seed,3.1f);
    bp_force_sample(side,0,z,primary,primary<0?0:
        hypotf(bp_flags[primary].pos[0]-centreX,bp_flags[primary].pos[2]-centreZ),gap);
    int other=bp_pick_front(score,primary,seed+43,2.6f);
    if(primary!=c->main || rescue!=c->rescue){
        if(primary!=c->main)c->since=f;
        c->pending=1;
        bot_log("command: side=%d chief=%d main=%d alternate=%d relief=%d predicted=%.3f",
            side,who,primary,other,rescue,primary>=0?progress[primary]:0);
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
        bp_break_plan(side,total,held,other,z,cx/fmaxf(1,units),cz/fmaxf(1,units));
        bp_raid_update(side,z);
#endif
        if(!units)continue;
        bp_read_units(side);
        bf_logistics(side);
        bp_brief(side,z,other-held,cx/units,cz/units,progress);
        BPCommand *chief=bp_command+side;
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
                float direction=k==chief->main?22.f:k==chief->other?10.f:0;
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
    }
}
