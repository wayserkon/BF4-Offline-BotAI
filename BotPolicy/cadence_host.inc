#include "cadence.h"
#include "route_model.h"
/* Keep observations local to the shooter and the current weapon. A loadout
   bridge can supply verified instantaneous effects. aimOn means steering,
   so it is never used as evidence that the sights are raised. */
#ifndef BP_READ_WEAPON_EFFECTS
#define BP_READ_WEAPON_EFFECTS(index,body,gun) ((BPWeaponEffects){0})
#endif
typedef struct {
    char *body,*target,*player;
    const BPGun *gun;
    int mag,rounds,action,role,shared;
    unsigned read,shot,start,until,phase;
    float period,damage,input[BF_DIM],health;
} BPCCycle;
static BPCCycle bpc_cycles[MAX_BOTS];
#ifndef BP_NO_ZOOM
#include "zoom_host.inc"
#endif
/* Compare positions only after the delay and only if the same target has
   remained visible. No future label enters the aim controller. */
static void bpt_review(int i,char *so,char *foe,const float *p,float distance,unsigned now){
    static struct {char *self,*enemy;unsigned due,last;float estimate[3],old[3];} eval[MAX_BOTS];
    unsigned f=H->frame;
    if(eval[i].self!=so || eval[i].enemy!=foe || f-eval[i].last>1)eval[i].due=0;
    eval[i].last=f;
    if(eval[i].due && f<eval[i].due)return;
    if(eval[i].due==f)
        bot_log("tracking: check model=%.4f old=%.4f",bp_metres(p,eval[i].estimate),bp_metres(p,eval[i].old));
    eval[i].due=0;
    BPHandling *h=bp_hand+i;
    if(h->track.count<4 || h->sample_at!=now || hypotf(hypotf(h->vx,h->vz),h->vy)<.4f)return;
    eval[i].self=so;eval[i].enemy=foe;
    eval[i].due=f+(unsigned)roundf(60*fminf(.29f,distance/600.f+.045f));
    float t=fminf(.42f,distance/600.f+.095f-.045f*h->swing);
    eval[i].estimate[0]=p[0]+h->lead_x;eval[i].estimate[1]=p[1]+h->lead_y;eval[i].estimate[2]=p[2]+h->lead_z;
    eval[i].old[0]=p[0]+t*h->vx;eval[i].old[1]=p[1];eval[i].old[2]=p[2]+t*h->vz;
}
static BFRouter bpc_local[4][3];
typedef struct {
    char *body;
    unsigned at;
    int choice;
    float x[BF_DIM],from[3],hp;
    BPFlank axis;
} BPEOutcome;
static BPEOutcome bpe_outcome[MAX_BOTS];
static BFRouter bpe_local[4];
static void bpe_review(int i){
    BPEOutcome *a=bpe_outcome+i;
    if(!a->body)return;
    int alive=player_soldier(H->bots[i])==a->body;
    if(alive && H->frame-a->at<48)return;
    if(H->frame-a->at>110 || player_vehicle(H->bots[i]) || g_reviving[i]){
        a->body=NULL;return;
    }
    float p[3],hp=alive?soldier_health(a->body):0;
    int valid=hp>0 && safe_read(a->body+OFF_SOLDIER_POS,p,12) && sane_pos(p);
    float travel=valid?bp_metres(a->from,p):0;
    float gain=valid && travel<12?bp_step_credit(a->axis,p[0]-a->from[0],p[2]-a->from[2]):0;
    int fired=bp_react[i].body==a->body && bp_react[i].fired>a->at;
    float reward=hp>0?.32f*(1-bp_unit((a->hp-hp)/55))+.35f*gain+.33f*fired:0;
    bf_learn(bpe_local+a->choice,a->x,reward);
#ifdef BP_NAV_RECORD
    if(a->axis.drive>0)
        bot_log("siege: step b=%d frame=%u distance=%.2f credit=%.3f live=%d",
                i,a->at,travel,gain,hp>0);
#endif
    if(bpg_trial)bot_log("exposure: result b=%d style=%d live=%d reply=%d distance=%.2f reward=%.3f",i,a->choice,hp>0,fired,travel,reward);
    a->body=NULL;
}
static void bpc_reset(void){
#ifndef BP_NO_ZOOM
    bp_zoom_reset();
#endif
    memset(bpe_outcome,0,sizeof bpe_outcome);
    for(int j=0;j<4;j++)bf_router_reset(bpe_local+j);
    memset(bpc_cycles,0,sizeof bpc_cycles);
    for(int j=0;j<4;j++)for(int k=0;k<3;k++)bf_router_reset(&bpc_local[j][k]);
}
static void bpc_damage(int i,char *victim,float damage){
    if(i<0 || i>=MAX_BOTS || !(damage>0 && damage<=200))return;
    BPCCycle *c=bpc_cycles+i;
    if(c->target==victim && c->until>=H->frame && c->body==player_soldier(H->bots[i]))
        c->damage+=damage;
}
static void bpc_finish(int i,BPCCycle *c){
    if(!c->target)return;
    if(c->rounds>0 && c->rounds<=18 && H->frame-c->start<95){
        /* The upstream damage hook misses some bullet events. Keep a
           separate, lower-weight team outcome for an uninterrupted single
           engagement. Never label a health delta as a confirmed hit. */
        int direct=c->damage>0;
        float hp=bf_member(c->player) && player_soldier(c->player)==c->target?soldier_health(c->target):-1;
        int valid=direct || (!c->shared && hp>=0 && c->health>=hp && c->health>0 &&
            c->health<=100 && DRIVE(i)->enemy==c->player && !DRIVE(i)->manual);
        float loss=valid && !direct?c->health-hp:0;
        float change=direct?c->damage:loss;
        float benefit=bp_unit(change/100);
        float reward=.72f*benefit+.28f*bp_unit(change/(25*c->rounds));
        BFRouter *model=&bpc_local[c->role][c->action];
        if(valid){
#ifndef BP_NO_ZOOM
            bp_zoom_credit(i,c,reward,direct);
#endif
            if(!direct){
                for(int j=0;j<BF_DIM;j++)c->input[j]*=.5f;
                reward*=.5f;
            }
            bf_learn(model,c->input,reward);
        }
        if(bpg_trial)
            bot_log("cadence: result b=%d mode=%d rounds=%d damage=%.1f loss=%.1f eligible=%d shared=%d",
                    i,c->action,c->rounds,c->damage,loss,valid,c->shared);
    }
    c->target=NULL;
}
static void bpc_tick(void){
    for(int i=0;i<H->botCount;i++){
        bpe_review(i);
        BPCCycle *c=bpc_cycles+i;
        if(!c->target)continue;
        if(DRIVE(i)->enemy!=c->player && !c->damage)c->shared=1;
        for(int j=0;j<H->botCount && !c->shared;j++)
            if(i!=j && DRIVE(j)->enemy==c->player && DRIVE(j)->nact && DRIVE(j)->act[0]==ACT_FIRE)c->shared=1;
        if(c->body!=player_soldier(H->bots[i]) || DRIVE(i)->manual ||
           g_reviving[i] || g_nadeAt[i] || g_rocketVeh[i] || g_giveOn[i]){
            c->target=NULL;continue;
        }
        if(H->frame>=c->until)bpc_finish(i,c);
    }
}
static void bpc_ammo(int i,char *body,const BPGun *gun,int mag){
    BPCCycle *c=bpc_cycles+i;
    unsigned f=H->frame;
    if(body!=c->body || gun!=c->gun || f-c->read>90){
        *c=(BPCCycle){.body=body,.gun=gun,.mag=-1};
    }
    int used=c->mag-mag;
    if(gun && mag>=0 && used>0 && used<=3 && f-c->read<=3){
        bp_react[i].fired=f;
        if(c->target && f<=c->until)c->rounds+=used;
        if(c->shot && c->target && c->shot>=c->start && c->phase==bp_bots[i].phase){
            float step=(f-c->shot)*(1000.f/60.f)/used;
            if(step>=50 && step<=130)c->period=c->period?.75f*c->period+.25f*step:step;
        }
        c->shot=f;
    }else if(mag<0 || f-c->read>3 || used<0)c->shot=0;
    c->mag=mag;c->read=f;
}
static void bpc_begin(int i,const BPView *v,char *enemy,int pose,float miss){
    BPCCycle *c=bpc_cycles+i;
    if(!v->gun || bp_style(v)==BP_TAP || !c->body)return;
    bpc_finish(i,c);
    BPState *s=bp_bots+i;
    BPOpen *o=bp_open+i;
    float hit=o->foe==enemy && o->body==c->body?o->exposed:1;
    BPGaze *m=bp_gaze+i;
    BPCInput a={.area=hit*(pose==2?.30f:pose==1?.69f:1),.precise=s->style==BP_PRECISE,
        .speed=bp_hand[i].move*5.5f,.period=c->period,.mag=c->mag,
        .track=hypotf(m->tx,m->ty),.miss=miss*v->distance/.8f,
        .effects=BP_READ_WEAPON_EFFECTS(i,c->body,v->gun)};
    for(int j=0;j<bp_walk_count;j++)if(bp_walk[j].body==c->body){
        a.speed=bp_walk[j].speed;break;
    }
    float x[20],score[3];bpc_features(v,&a,x);bpc_scores(x,score);
    c->role=BOT_CLASS(i)&3;
    float context[BF_DIM]={1,x[3],x[4],x[5],x[0],x[14],x[15],x[16],x[17]};
    memcpy(c->input,context,sizeof context);
    for(int k=0;k<3;k++){
        BFRouter *model=&bpc_local[c->role][k];
        score[k]+=.15f*(float)bf_rank(model,c->input);
    }
    float roll=(bp_draw(v,s->phase+54703u)>>8)/16777216.f;
    c->action=bpc_choice(score,roll);
    bpc_apply(s,v->gun,c->action,c->period);
    c->phase=s->phase;c->start=H->frame;c->until=c->start+(s->on*60+999)/1000+10;
    c->rounds=0;c->damage=0;c->target=enemy;c->player=DRIVE(i)->enemy;
    c->health=soldier_health(enemy);c->shared=0;
    for(int j=0;j<H->botCount;j++){
        if(i==j)continue;
        BPCCycle *other=bpc_cycles+j;
        if(other->target==enemy && other->until>=H->frame)c->shared=other->shared=1;
        if(DRIVE(j)->enemy==c->player && DRIVE(j)->nact && DRIVE(j)->act[0]==ACT_FIRE)c->shared=1;
    }
    if(bpg_trial)bot_log("cadence: b=%d gun=%s role=%d mode=%d ms=%u range=%.1f area=%.2f speed=%.2f ads=%d mods=%d perk=%d period=%.1f",
        i,v->gun->key,c->role,c->action,s->on,v->distance,a.area,a.speed,a.effects.sight,(int)x[12],(int)x[13],c->period);
}
