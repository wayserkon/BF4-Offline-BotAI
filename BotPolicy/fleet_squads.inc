/* Pairwise swaps preserve the order of the unaffected infantry squads.
   Keep the last posting briefly across deaths and seat transitions. */
static unsigned bp_posted[MAX_BOTS];
static int bp_post[MAX_BOTS];
static char *bp_post_owner[MAX_BOTS];
static int bp_posting(int i){
    char *p=H->bots[i],*v=player_vehicle(p);
    if(v && vehicle_valid(v) && bp_key_vehicle(v)){
        int job=!rd32(p+0x14e0)?3:bp_essential(i,v)?2:0;
        if(job){
            bp_post_owner[i]=p;bp_posted[i]=H->frame;bp_post[i]=job;
            return job;
        }
    }
    if(bp_post_owner[i]==p && H->frame-bp_posted[i]<1500)return bp_post[i]-1;
    return is_pilot_bot(i);
}
static int bp_fleet_squads(int team,const int *human,int *moves){
    if(!bp_fleet_enabled[team])return 0;
    static unsigned retry[MAX_BOTS];
    int groups[32],ng=0,active[MAX_BOTS],count[33]={0},n=0;
    for(int s=1;s<=32;s++)if(!human[s])groups[ng++]=s;
    if(!ng)return 1;
    for(int pass=0;pass<2;pass++)for(int i=0;i<H->botCount;i++){
        char *pl=H->bots[i];
        if(!pl || player_team(pl)!=team || !!is_pilot_bot(i)!=!pass)continue;
        int q=player_squad(pl);
        if(q<0 || q>32 || human[q])continue;
        active[n++]=i;count[q]++;
    }
    bp_fleet_home[team]=groups[0];
    int duty[MAX_BOTS];
    for(int k=0;k<n;k++)duty[active[k]]=bp_posting(active[k]);
    for(int k=0;k<n;k++){
        int best=k;
        for(int j=k+1;j<n;j++)if(duty[active[j]]>duty[active[best]])best=j;
        if(best==k)continue;
        int a=active[k];active[k]=active[best];active[best]=a;
    }
    for(int pass=0;pass<2 && *moves<4;pass++)for(int rank=0;rank<n && rank/5<ng && *moves<4;rank++){
        int i=active[rank],dst=groups[rank/5];
        char *pl=H->bots[i];int src=player_squad(pl);
        if(src<0 || src>32 || src==dst || H->frame<retry[i] || human[src] ||
           g_boardUntil[i] || g_sRider[i] || g_reviving[i] || g_giveOn[i] ||
           (DRIVE(i)->enemy && !player_vehicle(pl)))continue;
        if(count[dst]>=SQUAD_SIZE){
            if(pass || !src)continue;
            dst=0;
        }
        (*moves)++;
        if(!set_squad(pl,dst)){retry[i]=H->frame+180;continue;}
        count[src]--;count[dst]++;
        if(dst)bot_log("fleet: squad side=%d bot=%d squad=%d pilot=%d duty=%d",team,i,dst,is_pilot_bot(i),duty[i]);
    }
    return 1;
}
