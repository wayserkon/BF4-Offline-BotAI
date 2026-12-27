#ifdef BP_JOBS
#include "approach.inc"
#include "openings.inc"
#else
#define bpa_pushing(i) 0
#endif
#include "smoke.inc"
/* Put smoke between the push and a dated hostile sighting. Delay a nearby
   wave only briefly, never take over a rescue, a duel or a manual order. */
static int bf_throw_plan(int i,const float *p){
    BPTeam *s=bp_team+i;int kind=bf_grenade[i];
    if(!s->mobile || g_nadeLife[i]>=2 || H->frame<bp_throw_after[i] ||
       (kind!=BF_SMOKE && kind!=BF_FIRE && kind!=BF_FLASH && kind!=BF_FLARE))return 0;
    BotDrive *d=DRIVE(i);unsigned f=H->frame;
    int allies=0,pressure=0;float best=1e5f;const float *target=NULL;
    for(int j=0;j<H->botCount;j++){
        BPTeam *m=bp_team+j;
        if(!m->mobile || m->team!=s->team)continue;
        if(i!=j && bp_metres(m->position,p)<16 && fabsf(p[1]-m->position[1])<3){
            allies++;
            if(bp_since_hit(j)<150 || DRIVE(j)->enemy)pressure=1;
        }
        if(!m->reported || f-m->reported>154)continue;
        float r=bp_metres(m->contact,p);
        if(!(r>10 && r<47) || fabsf(p[1]-m->contact[1])>3)continue;
        float score=r+.11f*(f-m->reported)+(s->squad==m->squad?0:7);
        if(score<best){target=m->contact;best=score;}
    }
    int screen=0;
#ifdef BP_JOBS
    if(kind==BF_SMOKE && !bf_near_cloud(s->team,p)){
        /* A squadmate behind the front often has a better throwing angle. */
        for(int j=0;j<H->botCount;j++){
            BPTeam *m=bp_team+j;
            if(m->team!=s->team || !m->mobile || !bpa_pushing(j) ||
               (i!=j && (!s->squad || s->squad!=m->squad || bp_metres(m->position,p)>18)))continue;
            float *q=bpa_move[j].p;
            if(bp_metres(p,q)>11 && bp_metres(p,q)<38 && fabsf(p[1]-q[1])<2.2f &&
               !bf_near_cloud(s->team,q)){
                target=q;screen=3;if(i==j)break;
            }
        }
    }
#endif
    float relay[3];
    if(kind==BF_SMOKE){
        int reason=bf_relay(i,p,allies,pressure || target,relay);
        if(reason){screen=reason;target=relay;}
    }
    if(!target || (kind!=BF_SMOKE && !allies))return 0;
    int wounded=soldier_health(s->body)<44;
    if(kind==BF_SMOKE && !allies && !s->front && !wounded && !screen && !bpa_pushing(i))return 0;
    float dx=target[0]-p[0],dz=target[2]-p[2],r=hypotf(dx,dz);
    if(!(r>10))return 0;
    float yaw;
    if(!safe_read(s->body+OFF_SOLDIER_YAW,&yaw,4) ||
        (dx*sinf(yaw)+dz*cosf(yaw))/r<.54f)return 0;
    float dist=fminf(23,r-1);
    switch(kind){
        case BF_SMOKE:
            dist=screen>=4?r:fmaxf(10.6f,fminf(22,r*.70f));break;
        case BF_FIRE:
            if(r>25 || f-s->reported>110 || d->sprint)return 0;
            dist=r;break;
        case BF_FLASH:
            if(!s->front || r>20 || bf_mix(f+i)%3)return 0;
            break;
        case BF_FLARE:
            if(!s->front || r<16 || bf_mix(f+i)%5)return 0;
            break;
    }
    float ground[3],gx=p[0]+dx*dist/r,gz=p[2]+dz*dist/r;
    int reason=screen;
    if(kind==BF_SMOKE){
        if(wounded){gx=p[0]+dx*11/r;gz=p[2]+dz*11/r;reason=1;}
        /* Screen the danger side of a nearby casualty. The medic still
           has to pass the ordinary, independent visibility checks. */
        for(int j=0;j<64;j++){
            Downed *e=g_downed+j;
            if(!e->player || e->removed || e->released || e->team!=s->team ||
               f-e->at>158 || bp_metres(e->pos,p)>15 || fabsf(e->pos[1]-p[1])>2.3f)continue;
            float x=target[0]-e->pos[0],z=target[2]-e->pos[2],span=hypotf(x,z);
            if(span<10)continue;
            float ax=e->pos[0]+x*6.5f/span,az=e->pos[2]+z*6.5f/span;
            float range=hypotf(ax-p[0],az-p[2]);
            if(range<10.5f || range>24 ||
               ((ax-p[0])*sinf(yaw)+(az-p[2])*cosf(yaw))/range<.60f)continue;
            gx=ax;gz=az;reason=2;break;
        }
    }
    if(!g_nav || g_navBuilding || !nav_snap(g_nav,gx,p[1],gz,ground) ||
       fabsf(ground[1]-p[1])>2.2f || hypotf(ground[0]-gx,ground[2]-gz)>2.4f)return 0;
    if(kind==BF_FIRE && d->mode==3 && bf_cloud(p,(float[]){d->tx,p[1],d->tz},ground,3.5f))return 0;
    if(!bp_start_throw(i,p,ground,1))return 0;
    if(kind==BF_SMOKE)bot_log("field: screen_plan b=%d reason=%d team=%d",i,reason,s->team);
    return 1;
}
#include "sequence.inc"
static void bf_wave(int i,BotDrive *d,const float *leg,const BFScreen *s,int learned){
    unsigned f=H->frame;BPTeam *m=bp_team+i;
    int clear=!s->cloud && !s->fire && !s->flash && !s->pending;
    if(clear && (learned || d->sprint || d->fwd<.87f || d->mode!=3 || d->manual ||
       d->enemy || d->nact || d->aimOn || bp_since_hit(i)<105 || f-g_trapAt[i]>110 ||
       bp_react[i].stage || bp_reinforce[i] || bp_rotate[i].phase || !m->mobile ||
       !(bp_siege_push(i)>.12f)))return;
    if(d->fwd<=0 || g_hold[i] ||
       g_inCover[i] || g_giveOn[i] || g_boardUntil[i] || g_gliding[i] || g_placeAt[i] ||
       g_reviving[i] || g_repVeh[i] || g_rocketVeh[i] || g_hideVeh[i] || g_prone[i] ||
       g_aimPtOn[i] || g_nadeAt[i] || g_inject[i].n || g_passive[i] || bf_exiting(i) ||
       f<d->reloadUntil || f<d->sideUntil || f<d->vaultUntil || f<d->nudgeUntil ||
       f<d->backUntil || f<d->jumpUntil || m->body!=player_soldier(H->bots[i]) ||
       player_vehicle(H->bots[i]))return;
    if(clear){
        float q[3];
        if(fabsf(d->turn)>.15f || fabsf(d->strafe)>.12f || !bf_screen_leg(i,d,m->position,q) ||
           bp_metres(q,m->position)<4 || fabsf(q[1]-m->position[1])>1.4f ||
           (m->reported && f-m->reported<120))return;
        if(bf_open_rush(-1,bp_siege_push(i),soldier_health(m->body),0,36,
                        bf_mix((f/72)*1259u+i*3617u))){
            d->fwd=1;d->sprint=1;
        }
        return;
    }
    if(s->fire){d->fwd=0;d->sprint=0;return;}
    if(!s->cloud && !s->flash){
        if(!learned && m->front && s->pending<34 && bp_since_hit(i)>140){
            d->sprint=0;d->fwd=fminf(d->fwd,.53f);
        }
        return;
    }
    if((!learned && d->fwd<.87f) || fabsf(d->turn)>.23f ||
       fabsf(d->strafe)>.25f || !(soldier_health(m->body)>=44))return;
    if(!s->cloud){if(m->front){d->fwd=1;d->sprint=1;}return;}
#if BF_LEAGUE
    /* Do not label a sampled training action with a different movement. */
    if(learned && bf_recording)return;
#endif
    float push=bp_siege_push(i);
    if(!bf_screen_rush(s,i,learned?bf_pace[i].action:-1,push,bpa_pushing(i)))return;
    bf_run_start(i,m,s,leg,push,!d->sprint || d->fwd<.91f);
    d->fwd=1;d->sprint=1;
}
static void bf_team_drive(int i,BotDrive *d){
    bf_review_route(i,d);
    BPTeam *m=bp_team+i;
    bf_run_review(i,m);
    BFScreen scan={0};float leg[3]={0};
    if(g_brain && bf_ring && m->mobile && d->mode==3 && !d->manual && !d->enemy && !d->nact){
        bf_screen_leg(i,d,m->position,leg);
        scan=bf_screen_scan(bf_zones,16,H->frame,m->team,m->position,leg);
    }
    int learned=bf_advance(i,d,m,&scan);
    bf_wave(i,d,leg,&scan,learned);
    bf_outcome(i,bp_team+i,d);
    static unsigned eligible,fast,at;
    if(d->mode==3 && !d->manual && !d->enemy && !g_hold[i] && bp_team[i].mobile){
        eligible++;fast+=d->sprint && d->fwd>.9f && !g_prone[i];
    }
    if(H->frame-at>=600){
        bot_log("motion152: travel=%u sprint=%u clear=%u veto=%u",eligible,fast,bf_clear_shots,bf_rejected);
        at=H->frame;eligible=fast=bf_clear_shots=bf_rejected=0;
    }
}

