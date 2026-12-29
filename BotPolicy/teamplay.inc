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
    float yaw;
    if(!safe_read(s->body+OFF_SOLDIER_YAW,&yaw,4) || !isfinite(yaw))return 0;
    float ax=sinf(yaw),az=cosf(yaw),guard[3],rank=0,risk=0;
    BFFrontRisk local={0};
    int walking=kind==BF_SMOKE && !d->enemy && !d->manual && !d->nact &&
                d->mode==3 && !g_hold[i] && !bf_exiting(i);
    int allies=0,pressure=0;float best=1e5f;const float *target=NULL;
    for(int j=0;j<H->botCount;j++){
        BPTeam *m=bp_team+j;
        if(!m->mobile || m->team!=s->team)continue;
        if(i!=j && bp_metres(m->position,p)<16 && fabsf(p[1]-m->position[1])<3){
            allies++;
            if(bp_since_hit(j)<150 || DRIVE(j)->enemy)pressure=1;
        }
        if(walking && i!=j && bp_metres(m->position,p)<=27){
            float u=m->position[0]-p[0],v=m->position[2]-p[2];
            bf_risk_add(&local,u,m->position[1]-p[1],v,ax,az,DRIVE(j)->enemy!=NULL,
                        soldier_health(m->body)<85);
            if(m->reported && (DRIVE(j)->enemy || bp_since_hit(j)<130) && u*ax+v*az>1){
                float q[3],score=bf_guard_aim(p,m->position,m->contact,ax,az,f-m->reported,q);
                if(score>0 && !bf_near_cloud(s->team,q) && !bf_screen_reserved(s->team,q)){
                    if(s->squad && s->squad==m->squad)score+=.18f;
                    if(score>rank){rank=score;memcpy(guard,q,12);}
                }
            }
        }
        if(!m->reported || f-m->reported>154)continue;
        float r=bp_metres(m->contact,p);
        if(!(r>10 && r<47) || fabsf(p[1]-m->contact[1])>3)continue;
        if(kind==BF_SMOKE && (ax*(m->contact[0]-p[0])+az*(m->contact[2]-p[2]))<.54f*r)continue;
        float score=r+.11f*(f-m->reported)+(s->squad==m->squad?0:7);
        if(score<best){target=m->contact;best=score;}
    }
    int screen=0;
    int forecast=walking && local.close && g_nav && !g_navBuilding &&
                 !strcmp(g_nav->level,"XP0_Metro_ConquestLarge0");
    if(forecast)
        risk=bf_front_risk(local,hypotf(d->tx-p[0],d->tz-p[2]),soldier_health(s->body),d->sprint);
    const float *sighting=target;
#ifdef BP_JOBS
    if(kind==BF_SMOKE && !bf_near_cloud(s->team,p)){
        /* A squadmate behind the front often has a better throwing angle. */
        for(int j=0;j<H->botCount;j++){
            BPTeam *m=bp_team+j;
            if(m->team!=s->team || !m->mobile || !bpa_pushing(j) ||
               (i!=j && (!s->squad || s->squad!=m->squad || bp_metres(m->position,p)>18)))continue;
            float *q=bpa_move[j].p;
            if(bp_metres(p,q)>11 && bp_metres(p,q)<38 && fabsf(p[1]-q[1])<2.2f &&
               ax*(q[0]-p[0])+az*(q[2]-p[2])>=.54f*bp_metres(p,q) &&
               !bf_near_cloud(s->team,q)){
                target=q;screen=3;if(i==j)break;
            }
        }
    }
