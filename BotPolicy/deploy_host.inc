/* Called on the existing 20-frame roster clock, halfway between updates. */
static void bp_deploy_one(void){
    static unsigned cursor;
    static unsigned wave[3][33];
    static BPRetry retry[MAX_BOTS];
    int count=H->botCount;
    if(count<=0 || count>MAX_BOTS)return;
    for(int off=0;off<count;off++){
        int i=bp_queue_slot(cursor,off,count);
        char *pl=H->bots[i];
        if(!pl)continue;
        if(player_soldier(pl)){retry[i].failures=0;continue;}
        if(bot_wait_revive(pl) || (pl==g_removingPl && H->frame-g_removingAt<15*60))continue;
        float timer=0;
        if(!safe_read(pl+OFF_PLAYER_SPAWN_TIMER,&timer,4) ||
           !bp_eligible(&retry[i],(uintptr_t)pl,H->frame,timer))continue;
        int team=player_team(pl),sq=player_squad(pl);
        if(team<1 || team>2)continue;
        int m=squad_spawn_mate(i);
        unsigned *hq=sq>0 && sq<=32?&wave[team][sq]:NULL;
        if(hq && bp_stagger(&retry[i],H->frame,*hq,m))continue;
        cursor=i+1;
#ifdef BF_COMPOSITION_H
        bf_choose_role(i,team,sq);
#endif
        char a[24];
        if(m>=0){
            snprintf(a,sizeof a,"%d @%d",i,m);
            cmd_spawnfull(a);
            if(player_soldier(pl))g_mateSpawnAt[m]=H->frame;
        }
        if(!player_soldier(pl)){
            m=-1;
            snprintf(a,sizeof a,"%d hq",i);
            cmd_spawnfull(a);
        }
        int ok=player_soldier(pl)!=NULL;
#ifdef BF_COMPOSITION_H
        if(ok){
            bf_check_role(i,team);
            bp_take_lift(i,m);
        }
#endif
        if(ok && m<0 && hq)*hq=H->frame;
        bp_result(&retry[i],H->frame,ok);
        bot_log("policy: deploy bot=%d team=%d mate=%d ok=%d retry=%d",i,
                player_team(pl),m,ok,retry[i].failures);
        return;
    }
}
