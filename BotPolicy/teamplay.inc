/* Put smoke between the push and a dated hostile sighting. Delay a nearby
   wave only briefly, never take over a rescue, a duel or a manual order. */
static int bf_throw_plan(int i,const float *p){
    BPTeam *s=bp_team+i;int kind=bf_grenade[i];
    if(!s->mobile || g_nadeLife[i]>=2 || H->frame<bp_throw_after[i] ||
       (kind!=BF_SMOKE && kind!=BF_FIRE && kind!=BF_FLASH && kind!=BF_FLARE))return 0;
    BotDrive *d=DRIVE(i);unsigned f=H->frame;
    int allies=0;float best=1e5f;const float *target=NULL;
    for(int j=0;j<H->botCount;j++){
        BPTeam *m=bp_team+j;
        if(!m->mobile || m->team!=s->team)continue;
        if(i!=j && bp_metres(m->position,p)<16 && fabsf(p[1]-m->position[1])<3)allies++;
        if(!m->reported || f-m->reported>154)continue;
        float r=bp_metres(m->contact,p);
        if(!(r>10 && r<47) || fabsf(p[1]-m->contact[1])>3)continue;
        float score=r+.11f*(f-m->reported)+(s->squad==m->squad?0:7);
        if(score<best){target=m->contact;best=score;}
    }
    if(!target || (kind!=BF_SMOKE && !allies))return 0;
    int wounded=soldier_health(s->body)<44;
    if(kind==BF_SMOKE && !allies && !s->front && !wounded)return 0;
    float dx=target[0]-p[0],dz=target[2]-p[2],r=hypotf(dx,dz);
    if(!(r>10))return 0;
    float yaw;
    if(!safe_read(s->body+OFF_SOLDIER_YAW,&yaw,4) ||
        (dx*sinf(yaw)+dz*cosf(yaw))/r<.54f)return 0;
    float dist=fminf(23,r-1);
    switch(kind){
        case BF_SMOKE:
            dist=fmaxf(10.6f,fminf(22,r*.70f));break;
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
    int reason=0;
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
    if(kind==BF_SMOKE)bot_log("field: screen_plan b=%d reason=%d",i,reason);
    return 1;
}
#include "sequence.inc"
static void bf_wave(int i,BotDrive *d,const float *p,int learned){
    if(!bf_ring || !bp_team[i].front || d->mode!=3 || d->manual || d->enemy || d->nact ||
       g_inCover[i] || g_giveOn[i] || g_boardUntil[i] || g_gliding[i] || g_hold[i] ||
       H->frame<d->reloadUntil || H->frame<d->sideUntil || H->frame<d->vaultUntil)return;
    unsigned f=H->frame;
    for(int j=0;j<16;j++){
        BFArea *z=bf_zones+j;
        if(!z->end || f>=z->end || z->team!=bp_team[i].team ||
           fabsf(p[1]-z->p[1])>3 || bp_metres(p,z->p)>23)continue;
        float goal[]={d->tx,p[1],d->tz};
        if(!bf_cloud(p,goal,z->p,6.f))continue;
        if(z->kind==BF_FIRE){
            if(f>=z->start && bp_metres(p,z->p)<9 && bp_metres(p,z->p)>4){
                d->fwd=0;d->sprint=0;return;
            }
        }else if((!learned && z->kind==BF_SMOKE) || z->kind==BF_FLASH){
            if(f<z->start && z->start-f<49 && bp_metres(p,z->p)>7 && bp_since_hit(i)>140){
                d->sprint=0;d->fwd=fminf(d->fwd,.22f);
            }else if(f>=z->start && d->fwd>.85f && fabsf(d->turn)<.26f && soldier_health(bp_team[i].body)>=44){
                d->fwd=1;d->sprint=1;
            }
        }
    }
}
static void bf_team_drive(int i,BotDrive *d){
    bf_review_route(i,d);
    int learned=bf_advance(i,d,bp_team+i);
    if(bp_team[i].mobile)bf_wave(i,d,bp_team[i].position,learned);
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

/* A carrier with a nearby patient can quick-drop without waiting for a
   broadcast. Only use the verified quick slot, no guessed gadget IDs. */
/* Check ground, same floor, immediate threats and access. Never use an
   enemy's unobserved location to choose a drop. */
static int bf_site(int i,const float *p){
    if(!sane_pos(p) || bp_since_hit(i)<180 || g_gliding[i] || g_reviving[i] ||
       DRIVE(i)->enemy || DRIVE(i)->manual || DRIVE(i)->jumpUntil>H->frame ||
       DRIVE(i)->vaultUntil>H->frame || g_boardUntil[i])return 0;
    float a[]={p[0]+.43f,p[1]+.53f,p[2]},b[]={a[0],p[1]-.84f,a[2]},hit[3],normal[3];
    return ray_hit(a,b,hit,normal)>0 && normal[1]>.62f && fabsf(hit[1]-p[1])<.52f;
}
static int bf_safe_cache(int i,char *body,const float *me,const float *target){
    return body && g_give[i].act==13 && hypotf(me[0]-target[0],me[2]-target[2])<=9.f &&
           kit_gadget_action(H->bots[i],bf_jobs[i].kind==1?"ammobag":"/u_medkit")==13 &&
           bf_handoff(me,target) && bf_site(i,me);
}
static int bf_box_near(const float *p,int team,int kind){
    for(int k=0;k<g_packN;k++){
        float q[3];
        if(g_packKind[k]==kind && g_packTeam[k]==team && pack_valid(g_pack[k]) &&
           safe_read(g_pack[k]+0x140,q,12) && fabsf(q[1]-p[1])<1.75f && bp_metres(p,q)<10)return 1;
    }
    return 0;
}
static void bf_offer(void){
    static unsigned next[MAX_BOTS],pulse[MAX_BOTS];
    static unsigned station[MAX_BOTS],last[MAX_BOTS];
    static int side[MAX_BOTS],resource[MAX_BOTS];
    static float where[MAX_BOTS][3];
    unsigned f=H->frame;
    for(int i=0;i<H->botCount;i++){
        BPTeam *s=bp_team+i;char *pl=H->bots[i];
        if(pulse[i] && f>=pulse[i]){
            if(g_inject[i].n && g_inject[i].hash[0]==IN_QUICK_GADGET1)g_inject[i].n=0;
            pulse[i]=0;
        }
        if((f+i)%42 || !s->mobile || s->body!=player_soldier(pl) ||
           g_reviving[i] || g_giveOn[i] || f<next[i] || !bf_giver(i))continue;
        int slot=BOT_CLASS(i)&3;
        if((slot!=0 && slot!=2) || gear_entry(pl,kClassGear[slot][0])!=13)continue;
        int kind=slot==2?1:2,patient=-1;
        float score=0;
        for(int j=0;j<H->botCount;j++){
            BPTeam *m=bp_team+j;
            if(!m->mobile || m->team!=s->team || m->body!=player_soldier(H->bots[j]) ||
               bp_metres(m->position,s->position)>5.5f ||
               fabsf(m->position[1]-s->position[1])>1.65f ||
               bf_recent[j][kind]>f || bf_claimed(H->bots[j],kind))continue;
            float v=bf_level(j,kind);
            /* A full bolt-action rifle may carry fewer rounds than a
               single rifle magazine. Require relative depletion too. */
            float need=(slot==2?bf_capacity[j]*.70f:83.f)-v;
            if(v<0 || need<=score)continue;
            if(i!=j && !bf_handoff(s->position,m->position))continue;
            score=need;patient=j;
        }
        if(patient<0){
            if(s->team<1 || s->team>2 || f<station[i] || f-g_fightSoldierAt[i]<300 ||
               kit_gadget_action(pl,kind==1?"ammobag":"/u_medkit")!=13)continue;
            int crowd=0,duplicate=0;
            for(int j=0;j<H->botCount;j++){
                BPTeam *m=bp_team+j;
                if(j!=i && m->mobile && m->team==s->team && fabsf(m->position[1]-s->position[1])<2 &&
                   bp_metres(m->position,s->position)<13)crowd++;
                if(last[j] && f-last[j]<1150 && side[j]==s->team && resource[j]==kind &&
                   bp_metres(where[j],s->position)<14)duplicate=1;
            }
            int atFlag=0;
            for(int k=0;k<32;k++)if(bp_flags[k].valid && bp_metres(bp_flags[k].pos,s->position)<33){
                atFlag=1;break;
            }
            if(!crowd || (!atFlag && (crowd<2 || f<1800)) || duplicate ||
               bf_box_near(s->position,s->team,kind) || !bf_site(i,s->position))continue;
        }
        int stock,reserve;
        if(bf_stock(s->body,2,&stock,&reserve) && stock+reserve==0)continue;
        if(patient>=0)bf_observe(patient,kind);
        else {
            station[i]=f+1650;last[i]=f;side[i]=s->team;resource[i]=kind;
            memcpy(where[i],s->position,12);
            bot_log("field: cache b=%d kind=%d team=%d",i,kind,s->team);
        }
        g_inject[i].hash[0]=IN_QUICK_GADGET1;g_inject[i].val[0]=1;g_inject[i].n=1;
        DRIVE(i)->swapAt=f;pulse[i]=f+25;next[i]=bf_drop[i]=f+538;
        bot_log("field: offer b=%d recipient=%d kind=%d",i,patient,kind);
    }
}
