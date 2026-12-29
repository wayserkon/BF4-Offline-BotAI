#ifdef BF_COMPOSITION_H
/* Three independent observations: selected squadmate, new body, and a
   default deployment near an owned rear flag. No spawn entity reads. */
typedef struct {
    char *player,*body;
    int team,sq;
    unsigned at,serial;
    float depth;
} BPDRelay;
typedef struct {char *flag;unsigned at,serial;float pos[3];} BPDBirth;
static BPDRelay bpd_arrived[MAX_BOTS];
static BPDBirth bpd_birth[3][32];
static float bpd_pending_depth[MAX_BOTS];
static void bp_relay_reset(void){
    memset(bpd_arrived,0,sizeof bpd_arrived);
    memset(bpd_birth,0,sizeof bpd_birth);
    memset(bpd_pending_depth,0,sizeof bpd_pending_depth);
}
static float bp_relay_offer(int i){
    return (unsigned)i<MAX_BOTS?bpd_pending_depth[i]:0;
}
static float bp_relay(int i){
    if(i<0 || i>=H->botCount || i>=MAX_BOTS || !g_nav || g_navBuilding)return 0;
    BPDRelay *r=bpd_arrived+i;char *pl=H->bots[i];
    return pl && r->player==pl && r->body && r->serial==g_nav->serial &&
        H->frame-r->at<720 && bp_spawned[i]==r->at && player_soldier(pl)==r->body &&
        player_team(pl)==r->team && player_squad(pl)==r->sq && !DRIVE(i)->manual &&
        !player_vehicle(pl)?r->depth:0;
}
static int bp_rear_spawn(int team,const float *pos){
    if(team<1 || team>2 || !pos || !g_nav || g_navBuilding)return 0;
    for(int k=0;k<32 && k<g_flagN;k++){
        BPDBirth *seen=&bpd_birth[team][k];
        if(!seen->flag)continue;
        float flag[3];
        if(seen->serial!=g_nav->serial || H->frame-seen->at>=1200 ||
           g_flag[k]!=seen->flag || !flag_pos(k,flag) || !flag_ours(k,team) ||
           !bpd_local(seen->pos,flag,30)){
            seen->flag=NULL;
            continue;
        }
        if(bpd_local(flag,pos,6))return 1;
    }
    return 0;
}
static float bpd_intent(int i,int mate,int team,int sq,float *target){
    if(mate<0 || mate>=H->botCount || sq<1 || sq>32 || !g_nav || g_navBuilding ||
       DRIVE(i)->manual || DRIVE(mate)->manual || is_pilot_bot(i) || is_pilot_bot(mate))return 0;
    char *anchor=H->bots[mate],*so=anchor?player_soldier(anchor):NULL;
    if(!so || player_team(anchor)!=team || player_squad(anchor)!=sq || player_vehicle(anchor) ||
       !safe_read(so+OFF_SOLDIER_POS,target,12) || !sane_pos(target))return 0;
    float depth=bp_foothold(team,target);
    return depth>0 && depth<=1?depth:0;
}
static void bpd_landed(int i,int team,int sq,int requested,int mate,float intent,const float *target){
    char *pl=H->bots[i],*so=player_soldier(pl);
    float pos[3];
    if(!so || !g_nav || g_navBuilding || bp_spawned[i]!=H->frame || player_team(pl)!=team ||
       player_squad(pl)!=sq || player_vehicle(pl) || is_pilot_bot(i) || DRIVE(i)->manual ||
       !safe_read(so+OFF_SOLDIER_POS,pos,12) || !sane_pos(pos) || (!pos[0] && !pos[2]))return;
    float depth=bp_foothold(team,pos);
    if(!(depth>0 && depth<=1))return;
    if(requested>=0 && (mate!=requested || !intent || !bpd_local(pos,target,9)))return;
    bpd_arrived[i]=(BPDRelay){pl,so,team,sq,H->frame,g_nav->serial,depth};
    int nearby=-1;
    /* The default API can also choose an arbitrary point. Only report
       regional evidence. Never infer a flag from a squad request or retry. */
    if(requested<0){
        float best=31;
        for(int k=0;k<32 && k<g_flagN;k++){
            float q[3];
            if(!g_flag[k] || !flag_pos(k,q) || !flag_ours(k,team) || !bpd_local(pos,q,30))continue;
            float d=hypotf(pos[0]-q[0],pos[2]-q[2]);
            if(d<best){best=d;nearby=k;}
        }
        if(nearby>=0){
            BPDBirth *seen=&bpd_birth[team][nearby];
            *seen=(BPDBirth){.flag=g_flag[nearby],.at=H->frame,.serial=g_nav->serial};
            memcpy(seen->pos,pos,12);
        }
    }
    bot_log("policy: rear_arrival bot=%d team=%d frame=%u mate=%d depth=%.2f default_near=%d",
            i,team,H->frame,mate,depth,nearby);
}
#endif

