/* Ordinary infantry inputs only. Pending selections are observed separately
   from ammo consumption. No assignment to an engine inventory or target. */
#include "close_arms.h"
/* Keep the class's normal kit on retry. Only an excess of active repair
   tools and a recent enemy vehicle report can justify a mine specialist. */
static int bc_gear_variant(int i,int team,int row){
    if(!bp_active || team<1 || team>2 || (row!=2 && row!=5) || is_rush_mode())return 0;
    unsigned f=H->frame;
    int armor=0;
    for(int j=0;j<bp_mark_count;j++){
        BPMarker *m=bp_marks+j;
        if(m->team==team && m->armor && f<m->until && f-m->recorded<=150){armor=1;break;}
    }
    unsigned roll=bf_mix(i*397u+team*1777u+f/1800)%100;
    if(row==2)return roll<20+16*armor+24*bp_siege_level(team)?2:0;
    if(!armor || roll>=28 || !g_driveMask || !g_nav || g_navBuilding)return 0;
    int tools=0;
    for(int j=0;j<H->botCount;j++)if(j!=i && (BOT_CLASS(j)&3)==1){
        char *pl=H->bots[j];
        if(pl && player_team(pl)==team && player_soldier(pl) && kit_gadget_action(pl,"repairtool"))tools++;
    }
    return tools>=3;
}
typedef struct {
    char *life,*enemy;
    unsigned at,next,lock,watch,knifeUntil,wetUntil,checkWater,blocked;
    int pending,requested,before,priorMag,priorClose,dry;
} BCHands;
static BCHands bc_hands[MAX_BOTS];
static int bc_water(BCHands *b,char *so,const float *known){
    unsigned f=H->frame;
    if(f>=b->checkWater){
        float p[3];b->checkWater=f+15;
        if(g_nav && !g_navBuilding && (known || safe_read(so+OFF_SOLDIER_POS,p,12)) &&
           bp_water_weapon(g_nav,known?known:p))b->wetUntil=f+105;
    }
    return f<b->wetUntil;
}
/* The upstream fallback sends primary three times over six seconds.
   Return early only after two separate observations of the rifle. */