#endif
    float relay[3];
    if(kind==BF_SMOKE){
        /* Prefer the firing line across a teammate's route to an empty
           waypoint. Draw once per two seconds, not once per contact. */
        unsigned roll=bf_mix(1783u*i+31u*(f/120))%1000;
        int reason=bf_relay(i,p,allies,pressure || target,risk,relay);
        if(reason && ax*(relay[0]-p[0])+az*(relay[2]-p[2])<.54f*bp_metres(p,relay))reason=0;
        if(reason){screen=reason;target=relay;}
        if(rank>0 && soldier_health(s->body)>=50 &&
           roll<1000*bf_unit(.44f+.38f*risk+.21f*bp_siege_push(i))){
            target=guard;screen=6;
        }
        /* Save a throw for the next bend when nobody is in contact. */
        if(forecast && screen>=3 && screen<=4 && !sighting && !pressure && risk>0 && risk<.22f &&
           !bf_near_cloud(s->team,p) && (g_nadeLife[i] || roll>=180))return 0;
    }
    if(!target || (kind!=BF_SMOKE && !allies))return 0;
    int wounded=soldier_health(s->body)<44;
    if(kind==BF_SMOKE && !allies && !s->front && !wounded && !screen && !bpa_pushing(i))return 0;
    float dx=target[0]-p[0],dz=target[2]-p[2],r=hypotf(dx,dz);
    if(!(r>10))return 0;
    if((dx*ax+dz*az)/r<.54f)return 0;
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
    if(kind==BF_SMOKE)bot_log("field: screen_plan b=%d reason=%d team=%d risk=%.3f",i,reason,s->team,risk);
    return 1;
}
#include "sequence.inc"
static void bf_wave(int i,BotDrive *d,const float *leg,const BFScreen *s,int learned){
    unsigned f=H->frame;BPTeam *m=bp_team+i;
    int clear=!s->cloud && !s->fire && !s->flash && !s->pending;
    int gather=0;
    if(clear && !learned && !d->sprint && d->mode==3 && !d->enemy && !d->manual &&
       (unsigned)(m->team-1)<2 && (unsigned)(m->squad-1)<32 && bpa_pushing(i)){
        BPCorridor *a=&bp_march[m->team][m->squad];
        if(a->join>0 && a->epoch && f-a->epoch<=540 && a->goal==bp_strategy_goal(m->team,m->squad)){
            BPLRun *run=&bpl_runs[m->team][m->squad];
            for(int j=0;j<run->count;j++){
                BPLRunner *peer=run->runner+j;
                BPTeam *other=bp_team+peer->slot;
                if(peer->slot==i || !peer->body || peer->body!=other->body || !other->mobile ||
                   other->team!=m->team || other->squad!=m->squad)continue;
                if(bp_metres(m->position,other->position)<14 &&
                   fabsf(m->position[1]-other->position[1])<2.5f){gather=1;break;}
            }
        }
    }
    if(clear && (learned || d->sprint || d->fwd<.87f || d->mode!=3 || d->manual ||
       d->enemy || d->nact || d->aimOn || bp_since_hit(i)<105 ||
       bp_react[i].stage || bp_reinforce[i] || bp_rotate[i].phase || !m->mobile ||
       (!gather && (f-g_trapAt[i]>110 || !(bp_siege_push(i)>.12f)))))return;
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
        if((gather && soldier_health(m->body)>=45 && (!bp_react[i].dangerAt || f-bp_react[i].dangerAt>120)) ||
           bf_open_rush(-1,bp_siege_push(i),soldier_health(m->body),0,36,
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
/* A nearby human may have no supply order open. Let one available
   support take a short detour and release him after a drop, a threat
   or stalled progress. Never bind a squad to a stationary player. */
static unsigned bf_covered_until;
static void bf_cover_ammo(void){
    static unsigned next,at;
    static char *client,*life;
    static int previous=-1;
    static float closest;
    unsigned f=H->frame;
    if(!bp_active || bf_ticket[1].since || bf_ticket[1].watch ||
       (next>f && next-f<=60))return;
    next=f+60;
    for(int k=0;k<bp_walk_count;k++){
        BPWalker *w=bp_walk+k;
        if(!w->who || bot_index(w->who)>=0 || !w->body || w->team<1 || w->team>2 ||
           !bf_member(w->who) || player_soldier(w->who)!=w->body || player_vehicle(w->who))continue;
        if(client!=w->who || life!=w->body || at>f){
            client=w->who;life=w->body;bf_covered_until=at=0;previous=-1;
        }
        if(f<bf_covered_until || bf_claimed(client,1) || bf_box_near(w->pos,w->team,1))return;
        int sq=player_squad(client),pick=-1;float best=1e6f,dist=0;
        for(int j=0;j<H->botCount;j++){
            BPTeam *m=bp_team+j;char *pl=H->bots[j];
            if(m->team!=w->team || !m->mobile || (BOT_CLASS(j)&3)!=2 || g_hold[j] ||
               g_rocketVeh[j] || g_nadeAt[j] || g_pickPack[j] || DRIVE(j)->mode!=3 ||
               !bf_giver(j) || m->body!=player_soldier(pl))continue;
            float r=bp_metres(m->position,w->pos),dy=fabsf(m->position[1]-w->pos[1]);
            int same=sq>0 && m->squad==sq;
            if(!(r<=(same?65:38) && dy<=6))continue;
            int a=bf_carrier(pl,2);
            if(!a)continue;
            float cost=r+3*dy-(same?5:0)-(previous==j?9:0)-
                       (kit_gadget_action(pl,"ammobag")==a?4:0);
            if(cost<best){best=cost;pick=j;dist=r;}
        }
        if(pick<0)return;
        BFApproach *r=bf_ammo_run+pick;
        if(pick!=previous || !at || dist<closest-1){
            at=f;closest=dist;
        }else if(f-at>=300){
            previous=-1;bf_covered_until=f+180;r->until=0;return;
        }
        if(previous!=pick)bot_log("supply: approach b=%d range=%.1f",pick,dist);
        previous=pick;r->body=bp_team[pick].body;r->until=f+75;
        memcpy(r->goal,w->pos,12);return;
    }
}
/* A press alone cannot tell the requester where to look. Check a
   currently live, team-associated object with a clear handoff path.
   Existing squad chat is the only fallback-free visible reply path. */
static void bf_ammo_tip(void){
    BFTicket *t=bf_ticket+1;
    if(H->frame%15 || !bf_wants_location(t,H->frame))return;
    if(!t->client || !t->life || !bf_member(t->client) || bot_index(t->client)>=0 ||
       player_soldier(t->client)!=t->life || player_vehicle(t->client)){
        t->locateUntil=0;return;
    }
    int team=player_team(t->client),sq=player_squad(t->client);
    if(team<1 || team>2 || sq<1 || sq>32 ||
       H->frame-br_squads[team][sq].spoken<65)return;
    float p[3],yaw,chosen[3],best=16.f;
    if(!safe_read(t->life+OFF_SOLDIER_POS,p,12) || !sane_pos(p) ||
       !safe_read(t->life+OFF_SOLDIER_YAW,&yaw,4) || !isfinite(yaw))return;
    for(int k=0;k<g_packN;k++){
        float q[3];
        if(g_packKind[k]!=PACK_AMMO || g_packTeam[k]!=team || !pack_valid(g_pack[k]) ||
           !safe_read(g_pack[k]+0x140,q,12) || !sane_pos(q) || !bf_handoff(p,q))continue;
        float dist=bp_metres(p,q);
        if(dist<best){best=dist;memcpy(chosen,q,12);}
    }
    if(best>=16.f)return;
    char msg[96];
    int bearing=bf_clock(chosen[0]-p[0],chosen[2]-p[2],yaw);
    if(bearing<0)snprintf(msg,sizeof msg,"求弹队友脚边有弹药补给。");
    else snprintf(msg,sizeof msg,"求弹队友 %d 点方向约 %.0f 米有弹药补给。",bearing?bearing:12,best);
    br_message(team,sq,BR_LOCAL,-1,msg,1);
    t->located=1;t->locateUntil=0;
    bot_log("assist: located kind=1 range=%.1f bearing=%d",best,bearing);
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
    bf_ammo_tip();
    bf_cover_ammo();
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
        BFApproach *r=bf_ammo_run+i;
        int cover=kind==1 && r->body==s->body && f<r->until;
        if(cover && (!bf_in_zone(s->position,r->goal) || !bf_handoff(s->position,r->goal)))continue;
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
        if(cover && !bf_site(i,s->position))continue;
        if(patient<0 && !cover){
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
        if(cover){
            r->until=0;bf_covered_until=f+600;
            bot_log("supply: player_offer b=%d range=%.1f box=%d",i,bp_metres(s->position,r->goal),
                    kit_gadget_action(pl,"ammobag")==action);
        }
        next[i]=bf_drop[i]=f+360;
        bot_log("field: offer b=%d recipient=%d kind=%d",i,patient,kind);
    }
}
#include "beacon.inc"
