/* The regular order handler dispatches a carrier. Change staffing only
   when the squad still lacks rockets and nobody is within reach. */
static int bf_ammo_access(int i,int team){
    BPTeam *u=bp_team+i;
    if(bf_claimed(H->bots[i],1) || bf_recent[i][1]>H->frame)return 1;
    for(int k=0;k<g_packN;k++){
        float p[3];
        if(g_packKind[k]==PACK_AMMO && g_packTeam[k]==team && pack_valid(g_pack[k]) &&
           safe_read(g_pack[k]+0x140,p,12) && bp_metres(u->position,p)<16 &&
           bf_handoff(u->position,p))return 1;
    }
    for(int j=0;j<H->botCount;j++){
        BPTeam *v=bp_team+j;
        if(!v->mobile || v->team!=team || (BOT_CLASS(j)&3)!=2 ||
           !bf_call_safe(bp_metres(u->position,v->position),u->position[1]-v->position[1],
                         bp_since_hit(j),DRIVE(j)->enemy!=NULL))continue;
        if(bf_carrier(H->bots[j],2))return 1;
    }
    return 0;
}
static void bf_backup(int t,int sq,BFShortage *gap){
    static unsigned last[3];
    unsigned f=H->frame;
    if(f-last[t]<10800 || gap->reserved || f-gap->since<2700 || f-gap->at>180 ||
       roster_role(t)>=0 || f-bf_last_change[t]<240 || bp_units[t][sq].count<4 ||
       bp_units[t][sq].fighting || bp_units[t][sq].rockets || bp_units[t][sq].boxes)return;
    int count[4]={0},squad[4]={0},vol=-1;
    for(int i=0;i<H->botCount;i++){
        char *pl=H->bots[i];int k=BOT_CLASS(i);
        if(!pl || player_team(pl)!=t || k>3 || is_pilot_bot(i))continue;
        count[k]++;
        if(player_squad(pl)!=sq)continue;
        squad[k]++;
        BPTeam *s=bp_team+i;BotDrive *d=DRIVE(i);
        if(!player_soldier(pl))return; /* wait for the next natural spawn */
        if(k!=3 || !s->mobile || s->body!=player_soldier(pl) || pl==bp_captain[t][sq] ||
           pl==bp_command[t].owner || bf_owner_role[i]!=pl || f-bp_spawned[i]<1800 ||
           f-bf_changed[i]<1800 || bp_since_hit(i)<900 || d->manual || d->enemy ||
           g_reviving[i] || g_boardUntil[i] || g_giveOn[i] || g_placeAt[i] || g_gliding[i] ||
           g_pickPack[i] || g_hold[i] || player_vehicle(pl))continue;
        int rear=1;
        for(int a=0;a<32;a++)if(bp_flags[a].valid && bp_metres(s->position,bp_flags[a].pos)<90)rear=0;
        if(rear)vol=i;
    }
    if(vol<0 || !bf_spare(3,count,squad))return;
    char *so=bp_team[vol].body;
    SoldierKill_t redeploy=(SoldierKill_t)rd64((void *)(rd64(so)+VT_SOLDIER_KILL));
    if(!redeploy)return;
    gap->volunteer=H->bots[vol];gap->reserved=f+2100;last[t]=f;
    bot_log("staff: emergency support redeploy side=%d squad=%d b=%d",t,sq,vol);
    redeploy(so,1);
}
static void bf_logistics(int t){
    unsigned f=H->frame;
    for(int q=1;q<=32;q++){
        BPForce *u=&bp_units[t][q];BFShortage *gap=&bf_shortage[t][q];
        int threat=0,available=0;
        if(u->empty)for(int i=0;i<H->botCount;i++){
            BPTeam *s=bp_team+i;
            if(s->team!=t || s->squad!=q || !s->mobile || (BOT_CLASS(i)&3)!=1 ||
               bf_launcher(H->bots[i])!=0)continue;
            threat|=bf_vehicle_seen[i] && f-bf_vehicle_seen[i]<540;
            for(int j=0;j<bp_mark_count;j++){
                BPMarker *m=bp_marks+j;
                if(m->team==t && m->armor && m->until>f && f-m->recorded<150 &&
                   bp_metres(m->pos,s->position)<125)threat=1;
            }
            available|=bf_ammo_access(i,t);
        }
        if(!bf_need_support(gap,f,u->empty,threat,available))continue;
        if(f-gap->since<720){
            bf_signal(t,2,1);
            bot_log("staff: anti-vehicle shortage side=%d squad=%d",t,q);
        }
        bf_backup(t,q,gap);
    }
}