static int bc_restored(int i,char *so,unsigned elapsed){
    static struct {char *life;unsigned frame;} seen[MAX_BOTS];
    BotDrive *d=DRIVE(i);
    if(!bp_active || d->manual || g_inject[i].n || (elapsed-130)%6 ||
       player_soldier(H->bots[i])!=so || player_vehicle(H->bots[i]))return 0;
    int m,r,slot;
    if(!bc_ammo(H->bots[i],&m,&r,&slot) || slot!=0 || m<0 || r<0)return 0;
    unsigned f=H->frame;
    if(seen[i].life==so && f-seen[i].frame==6){
        d->pistol=0;d->fireFrames=0;
        if(bpg_trial)bot_log("deployable: primary b=%d frames=%u",i,elapsed);
        return 1;
    }
    seen[i].life=so;seen[i].frame=f;return 0;
}
static int bc_busy(int i,BotDrive *d){
    return d->manual || g_passive[i] || g_ssK>=0 || g_reviving[i] || g_giveOn[i] ||
           g_placeAt[i] || g_nadeAt[i] || g_rocketVeh[i] || g_repVeh[i] || g_gliding[i] ||
           g_boardUntil[i] || g_climbUntil[i] || player_vehicle(H->bots[i]);
}
static void bc_select(int i,BotDrive *d,BCHands *b,int dest){
    b->at=H->frame;b->pending=1;b->requested=dest;b->watch=0;
    d->nact=0;d->swapAt=b->at;d->reloadUntil=0;d->fireFrames=0;
    g_inject[i].hash[0]=dest?IN_SECONDARY:IN_PRIMARY;
    g_inject[i].val[0]=1;g_inject[i].n=1;
    bp_reset(bp_bots+i);
    bot_log("arms: request b=%d slot=%d frame=%u",i,dest,b->at);
}
static void bc_release(int i,BotDrive *d,BCHands *b){
    if(b->pending && d->swapAt==b->at && g_inject[i].n==1 &&
       g_inject[i].hash[0]==(b->requested?IN_SECONDARY:IN_PRIMARY))g_inject[i].n=0;
    if(b->knifeUntil && d->nact==1 && d->act[0]==ACT_KNIFE)d->nact=0;
}
static int bc_pending(int i,char *so,BotDrive *d){
    BCHands *b=bc_hands+i;unsigned f=H->frame;
    if(!so || so!=b->life || f<b->at){
        bc_release(i,d,b);
        if(b->life && !d->manual)d->pistol=0;
        *b=(BCHands){.life=so};return 0;
    }
    if(!b->pending && !b->watch && !b->knifeUntil)return 0;
    if(!bp_active || bc_busy(i,d)){
        bc_release(i,d,b);b->pending=b->watch=b->knifeUntil=0;return 0;
    }
    if(b->watch){
        if(f>=b->watch || !d->pistol)b->watch=0;
        else if((f+i)%6==0){
            int m,r;
            if(bf_stock(so,1,&m,&r) && m+r<b->before){
                bf_spent_gear(i,so,1);
                bot_log("arms: debit b=%d slot=1 spent=%d",i,b->before-m-r);
                b->watch=0;
            }
        }
    }
    if(b->knifeUntil){
        unsigned age=f-b->at;
        if(age>=5)bc_release(i,d,b);
        if(f<b->knifeUntil)return 1;
        bc_release(i,d,b);b->knifeUntil=0;
        if(!g_inject[i].n)bc_select(i,d,b,b->requested);
        return 1;
    }
    if(!b->pending)return 0;
    unsigned age=f-b->at;
    if(age>=16)bc_release(i,d,b);
    if(age<18 || (age<60 && age%4))return 1;
    int slot,m,r;
    int seen=bc_ammo(H->bots[i],&m,&r,&slot);
    if((!seen || slot!=b->requested) && age<60)return 1;
    int ok=seen && slot==b->requested;
    if(seen && (slot==0 || slot==1))d->pistol=slot;
    bot_log("arms: ready b=%d want=%d held=%d ok=%d frames=%u",i,b->requested,slot,ok,age);
    b->pending=0;b->lock=f+(ok?64:105);b->next=f+20;
    b->blocked=ok?0:f+720;
    if(ok && m==0 && r>0 && !d->enemy){
        d->reloadUntil=f+150;d->act[0]=ACT_RELOAD;d->nact=1;
    }
    if(ok && slot==1 && bf_stock(so,1,&m,&r)){
        b->before=m+r;b->watch=f+360;
    }
    return 1;
}
static int bc_idle(int i,char *so,BotDrive *d){
    if(!bp_active || !d->pistol || H->frame-d->swapAt<=60 || bc_busy(i,d))return 0;
    BCHands *b=bc_hands+i;
    if(g_inject[i].n || H->frame<d->reloadUntil || H->frame<b->lock)return 1;
    int m,r;
    if(bc_water(b,so,NULL) || H->frame<b->blocked){
        int slot;
        if((H->frame+i)%15==0 && bc_ammo(H->bots[i],&m,&r,&slot) && slot==0){
            d->pistol=0;b->blocked=0;bp_reset(bp_bots+i);
        }
        return 1;
    }
    if(!bf_stock(so,0,&m,&r))return 0;
    if(!m && !r){
        g_primaryDry[i]=1;
        int slot;
        if((H->frame+i)%30==0 && H->frame>=d->reloadUntil && !g_inject[i].n &&
           !d->nact && bc_ammo(H->bots[i],&m,&r,&slot) && slot==1 && !m && r>0){
            d->reloadUntil=H->frame+150;d->act[0]=ACT_RELOAD;d->nact=1;
        }
        return 1;
    }
    bc_select(i,d,b,0);
    return 1;
}
/* Called after the ordinary visibility, team and weapon range checks.
   No unseen opponent state or health is needed to select an action. */
