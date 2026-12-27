/* Only issue a native gadget action. An inventory change cannot identify a
   server spawn point. Keep placement estimates separate from spawn logic. */
typedef struct {
    char *life;
    unsigned at,until,next,serial;
    int action,before,team,sq,waiting,raid,pressed,veto,held;
    float p[3];
} BPSBeacon;
static BPSBeacon bps_nodes[MAX_BOTS];
static int bpcg_friendly_radio(int,int,const float *,float);
/* Leave the heading alone. Verify the patch in front of the scout as well
   as the ground underfoot, so a good hiding place is not a solid wall. */
static int bps_clear_drop(char *body,const float *p){
    float yaw;
    if(!safe_read(body+OFF_SOLDIER_YAW,&yaw,4) || !isfinite(yaw))return 0;
    float a[]={p[0],p[1]+.64f,p[2]};
    float b[]={p[0]+sinf(yaw),a[1],p[2]+cosf(yaw)};
    float c[]={b[0],p[1]-.65f,b[2]},hit[3],normal[3];
    return bf_line_open(a,b) && ray_hit(b,c,hit,normal)>0 && normal[1]>.62f &&
           fabsf(hit[1]-p[1])<.48f && !nav_is_water(g_nav,hit[0],hit[1],hit[2]);
}
/* Only friendly sightings and reports. An isolated scout is often the
   last safe squad deployment option. Don't draw a radio under fire. */
static int bps_exposed(int i,int team,const float *p){
    unsigned f=H->frame;
    if(!(soldier_health(bp_team[i].body)>=46))return 1;
    for(int j=0;j<bp_mark_count;j++){
        BPMarker *m=bp_marks+j;
        if(m->team==team && m->until>f && f-m->recorded<=150 &&
           fabsf(m->pos[1]-p[1])<5 && bp_metres(p,m->pos)<(m->armor?46:31))return 1;
    }
    for(int j=0;j<H->botCount;j++){
        BPTeam *s=bp_team+j;
        if(s->team!=team || !s->mobile)continue;
        if(s->reported && f-s->reported<210 && bp_metres(s->contact,p)<34)return 1;
        if(j!=i && bp_metres(p,s->position)<17 && (DRIVE(j)->enemy || bp_since_hit(j)<125))return 1;
    }
    return 0;
}
/* Placement uses the native fire input 50..69 frames after the decision.
   Recheck the actual actor, item and safety before that input. Leave the
   native primary-weapon restoration sequence intact on cancellation. */
