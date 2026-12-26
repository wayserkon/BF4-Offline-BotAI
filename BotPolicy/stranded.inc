/* The drive controller only calls this after 30 s without 5 m of
   displacement while travelling. A parked overwatch has no such timer. */
struct BPHulk {
    char *v;float p[3],hp;int team,attempts,driver;unsigned at,shot,observed;
    char *helper[2];unsigned expires[2];
};
static BPHulk bp_hulks[16];
static void bp_fleet_message(int,char *,int);
static int bp_effective(int j,char *v){
    return g_turFire[j] || (g_gnVeh[j]==v && g_gnGun[j] && g_gnTarget[j] && g_turOn[j]) ||
           (g_gnVeh[j]==v && g_gnShotAt[j] && H->frame-g_gnShotAt[j]<150);
}
static void bp_crew_safety(int i,char *v,float hp,int pinned){
    if(!bp_key_vehicle(v) || g_vehHold)return;
    for(int j=0;j<H->botCount;j++){
        char *pl=H->bots[j];
        if(i==j || player_vehicle(pl)!=v || g_exitUntil[j] || rd32(pl+0x14e0)<=0)continue;
        int usable=bp_effective(j,v);
        if(bp_stay_gunner(hp,usable,bp_essential(j,v),pinned))continue;
        float q[3];
        if(vehicle_is_heli(v) && (!vehicle_pos(v,q) || !bp_landing(q,0,vehicle_speed(v))))continue;
        if(!pinned && hp>.25f && !vehicle_is_heli(v) && vehicle_speed(v)>8)continue;
        g_sRider[j]=0;bp_crew_next[j]=H->frame+600;bot_exit_vehicle(j);
        bot_log("fleet: leave seat b=%d hp=%.2f firing=%d pinned=%d",j,hp,usable,pinned);
    }
}
static int bp_jammed(int i,char *v,const float *p){
    unsigned f=H->frame;
    if((f+i)%30){
        if(bp_stalled[i]==v && bp_recent_combat[i] && f-bp_recent_combat[i]<900)
            DRIVE(i)->fwd=DRIVE(i)->turn=0;
        return 1;
    }
    char *players[128];int team=player_team(H->bots[i]),n=all_players(players,128);
    int player=0,hot=0;
    if(n<1 || n>128)return 1;
    for(int k=0;k<n;k++){
        char *pl=players[k],*ride=player_vehicle(pl),*so=player_soldier(pl);
        int b=bot_index(pl);
        if(ride==v){
            if(b<0)player=1;
            else if(bp_effective(b,v) || bp_since_hit(b)<360 ||
                (g_tgFor[b]==v && g_tgGun[b] && g_tgTarget[b] && g_turOn[b]))hot=1;
            continue;
        }
        if(!so || player_team(pl)!=3-team)continue;
        float x[3];
        if(ride?!vehicle_pos(ride,x):!safe_read(so+OFF_SOLDIER_POS,x,12))continue;
        float d=bp_metres(x,p);
        if(d<110 || (d<180 && gun_sees((float[]){p[0],p[1]+2,p[2]},x,d,ride!=NULL,p)))hot=1;
    }
    if(hot)bp_recent_combat[i]=f;
    if(bp_stalled[i]!=v){
        bp_stalled[i]=v;
        if(!bp_last_report[i] || f-bp_last_report[i]>2700){
            bp_last_report[i]=f;bp_fleet_message(i,v,hot?1:0);
        }
    }
    unsigned quiet=bp_recent_combat[i]?f-bp_recent_combat[i]:f;
    int action=bp_grounded(f-g_progAt[i],quiet,hot,player || g_vehHold,
        vehicle_speed(v)<1.5f && !g_rideFor[i]);
    BotDrive *d=DRIVE(i);
    if(action==BP_ANCHOR){
        if(!player)bp_crew_safety(i,v,vehicle_health_frac(v),1);
        d->fwd=d->turn=0;
        if(!((f+i)%300))bot_log("fleet: fixed fire b=%d",i);
        return 1;
    }
    if(action==BP_RETRY){
        if(!g_vreverseUntil[i] || f>g_vreverseUntil[i]+180){
            g_vpathN[i]=0;g_vreverseUntil[i]=f+85;
        }
        return 1;
    }
    int slot=g_badN++%16;
    g_badVeh[slot]=v;g_badUntil[slot]=f+120*60;
    BPHulk *h=&bp_hulks[slot];
    *h=(BPHulk){.v=v,.team=team,.at=f,.driver=i,.hp=vehicle_health_frac(v)};
    memcpy(h->p,p,12);
    bp_fleet_message(i,v,2);
    for(int j=0;j<H->botCount;j++)if(player_vehicle(H->bots[j])==v){
        g_sRider[j]=0;g_pilotRideAt[j]=f;bp_crew_next[j]=f+360;
        bp_manual_exit[j]=f+600;bot_exit_vehicle(j);
    }
    d->fwd=d->turn=0;g_progAt[i]=0;
    bp_stalled[i]=NULL;
    bot_log("fleet: abandon b=%d side=%d quiet=%u",i,team,quiet);
    return 1;
}
static int bp_clear_hulk(BPHulk *h){
    char *v=h->v;float p[3];
    if(!v || !vehicle_valid(v) || !vehicle_bad(v) || !vehicle_pos(v,p) ||
       !(bp_metres(p,h->p)<2.5f) || !(vehicle_speed(v)<.7f) ||
       vehicle_occupied(v) || vehicle_used_at(v)>h->at+180 ||
       !(vehicle_health_frac(v)>0 && vehicle_health_frac(v)<=h->hp+.01f))return 0;
    char *players[128];int n=all_players(players,128);
    if(n<1 || n>128)return 0;
    for(int j=0;j<n;j++){
        char *pl=players[j],*so=player_soldier(pl),*ride=player_vehicle(pl);float q[3];
        if(ride==v)return 0;
        if(!so && !ride)continue;
        if(ride?!vehicle_pos(ride,q):!safe_read(so+OFF_SOLDIER_POS,q,12))return 0;
        if(!(bp_metres(q,p)>(player_team(pl)==h->team?24.f:110.f)))return 0;
    }
    for(int j=0;j<g_vregN;j++){
        char *other=g_vreg[j];float q[3];
        if(other!=v && vehicle_valid(other) && vehicle_pos(other,q) && bp_metres(q,p)<22)return 0;
    }
    return 1;
}
/* A nearby idle engineer may use the ordinary rocket controller only on
   this team's confirmed wreck. Stop if the server ignores the first hit. */