#include "placement.h"
/* Check ground, same floor, immediate threats and access. Never use an
   enemy's unobserved location to choose a drop. */
static int bf_site(int i,const float *p){
    if(!sane_pos(p) || bp_since_hit(i)<180 || g_gliding[i] || g_reviving[i] ||
       DRIVE(i)->enemy || DRIVE(i)->manual || DRIVE(i)->jumpUntil>H->frame ||
       DRIVE(i)->vaultUntil>H->frame || g_boardUntil[i])return 0;
    float a[]={p[0]+.43f,p[1]+.53f,p[2]},b[]={a[0],p[1]-.84f,a[2]},hit[3],normal[3];
    return ray_hit(a,b,hit,normal)>0 && normal[1]>.62f && fabsf(hit[1]-p[1])<.52f;
}
static int bf_box_near(const float *p,int team,int kind){
    for(int k=0;k<g_packN;k++){
        float q[3];
        if(g_packKind[k]==kind && g_packTeam[k]==team && pack_valid(g_pack[k]) &&
           safe_read(g_pack[k]+0x140,q,12) && fabsf(q[1]-p[1])<1.5f &&
           bp_metres(p,q)<8 && bf_handoff(p,q))return 1;
    }
    return 0;
}
/* Inventory scans are asynchronous, sometimes more than 20 s apart.
   Correlate newly observed items with recent attempts on the same floor.
   Never override an identified team or assign an ambiguous drop. */