static int bps_release(int i,char *so){
    BPSBeacon *b=bps_nodes+i;
    if(!b->waiting || g_placeAt[i]!=b->at)return 1;
    if(b->veto)return 0;
    BotDrive *d=DRIVE(i);char *pl=H->bots[i];unsigned age=H->frame-b->at;
    int ok=bp_active && g_nav && !g_navBuilding && !is_rush_mode() &&
           g_nav->serial==b->serial && so && b->life==so &&
           bp_team[i].body==so && player_team(pl)==b->team && player_squad(pl)==b->sq &&
           !d->manual && !d->enemy && !player_vehicle(pl) && !g_gliding[i] &&
           bp_since_hit(i)>=180 && !g_reviving[i] && !g_boardUntil[i] &&
           !g_giveOn[i] && !g_inCover[i] && kit_gadget_action(pl,"beacon")==b->action;
    if(ok && (!b->pressed || age==58 || age==66)){
        float p[3];
        ok=safe_read(so+OFF_SOLDIER_POS,p,12) && bp_metres(p,b->p)<1.35f &&
           bf_site(i,p) && bps_clear_drop(so,p) && (!b->raid || !bps_exposed(i,b->team,p));
    }
    if(ok && (age-50)%4==0){
        int mag,reserve,slot=-1;
        if(bc_ammo(pl,&mag,&reserve,&slot) && slot>=0)b->held=slot;
    }
    int wrong=b->held>=0 && b->held!=(b->action==13?2:5);
    if(ok && !wrong && (b->before<0 || bf_gadget_count(pl,b->action)>=b->before)){
        b->pressed=1;return 1;
    }
    if(!d->manual && b->pressed && d->nact==1 && d->act[0]==ACT_FIRE)d->nact=0;
    if(!ok || !wrong || age>=66){b->veto=1;bps_brace[i]=0;}
    return 0;
}
static void bps_beacons(void){
    if(!bp_active || !g_nav || g_navBuilding || is_rush_mode())return;
    unsigned f=H->frame;
    static unsigned serial,last;
    if(serial!=g_nav->serial || f<last){
        for(int i=0;i<MAX_BOTS;i++){
            BPSBeacon *b=bps_nodes+i;
            if(i<H->botCount && b->waiting && g_placeAt[i]==b->at && f-b->at<70){
                BotDrive *d=DRIVE(i);
                if(!d->manual && b->pressed && d->nact==1 && d->act[0]==ACT_FIRE)d->nact=0;
                bps_brace[i]=0;b->veto=1;
            }else *b=(BPSBeacon){0};
        }
        serial=g_nav->serial;
    }
    last=f;
    for(int i=0;i<H->botCount;i++){
        BPSBeacon *b=bps_nodes+i;
        char *pl=H->bots[i];BPTeam *s=bp_team+i;BotDrive *d=DRIVE(i);
        if(b->waiting && f-b->at>=97){
            int same=b->serial==serial && b->life==player_soldier(pl) && player_team(pl)==b->team &&
                     kit_gadget_action(pl,"beacon")==b->action;
            int left=same?bf_gadget_count(pl,b->action):-1;
            int used=left>=0 && b->before>left;
            if(used)bf_spent_gear(i,b->life,b->action==13?2:5);
            b->until=used?f+3300:0;b->waiting=0;
            if(!used)b->next=f+305;
            bot_log("beacon: review b=%d before=%d left=%d used=%d raid=%d team=%d",
                    i,b->before,left,used,b->raid,b->team);
        }
        if((f+i)%36 || (BOT_CLASS(i)&3)!=3 || b->waiting || !s->mobile ||
           s->team<1 || s->team>2 || !s->squad || s->body!=player_soldier(pl) ||
           f-g_fightSoldierAt[i]<240 || d->mode!=3 || g_placeAt[i] ||
           g_nadeAt[i] || g_prone[i] || g_rocketVeh[i] ||
           !bf_giver(i) || bf_exiting(i) || f<d->sideUntil || f<d->backUntil)continue;
        float *p=s->position,desire=bp_raid_drive(i);
        float depth=bp_foothold(s->team,p);
        float intent=depth>0?fmaxf(bp_infiltration(s->team,s->squad),bp_relay(i)):0;
        float rear=bps_rear(depth,intent,desire);
        int deep=desire>0?bp_raid_goal(i):-1;
        int raid=deep>=0 && deep<32 && deep<g_flagN && bp_flags[deep].valid &&
                 !flag_ours(deep,s->team) && !bp_guarded(deep,s->team);
        int personal=raid;
        if(rear>0){raid=1;desire=fmaxf(desire,rear);}
        int cooling=s->body==b->life && f<b->next;
        if(cooling && (!raid || b->team!=s->team || !b->until || f-b->at<1200))continue;
        int act=kit_gadget_action(pl,"beacon");
        if(act!=13 && act!=14)continue;
        int stock=bf_gadget_count(pl,act);
        if(stock==0 || (raid && stock<0) || !bf_site(i,p) || nav_is_water(g_nav,p[0],p[1],p[2]))continue;
        if((raid && bps_exposed(i,s->team,p)) ||
           bpcg_friendly_radio(s->team,s->squad,p,rear>0?44.f:29.f))continue;
        int order=bp_strategy_goal(s->team,s->squad),goal=-1;
        float best=1e6f,gain=0;
        if(personal){
            goal=deep;
            const float *dest=bp_flags[goal].pos;
            float distance=bp_metres(p,dest);
            gain=bp_raid_origin(i)-distance;
            if((!rear && !bps_raid_reach(distance,gain)) || fabsf(p[1]-dest[1])>14)continue;
        }else for(int k=0;k<g_flagN && k<32;k++){
            BPFlag *flag=bp_flags+k;
            if(!flag->valid || (flag->state[s->team]==BP_OWN && k!=order))continue;
            if(raid && (flag_ours(k,s->team) || bp_guarded(k,s->team) || fabsf(flag->pos[1]-p[1])>14))continue;
            float dist=bp_metres(flag->pos,p);
            if(dist>(raid?180:76) || dist<9)continue;
            float price=dist+.27f*hypotf(flag->pos[0]-d->tx,flag->pos[2]-d->tz)-(k==order?13:0);
            if(price<best){best=price;goal=k;}
        }
        if(goal<0)continue;
        float *g=bp_flags[goal].pos,dx=p[0]-g[0],dz=p[2]-g[2],cx=0,cz=0;
        if(cooling && !bps_relay_ready(desire,stock,f-b->at,bp_metres(p,b->p),
                                       bp_metres(b->p,g)-bp_metres(p,g)))continue;
        int duplicate=0,crowd=0,threat=0,front=0;
        for(int j=0;j<H->botCount;j++){
            BPSBeacon *o=bps_nodes+j;
            if(o->team==s->team && o->until>f &&
               bps_overlap(s->squad,o->sq,p[1]-o->p[1],bp_metres(p,o->p),rear>0)){duplicate=1;break;}
            BPTeam *m=bp_team+j;
            if((j==i && !raid) || s->team!=m->team || !m->mobile)continue;
            if(m->reported && f-m->reported<210){
                float range=bp_metres(m->contact,p);
                if(range<14)threat=1;
                if(range>=14 && range<=34)front=1;
            }
            if(j==i)continue;
            float gap=bp_metres(p,m->position);
            if(gap<6)crowd++;
            if(raid && gap<17 && (DRIVE(j)->enemy || bp_since_hit(j)<125))front=1;
            cx+=m->position[0]-g[0];cz+=m->position[2]-g[2];
        }
        if(duplicate || threat || (raid && (front || crowd>2)))continue;
        float cosine=(cx*dx+cz*dz)/fmaxf(1,hypotf(cx,cz)*hypotf(dx,dz));
        /* Save the radio for the approach to the flag. When fighting is
           farther out, a sheltered position behind that fight also works. */
        if(!raid && !front && bp_metres(p,g)>(cosine<.55f?39:46))continue;
        float a[]={p[0],p[1]+.68f,p[2]},to[]={g[0],g[1]+1.45f,g[2]};
        int shield=!bf_line_open(a,to),walls=0;
        for(int k=0;k<4;k++){
            float step=k&1?2.6f:-2.6f;
            float q[]={a[0]+(k<2?step:0),a[1],a[2]+(k>=2?step:0)};
            walls+=!bf_line_open(a,q);
        }
        float chance=0;
        if(raid){
            chance=bps_raid_chance(desire,bp_metres(p,g),p[1]-g[1],cosine,shield,walls,crowd,threat,front,gain);
            chance=bps_rear_chance(rear,chance,bp_metres(p,g),p[1]-g[1],shield,walls,crowd,threat,front);
            /* One draw per area for several seconds, not every scan while
               standing still. Another suitable corner gets its own draw. */
            unsigned patch=(unsigned)(int)floorf(p[0]/7)*3191u+(unsigned)(int)floorf(p[2]/7)*2707u;
            unsigned roll=bf_mix(patch+i*739u+f/480+goal*557u);
            if((roll>>8)/16777216.f>=chance || !bps_clear_drop(s->body,p))continue;
        }else{
            float score=bps_score(bp_metres(p,g),p[1]-g[1],cosine,shield,walls,crowd,threat,
                                  (bf_mix(f+i*731u)>>8)/16777216.f);
            if(score<(cosine<.55f?.57f:f-g_fightSoldierAt[i]<1100?.70f:.55f))continue;
        }
        *b=(BPSBeacon){.life=s->body,.at=f,.until=f+150,.next=f+3300,.serial=serial,.action=act,
            .before=stock,.team=s->team,.sq=s->squad,.waiting=1,.raid=raid,.held=-1};
        memcpy(b->p,p,12);
        g_placeAt[i]=f;bps_brace[i]=f+72;
        g_placeHash[i]=act==14?0x33ebbc17u:0x33ebbc16u;
        g_inject[i].hash[0]=g_placeHash[i];g_inject[i].val[0]=1;g_inject[i].n=1;d->swapAt=f;
        bot_log("beacon: attempt b=%d flag=%d range=%.1f dy=%.1f approach=%.2f shield=%d walls=%d raid=%d team=%d drive=%.2f chance=%.2f resupply=%d rear=%.2f",
                i,goal,bp_metres(p,g),p[1]-g[1],cosine,shield,walls,raid,s->team,desire,chance,cooling,rear);
    }
}