static int bp_scrap(int i,char *v,int fire){
    BPHulk *h=bp_scrapping[i];
    if(!h || h->v!=v || h->team!=player_team(H->bots[i]) || bp_since_hit(i)<300 ||
       h->attempts>=3 || H->frame-h->at>=7200)return 0;
    if(!fire && (H->frame+i)%12)return 1;
    if(!bp_clear_hulk(h))return 0;
    if(fire){
        float hp=vehicle_health_frac(v);
        if(h->attempts && hp>=h->hp-.005f)return 0;
        h->hp=hp;h->attempts++;h->shot=H->frame;
        bot_log("fleet: recycle attempt=%d b=%d",h->attempts,i);
    }
    return 1;
}
static char *bp_recycle(int i,int side,const float *me){
    if((BOT_CLASS(i)&3)!=1 || bp_since_hit(i)<600)return NULL;
    for(int j=0;j<16;j++){
        BPHulk *h=bp_hulks+j;
        if(!h->v || h->team!=side || H->frame-h->at<900 || H->frame-h->at>=7200 ||
           h->attempts>=3 || (h->shot && H->frame-h->shot<540) ||
           bp_metres(h->p,me)>64 || bp_metres(h->p,me)<26)continue;
        if(h->attempts && (!vehicle_valid(h->v) || vehicle_health_frac(h->v)>=h->hp-.005f))continue;
        int claimed=0;
        for(int j=0;j<H->botCount;j++)if(bp_scrapping[j]==h)claimed=1;
        if(claimed)continue;
        char *pl=H->bots[i];
        if((h->driver!=i && !(h->helper[0]==pl && H->frame<h->expires[0]) &&
             !(h->helper[1]==pl && H->frame<h->expires[1])) ||
           bf_launcher(pl)<3 || !bp_clear_hulk(h))continue;
        float eye[]={me[0],me[1]+1.6f,me[2]},hit[3];
        if(ray_hit(eye,h->p,hit,NULL)>0 && bp_metres(hit,h->p)>4)continue;
        h->shot=H->frame;bp_scrapping[i]=h;
        return h->v;
    }
    return NULL;
}