static int bc_decide(int i,char *so,BotDrive *d,char *enemy,const float *me,const float *eye,
                     const float *ep,const BPView *v,int slot,int mag,int reserve){
    unsigned f=H->frame;
    BCHands *b=bc_hands+i;
    if(!bp_active || b->life!=so || (slot!=0 && slot!=1) || (unsigned)mag>300 || (unsigned)reserve>2000 ||
       g_inject[i].n || g_inCover[i] || d->manual || g_prone[i] ||
       f<d->jumpUntil || f<d->reloadUntil || (d->nact && d->act[0]!=ACT_FIRE))return 0;
    if(slot!=d->pistol){
        if(f-d->swapAt<45)return 0;
        d->pistol=slot;b->blocked=0;bp_reset(bp_bots+i);return 1;
    }
    if(slot && (bc_water(b,so,me) || (f<b->blocked && b->requested==0))){
        if(!mag && !reserve){d->nact=0;return 1;}
        return 0;
    }
    int close=bc_reach(v->distance,ep[1]-me[1],v->facing,v->visible,
        f<b->lock || f-g_fightStart[i]<9);
    int scoped=!slot && v->kit==BP_RECON;
    if(!close && mag>3 && !(scoped && v->distance<=13) && !(slot && v->distance>18))return 0;
    if(b->enemy==enemy && f<b->next && (!close || b->priorClose) &&
       (mag || !b->priorMag)){
        if(b->dry && !mag && !reserve){d->nact=0;return 1;}
        return 0;
    }
    if(bc_busy(i,d) || player_vehicle(d->enemy))return 0;
    int spare,res;
    if(!bf_stock(so,1-slot,&spare,&res))return 0;
    if(!slot && !mag && !reserve)g_primaryDry[i]=1;
    int behind=0,knife=0;
    if(close){
        float target[]={ep[0],ep[1]+bf_target_height(enemy),ep[2]},yaw;
        knife=bf_line_open(eye,target) && !bf_friend(i,eye,target,NULL,player_team(H->bots[i]));
        if(knife && safe_read(enemy+OFF_SOLDIER_YAW,&yaw,4) && isfinite(yaw)){
            float dx=ep[0]-me[0],dz=ep[2]-me[2];
            behind=dx*sinf(yaw)+dz*cosf(yaw)>.40f*hypotf(dx,dz);
        }
    }
    BCEncounter ctx={v->distance,soldier_health(so),v->recent_attacker || bp_since_hit(i)<100,
        slot,scoped,behind,mag,reserve,spare,knife,
        (f>=b->lock || (!mag && !reserve)) && (f>=b->blocked || mag+reserve==0)};
    float probability;
    int action=bc_choose(ctx,f*4513u+i*7993u+g_fightSoldierAt[i],&probability);
    b->enemy=enemy;b->priorMag=mag;b->priorClose=close;b->next=f+(close?(knife?40:12):51);
    b->dry=!mag && !reserve && !spare && !res;
    if(action<0){
        if(b->dry){b->next=f+12;d->nact=0;return 1;}
        if(!mag && !reserve && !spare && res && f>=b->lock){
            bc_select(i,d,b,1-slot);return 1;
        }
        return 0;
    }
    if(action>=BC_SWAP || knife || !mag)
        bot_log("arms: pick b=%d action=%d p=%.3f held=%d mag=%d other=%d metres=%.1f rear=%d",
                i,action,probability,slot,mag,spare,v->distance,behind);
    if(action==BC_KNIFE){
        b->at=f;b->knifeUntil=f+37;b->requested=slot ? !spare : (!mag && spare>0);
        b->watch=0;d->nact=1;d->act[0]=ACT_KNIFE;d->sprint=0;
        return 1;
    }
    if(action!=BC_SWAP)return 0;
    bc_select(i,d,b,1-slot);return 1;
}
