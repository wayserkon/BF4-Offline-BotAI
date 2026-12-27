/* Only issue a native gadget action. An inventory change cannot identify a
   server spawn point. Keep placement estimates separate from spawn logic. */
typedef struct {
    char *life;
    unsigned at,until,next;
    int action,before,team,sq,waiting,raid;
    float p[3];
} BPSBeacon;
static BPSBeacon bps_nodes[MAX_BOTS];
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
static void bps_beacons(void){
    if(!bp_active || !g_nav || g_navBuilding || is_rush_mode())return;
    unsigned f=H->frame;
    static unsigned serial;
    if(serial!=g_nav->serial){
        memset(bps_nodes,0,sizeof bps_nodes);serial=g_nav->serial;
    }
    for(int i=0;i<H->botCount;i++){
        BPSBeacon *b=bps_nodes+i;
        char *pl=H->bots[i];BPTeam *s=bp_team+i;BotDrive *d=DRIVE(i);
        if(b->waiting && f-b->at>=97){
            int same=b->life==player_soldier(pl) && player_team(pl)==b->team &&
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
        float desire=bp_raid_drive(i);
        int deep=desire>0?bp_raid_goal(i):-1;
        int raid=deep>=0 && deep<32 && deep<g_flagN && bp_flags[deep].valid &&
                 !flag_ours(deep,s->team) && !bp_guarded(deep,s->team);
        int cooling=s->body==b->life && f<b->next;
        if(cooling && (!raid || b->team!=s->team || !b->until || f-b->at<1200))continue;
        int act=kit_gadget_action(pl,"beacon");
        if(act!=13 && act!=14)continue;
        int stock=bf_gadget_count(pl,act);
        float *p=s->position;
        if(stock==0 || (raid && stock<0) || !bf_site(i,p) || nav_is_water(g_nav,p[0],p[1],p[2]))continue;
        int order=bp_strategy_goal(s->team,s->squad),goal=-1;
        float best=1e6f,gain=0;
        if(raid){
            goal=deep;
            const float *dest=bp_flags[goal].pos;
            float distance=bp_metres(p,dest);
            gain=bp_raids[i].originDistance-distance;
            if(!bps_raid_reach(distance,gain) || fabsf(p[1]-dest[1])>14)continue;
            if(cooling && !bps_relay_ready(desire,stock,f-b->at,bp_metres(p,b->p),
                                           bp_metres(b->p,dest)-distance))continue;
        }else for(int k=0;k<g_flagN && k<32;k++){
            BPFlag *flag=bp_flags+k;
            if(!flag->valid || (flag->state[s->team]==BP_OWN && k!=order))continue;
            float dist=bp_metres(flag->pos,p);
            if(dist>76 || dist<9)continue;
            float price=dist+.27f*hypotf(flag->pos[0]-d->tx,flag->pos[2]-d->tz)-(k==order?13:0);
            if(price<best){best=price;goal=k;}
        }
        if(goal<0)continue;
        float *g=bp_flags[goal].pos,dx=p[0]-g[0],dz=p[2]-g[2],cx=0,cz=0;
        int duplicate=0,crowd=0,threat=0,front=0;
        for(int j=0;j<H->botCount;j++){
            BPSBeacon *o=bps_nodes+j;
            if(o->team==s->team && o->until>f && fabsf(p[1]-o->p[1])<2.4f &&
               bp_metres(p,o->p)<(o->sq==s->squad?29:11)){duplicate=1;break;}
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
        *b=(BPSBeacon){.life=s->body,.at=f,.until=f+150,.next=f+3300,.action=act,
            .before=stock,.team=s->team,.sq=s->squad,.waiting=1,.raid=raid};
        memcpy(b->p,p,12);
        g_placeAt[i]=f;bps_brace[i]=f+72;
        g_placeHash[i]=act==14?0x33ebbc17u:0x33ebbc16u;
        g_inject[i].hash[0]=g_placeHash[i];g_inject[i].val[0]=1;g_inject[i].n=1;d->swapAt=f;
        bot_log("beacon: attempt b=%d flag=%d range=%.1f dy=%.1f approach=%.2f shield=%d walls=%d raid=%d team=%d drive=%.2f chance=%.2f resupply=%d",
                i,goal,bp_metres(p,g),p[1]-g[1],cosine,shield,walls,raid,s->team,desire,chance,cooling);
    }
}
