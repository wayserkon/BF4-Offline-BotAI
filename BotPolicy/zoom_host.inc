#include "zoom.h"
/* R56 VeniceSoldierInputMapping, ConceptZoom (1018302687).
   The host rebuilds the bot input state each frame. Never hold an inventory
   selection open in g_inject or write a zero over another controller. */
#define BP_ZOOM_BUTTON 0x3cb210dfu
typedef struct {
    BPZoomChoice choice;
    char *owner;
    unsigned ready,firstInput,lastInput;
    int trigger,accepted,wasFiring;
} BPZoomControl;
static BPZoomControl bp_zoom_controls[MAX_BOTS];
static BFRouter bp_zoom_arms[2];

static void bp_zoom_reset(void){
    memset(bp_zoom_controls,0,sizeof bp_zoom_controls);
    for(int k=0;k<2;k++)bf_router_reset(bp_zoom_arms+k);
}
static void bp_zoom_plan(int i,char *so,const BPView *v,int held,int mag,int style){
    BotDrive *d=DRIVE(i);
    if(!bp_active || (unsigned)held>1 || held!=d->pistol || mag<=0 || d->manual ||
       g_inject[i].n || H->frame<d->reloadUntil || H->frame<d->vaultUntil ||
       H->frame<d->jumpUntil || g_inCover[i] || bc_busy(i,d))return;
    BPZoomControl *z=bp_zoom_controls+i;
    BPZoomChoice *s=&z->choice;
    /* Tracking resets its velocity estimate on target acquisition. Use
       the independent movement snapshot even on the first visible frame. */
    float speed=bp_react[i].body==so?bp_react[i].speed:bp_hand[i].move*5.5f;
    int threat=v->recent_attacker || bp_since_hit(i)<45;
    if(bp_zoom_choose(s,bp_zoom_arms,H->frame,so,v,speed,style==BP_PRECISE,
                      threat,d->nact!=0)){
        z->owner=H->bots[i];z->accepted=0;
        if(bpg_trial)bot_log("zoom: choice b=%d frame=%u gun=%s slot=%d range=%.1f speed=%.2f threat=%d style=%d prior=%.3f p=%.3f want=%d",
            i,H->frame,v->gun->key,held,v->distance,speed,threat,style,s->prior,s->p,s->want);
    }
}
/* drive_bots may have decided to sprint, jump or switch equipment since
   fight_tick. Only authorize a single frame of compatible infantry input. */
static void bp_zoom_commit(int i,const int *acts,int count){
    BPZoomControl *z=bp_zoom_controls+i;
    BPZoomChoice *s=&z->choice;
    if(!s->body || s->last!=H->frame || z->owner!=H->bots[i])return;
    BotDrive *d=DRIVE(i);
    if(!bp_active || !d->enemy || d->manual || g_inject[i].n ||
       g_pressUntil[i]>H->frame || g_hcOn[i] || g_turOn[i] ||
       player_soldier(H->bots[i])!=s->body || player_vehicle(H->bots[i]))return;
    int fire=0;
    for(int k=0;k<count;k++){
        if(acts[k]==ACT_FIRE)fire=1;
        else if(acts[k]!=ACT_CROUCH && acts[k]!=ACT_PRONE)return;
    }
    z->ready=H->frame;z->trigger=fire;
}
static void bp_zoom_input(int i,void *st){
    BPZoomControl *z=bp_zoom_controls+i;
    BPZoomChoice *s=&z->choice;
    unsigned f=H->frame;
    if(!s->body || z->ready!=f || s->last!=f || z->owner!=H->bots[i])return;
    z->ready=f-1; /* consume once, including if the input was already occupied */
    /* Use the same input reader as the pinned host's inwatch. Even a
       successful read-back is NOT evidence that the sights finished rising. */
    GetLevel_t read=(GetLevel_t)EXE(0x00b445d0);
    float before=read(st,BP_ZOOM_BUTTON),after=before;
    int freeInput=fabsf(before)<.01f;
    int sent=freeInput && s->want;
    if(sent){
        ((SetLevel_t)EXE(RVA_INPUT_SET_LEVEL))(st,BP_ZOOM_BUTTON,1.f);
        after=read(st,BP_ZOOM_BUTTON);
    }
    int ok=freeInput && fabsf(after-s->want)<.01f;
    int contiguous=z->accepted && f-z->lastInput<=1;
    if(ok){
        if(!contiguous)z->firstInput=f;
        z->lastInput=f;
    }
    z->accepted=ok;
    if(bpg_trial && (f==s->start || (z->trigger && !z->wasFiring) || ok!=contiguous))
        bot_log("zoom: input b=%d frame=%u choice=%u trigger=%d want=%d before=%.2f sent=%d after=%.2f ok=%d",
            i,f,s->start,z->trigger,s->want,before,sent,after,ok);
    z->wasFiring=z->trigger;
}
/* Only credit an unshared automatic burst with continuous, acknowledged
   button levels from trigger through the last observed magazine debit.
   A debit can be observed on the tick after the corresponding input. */
static void bp_zoom_credit(int i,const BPCCycle *c,float reward,int direct){
    BPZoomControl *z=bp_zoom_controls+i;
    BPZoomChoice *s=&z->choice;
    if(!z->accepted || c->shared || c->body!=s->body || c->gun!=s->gun ||
       (uintptr_t)c->target!=s->target || !c->shot ||
       c->start-z->firstInput>z->lastInput-z->firstInput ||
       c->shot-c->start>z->lastInput+1-c->start)return;
    float weight=direct?1:.5f,x[BF_DIM];
    for(int j=0;j<BF_DIM;j++)x[j]=weight*s->x[j];
    if(bf_learn(bp_zoom_arms+s->want,x,weight*reward) && bpg_trial)
        bot_log("zoom: result b=%d frame=%u choice=%u want=%d direct=%d reward=%.3f",
            i,c->start,s->start,s->want,direct,reward);
}
