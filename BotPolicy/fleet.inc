static int bp_fleet_enabled[3],bp_fleet_home[3];
static unsigned bp_wait_crew[MAX_BOTS];
static int g_brain;
/* Some maps deploy a bot already seated. Adopt the engine's choice
   before the ordinary stranded-passenger timeout can eject the driver. */
static void bp_adopt(int i,char *v){
    if(!v || !g_brain || g_vehHold || g_exitUntil[i] || g_sRider[i] || i==g_pilotTest ||
       bp_driver_vehicle[i]==v || H->frame<bp_manual_exit[i] || g_boardUntil[i] ||
       !player_soldier(H->bots[i]) || rd32(H->bots[i]+0x14e0)!=0 ||
       !vehicle_valid(v) || !bp_key_vehicle(v))return;
    bp_keep_driver(i,v);
    char name[48];
    bot_log("fleet: inherited b=%d vehicle=%s",i,vehicle_name(v,name,sizeof name));
}
static int bp_has_driver(char *v,int side){
    for(int j=0;j<H->botCount;j++){
        char *pl=H->bots[j];
        if(pl && player_vehicle(pl)==v && !rd32(pl+0x14e0) && player_team(pl)==side &&
           !g_exitUntil[j])return 1;
    }
    return 0;
}
static int bp_seat_role(char *v){
    int kind=vehicle_kind(v);
    return kind!=VK_JET && kind!=VK_AA && kind!=VK_TRANSPORT_HELI && bp_key_vehicle(v);
}
static int bp_next_seat(char *v,char *p){
    return ((PickSeat_t)EXE(RVA_PICK_SEAT))(v,p,-1);
}
static void bp_assign_crew(char *v,int side,const float *vp,int gun,const int *human){
    unsigned f=H->frame;
    int best=-1;float top=-1000;
    for(int i=0;i<H->botCount;i++){
        char *p=H->bots[i],*so;float pos[3];BotDrive *d=DRIVE(i);
        if(!p || i==g_pilotTest || player_team(p)!=side || !(so=player_soldier(p)) ||
           player_vehicle(p) || d->manual || d->enemy || d->nact || g_exitUntil[i] ||
           g_boardUntil[i] || g_sRider[i] || g_reviving[i] || g_giveOn[i] ||
           g_gliding[i] || g_rocketVeh[i] || g_placeAt[i] || g_inCover[i] ||
           f<bp_crew_next[i] || f<bp_wait_crew[i] || f<bp_manual_exit[i] ||
           bp_since_hit(i)<250 || !safe_read(so+OFF_SOLDIER_POS,pos,12) || !sane_pos(pos))continue;
        int sq=player_squad(p),pilot=is_pilot_bot(i),fresh=bp_spawned[i] && f-bp_spawned[i]<240;
        if(sq<0 || sq>32 || human[sq])continue;
        float dist=bp_metres(pos,vp);
        if(!pilot && !fresh && (dist>16 || fabsf(pos[1]-vp[1])>4 || !bf_handoff(pos,vp)))continue;
        if(!fresh && gun && (dist>16 || fabsf(pos[1]-vp[1])>4 || !bf_handoff(pos,vp)))continue;
        int crew=0;
        if(sq && sq!=bp_fleet_home[side]){
            for(int j=0;j<H->botCount && !crew;j++)
                crew=bp_driver_vehicle[j] && player_team(H->bots[j])==side && player_squad(H->bots[j])==sq;
        }
        float score=bp_fit_driver((BOT_CLASS(i)&3)==1,pilot,sq && sq==bp_fleet_home[side],crew,0,fresh,dist);
        if(score>top){top=score;best=i;}
    }
    if(best<0)return;
    char *pl=H->bots[best],name[48];
    if(bp_next_seat(v,pl)!=gun)return;
    bp_wait_crew[best]=f+150;
    if(!bot_board(best,v))return;
    int seat=rd32(pl+0x14e0);
    if(!seat){
        bp_keep_driver(best,v);g_pilotClaim[best]=v;g_pilotClaimAt[best]=f;
        g_vstuckN[best]=g_vreverseUntil[best]=0;
    }
    bot_log("fleet: boarded side=%d bot=%d squad=%d engineer=%d seat=%d vehicle=%s",
        side,best,player_squad(pl),(BOT_CLASS(best)&3)==1,seat,vehicle_name(v,name,sizeof name));
}
static void bp_dispatch(void){
    static unsigned next;
    if(!g_brain || g_vehHold || !g_vregN || (next>H->frame && next-H->frame<=45))return;
    next=H->frame+45;
    char *players[128];int n=all_players(players,128),human[3][33]={0};
    if(n<=0 || n>128)return;
    for(int j=0;j<n;j++){
        int side=player_team(players[j]),sq=player_squad(players[j]);
        if(side>=1 && side<=2 && sq>=1 && sq<=32 && bot_index(players[j])<0)human[side][sq]=1;
    }
    /* Seats are checked against the current roster. The engine's occupied
       cache may still refer to the beginning of this frame. */
    int assigned[3]={0};
    for(int gun=0;gun<=1;gun++)for(int k=0;k<g_vregN;k++){
        char *v=g_vreg[k];float vp[3];
        if(!v || !vehicle_valid(v) || !bp_key_vehicle(v))continue;
        int side=vehicle_team(v);
        if(side!=1 && side!=2)continue;
        bp_fleet_enabled[side]=1;
        if(assigned[side]>=2 || vehicle_bad(v) || !vehicle_board_safe(v) ||
           !vehicle_pos(v,vp) || !sane_pos(vp) || !(vehicle_health_frac(v)>=.32f))continue;
        if(!gun && (vehicle_occupied(v) || (vehicle_kind(v)!=VK_JET && vehicle_speed(v)>2.5f)))continue;
        if(gun && !bp_seat_role(v))continue;
        int driver=0,busy=0;
        for(int j=0;j<n;j++)if(player_vehicle(players[j])==v){
            int seat=rd32(players[j]+0x14e0);
            if(!gun || player_team(players[j])!=side || seat==1){busy=1;break;}
            if(!seat){
                int b=bot_index(players[j]);
                if(b>=0 && bp_stalled[b]==v){busy=1;break;}
                driver=1;
            }
        }
        if(busy || (gun && !driver))continue;
        if(!gun && !vehicle_is_heli(v) && vehicle_kind(v)!=VK_JET && vehicle_boxed_in(v))continue;
        bp_assign_crew(v,side,vp,gun,human[side]);
        if(!gun && bp_has_driver(v,side))assigned[side]++;
    }
}
static void bp_air_patrol(int i,char *veh,const float *goal){
    float m[16];
    g_hcOn[i]=1;g_turOn[i]=0;g_hcFire[i]=0;
    g_hcUp[i]=1;g_hcDown[i]=g_hcYaw[i]=g_hcRoll[i]=g_hcPitch[i]=0;
    if(!vehicle_transform(veh,m) || !sane_pos(m+12))return;
    float *p=m+12,h=atan2f(m[8],m[10]),turn=0;
    if(goal){
        float dx=goal[0]-p[0],dz=goal[2]-p[2];
        turn=atan2f(dx,dz)-h+(hypotf(dx,dz)<220?.9f:0);
        turn=atan2f(sinf(turn),cosf(turn));
    }
    float ground=fmaxf(heli_ground_below(p,0,0),heli_ground_below(p,m[8]*160,m[10]*160));
    float speed=vehicle_speed(veh),height=p[1]-ground;
    BPJet a=bp_jet_axes(turn,asinf(bp_axis(m[9])),asinf(bp_axis(m[1])),height,speed);
    g_hcUp[i]=a.thrust;g_hcYaw[i]=a.yaw;g_hcRoll[i]=a.roll;g_hcPitch[i]=a.pitch;
    if((H->frame+i)%600==0)bot_log("fleet: jet b=%d height=%.1f speed=%.1f",i,height,speed);
}
static int bp_ship(int i,char *v,const float *pos,const float *fp,int flag){
    if(!bp_key_vehicle(v))return 0;
    float w[3];
    if(!boat_landing(pos,fp[0],fp[2],w))return 0;
    drive_vehicle(i,v,w[0],w[2],32.f,flag);
    return 1;
}