typedef struct {unsigned at;int team,kind;float p[3];} BPSCache;
static BPSCache bps_cache[256];
static unsigned bps_cursor;
static int bps_scan(const float *p,int kind,int team){
    int found=-1,side=0;float best=6.f;
    for(int j=0;j<256;j++){
        BPSCache *c=bps_cache+j;
        if(!c->at || H->frame-c->at>1680 || c->kind!=kind || fabsf(c->p[1]-p[1])>1.5f ||
           (team && team!=c->team) || bp_metres(c->p,p)>6.f || !bf_handoff(c->p,p))continue;
        if(side && side!=c->team)return team;
        side=c->team;
        float dist=bp_metres(c->p,p);
        if(dist<best){best=dist;found=j;}
    }
    if(found<0)return team;
    bot_log("supply: nearby kind=%d team=%d age=%u distance=%.1f",kind,side,
            H->frame-bps_cache[found].at,best);
    bps_cache[found].at=0;return side;
}
static void bf_offer(void){
#ifdef BP_JOBS
    bpo_tick();
#endif
    static unsigned next[MAX_BOTS];
    static unsigned station[MAX_BOTS],last[MAX_BOTS];
    static int side[MAX_BOTS],resource[MAX_BOTS];
    static float where[MAX_BOTS][3];
    unsigned f=H->frame;
    for(int i=0;i<H->botCount;i++){
        BPTeam *s=bp_team+i;char *pl=H->bots[i];
        if((f+i)%32 || !s->mobile || s->body!=player_soldier(pl) ||
           g_reviving[i] || g_giveOn[i] || f<next[i] || !bf_giver(i))continue;
        int slot=BOT_CLASS(i)&3;
        if(slot!=0 && slot!=2)continue;
        int action=gear_entry(pl,kClassGear[slot][0]);
        if(action!=13 && action!=14)continue;
        if(bf_gadget_count(pl,action)==0)continue;
        int kind=slot==2?1:2,patient=-1;
        float score=0;
        for(int j=0;j<H->botCount;j++){
            BPTeam *m=bp_team+j;
            if(!m->mobile || m->team!=s->team || m->body!=player_soldier(H->bots[j]) ||
               !bf_in_zone(s->position,m->position) ||
               bf_recent[j][kind]>f || bf_claimed(H->bots[j],kind))continue;
            float v=bf_level(j,kind);
            /* A full bolt-action rifle may carry fewer rounds than a
               single rifle magazine. Require relative depletion too. */
            float need=(slot==2?bf_capacity[j]*.70f:83.f)-v;
            int launcher=slot==2 && bf_low_rocket(j);
            if(launcher)need=fmaxf(need,125);
            else if(slot==2 && bf_missing_gear(j,m->body))need=fmaxf(need,16);
            if((v<0 && !launcher) || need<=score)continue;
            if(i!=j && !bf_handoff(s->position,m->position))continue;
            score=need;patient=j;
        }
        if(patient<0){
            if(s->team<1 || s->team>2 || f<station[i] || f-g_fightSoldierAt[i]<210 ||
               !bp_active || g_nadeAt[i] || g_rocketVeh[i])continue;
            int crowd=0,duplicate=0,human=0;
            for(int k=0;k<bp_walk_count;k++){
                BPWalker *w=bp_walk+k;
                if(w->who && w->team==s->team && bot_index(w->who)<0 &&
                   bp_metres(w->pos,s->position)<10 && bf_handoff(s->position,w->pos)){human=1;break;}
            }
            for(int j=0;j<H->botCount;j++){
                BPTeam *m=bp_team+j;
                if(j!=i && m->mobile && m->team==s->team && fabsf(m->position[1]-s->position[1])<2 &&
                   bp_metres(m->position,s->position)<13)crowd++;
                if(last[j] && f-last[j]<550 && side[j]==s->team && resource[j]==kind &&
                   bp_metres(where[j],s->position)<8 && bf_handoff(s->position,where[j]))duplicate=1;
            }
            int atFlag=0;
            for(int k=0;k<32;k++)if(bp_flags[k].valid && bp_metres(bp_flags[k].pos,s->position)<33){
                atFlag=1;break;
            }
            if(!bps_due(f-g_fightSoldierAt[i],crowd,atFlag,human) || duplicate ||
               bf_box_near(s->position,s->team,kind) || !bf_site(i,s->position))continue;
            station[i]=f+bps_interval(crowd,human,atFlag,bf_mix(i*17u+f));
        }
        if(patient>=0)bf_observe(patient,kind);
        else {
            last[i]=f;side[i]=s->team;resource[i]=kind;
            memcpy(where[i],s->position,12);
            bot_log("field: cache b=%d kind=%d team=%d",i,kind,s->team);
        }
        BPSCache *c=bps_cache+(bps_cursor++%256);
        *c=(BPSCache){.at=f,.team=s->team,.kind=kind};memcpy(c->p,s->position,12);
        bf_press(i,action==13?IN_QUICK_GADGET1:IN_THROW_GADGET2);
        next[i]=bf_drop[i]=f+360;
        bot_log("field: offer b=%d recipient=%d kind=%d",i,patient,kind);
    }
}
#include "beacon.inc"