/* Called on the existing 20-frame roster clock, halfway between updates. */
static void bp_deploy_one(void){
    static unsigned cursor;
    static unsigned wave[3][33];
    static BPRetry retry[MAX_BOTS];
    static BPDeployWindow window;
    static uint64_t level;
    int count=H->botCount;
    if(count<=0 || count>MAX_BOTS)return;
    uint64_t map=0;
#ifdef BF_FIELD
    map=current_level();
#endif
    /* Roster pointers can survive a map transition. Keep this reset
       independent from the tactical observer restarting mid-round. */
    if(level!=map || H->frame<window.frame){
        level=map;cursor=0;
        memset(wave,0,sizeof wave);
        memset(retry,0,sizeof retry);
        window=(BPDeployWindow){0};
    }
    bp_window_tick(&window,H->frame);
    int queue[MAX_BOTS],n=0;
    unsigned priority[MAX_BOTS];
    /* Stable order for ties. Gather cheap eligibility first so that only
       the actual dispatch (or a staggered HQ) evaluates squad choices. */
    for(int off=0;off<count;off++){
        int i=bp_queue_slot(cursor,off,count);
        char *pl=H->bots[i];
        int alive=pl && player_soldier(pl);
        bp_presence(&retry[i],(uintptr_t)pl,H->frame,alive);
        if(!pl || alive)continue;
        if(bot_wait_revive(pl) || (pl==g_removingPl && H->frame-g_removingAt<15*60))continue;
        float timer=0;
        if(!safe_read(pl+OFF_PLAYER_SPAWN_TIMER,&timer,4) ||
           !bp_eligible(&retry[i],(uintptr_t)pl,H->frame,timer))continue;
        unsigned age=bp_queue_priority(&retry[i],&window,H->frame,count);
        int j=n++;
        while(j>0 && priority[j-1]<age){
            priority[j]=priority[j-1];queue[j]=queue[j-1];j--;
        }
        priority[j]=age;queue[j]=i;
    }
    for(int k=0;k<n;k++){
        int i=queue[k];
        char *pl=H->bots[i];
        int team=player_team(pl),sq=player_squad(pl);
        if(team<1 || team>2)continue;
        int m=squad_spawn_mate(i);
        unsigned *hq=sq>0 && sq<=32?&wave[team][sq]:NULL;
        if(hq && bp_stagger(&retry[i],H->frame,*hq,m))continue;
        cursor=i+1;
#ifdef BF_COMPOSITION_H
        float target[3]={0};
        int requested=m;
        float intent=bpd_intent(i,m,team,sq,target);
        bpd_pending_depth[i]=intent;
        bf_choose_role(i,team,sq);
#endif
        char a[24];
        if(m>=0){
            snprintf(a,sizeof a,"%d @%d",i,m);
            cmd_spawnfull(a);
            if(player_soldier(pl))g_mateSpawnAt[m]=H->frame;
        }
#ifdef BF_COMPOSITION_H
        bpd_pending_depth[i]=0;
#endif
        if(!player_soldier(pl)){
            m=-1;
            snprintf(a,sizeof a,"%d hq",i);
            cmd_spawnfull(a);
        }
        int ok=player_soldier(pl)!=NULL;
#ifdef BF_COMPOSITION_H
        if(ok){
            bf_check_role(i,team);
            bpd_landed(i,team,sq,requested,m,intent,target);
            bp_take_lift(i,m);
        }
#endif
        if(ok && m<0 && hq)*hq=H->frame;
        if(ok)bp_window_success(&window,&retry[i],H->frame);
        bp_result(&retry[i],H->frame,ok);
        bot_log("policy: deploy bot=%d team=%d mate=%d ok=%d retry=%d squad=%d frame=%u",i,
                player_team(pl),m,ok,retry[i].failures,sq,H->frame);
        return;
    }
}
