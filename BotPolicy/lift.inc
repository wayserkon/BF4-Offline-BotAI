/* Only newly deployed bots use this path. The engine still owns the
   respawn, kit, passenger seat and exit. No relocation or extra spawn. */
typedef struct {char *body,*vehicle;unsigned at;int driver,goal,air;} BPLift;
static BPLift bp_lift[MAX_BOTS];
static unsigned bp_loaded[MAX_BOTS],bp_unloaded[MAX_BOTS];

static int bp_landing(const float *pos,float distance,float speed){
    if(!(distance<56 && speed<27) || !g_nav || g_navBuilding)return 0;
    float a[]={pos[0],pos[1]-4,pos[2]},b[]={a[0],pos[1]-145,a[2]},ground[3],normal[3],q[3];
    if(ray_hit(a,b,ground,normal)<=0 || !sane_pos(ground) || !(normal[1]>.68f) ||
       pos[1]-ground[1]<24 || pos[1]-ground[1]>136 ||
       !nav_snap(g_nav,ground[0],ground[1],ground[2],q) || !sane_pos(q) ||
       fabsf(q[1]-ground[1])>1.5f || bp_metres(q,ground)>3)return 0;
    int node=nav_nearest_node(g_nav,q[0],q[1],q[2]);
    return node>=0 && g_nav->edges[node] && !(g_nav->flags[node]&NAV_WATER);
}
static void bp_take_lift(int i,int mate){
    char *pl=H->bots[i],*so=player_soldier(pl);BotDrive *d=DRIVE(i);
    int side=player_team(pl),sq=player_squad(pl);
    float me[3];
    if(!so || side<1 || side>2 || d->manual || d->enemy || g_sRider[i] ||
       is_pilot_bot(i) || player_vehicle(pl) || g_boardUntil[i] || g_exitUntil[i] ||
       !safe_read(so+OFF_SOLDIER_POS,me,12) || !sane_pos(me))return;
    int best=-1,goal=-1,air=0;char *ride=NULL;
    float score=mate>=0?95:32,from=bp_foothold(side,me);
    for(int j=0;j<H->botCount;j++){
        char *driver=H->bots[j],*v;
        if(i==j || player_team(driver)!=side || !player_soldier(driver) ||
           !(v=player_vehicle(driver)) || rd32(driver+0x14e0)!=0 || g_exitUntil[j] || bp_stalled[j]==v ||
           (!is_pilot_bot(j) && !g_sRider[j] && !bp_crew_driver(j)) ||
           (bp_loaded[j] && H->frame-bp_loaded[j]<120) ||
           !vehicle_valid(v) || !vehicle_board_safe(v) || vehicle_bad(v))continue;
        int kind=vehicle_kind(v),heli=kind==VK_TRANSPORT_HELI;
        int same=sq>0 && player_squad(driver)==sq;
        int core=bp_key_vehicle(v);
        if(kind==VK_JET || (!core && kind!=VK_LIGHT && kind!=VK_BOAT))continue;
        int defend=0,k=squad_objective(side,player_squad(driver),&defend);
        float vp[3],fp[3],hp=vehicle_health_frac(v);
        if(k<0 || defend || flag_ours(k,side) || !flag_pos(k,fp) ||
           !vehicle_pos(v,vp) || !sane_pos(vp) || !(hp>=.45f))continue;
        float dist=hypotf(vp[0]-fp[0],vp[2]-fp[2]),walk=hypotf(me[0]-fp[0],me[2]-fp[2]);
        float to=bp_foothold(side,vp);
        if(from>0 && to<from*.5f)continue;
        float value=walk-dist+(heli?18:0)+(same?24:0)+bpd_transit(from,to,walk-dist,same);
        if(to>from && walk-dist>=12){
            unsigned draw=bf_mix(i*3511u+j*131u+bp_spawned[i]);
            if(draw%1000<1000*to)value+=32*(to-from);
        }
        if(!(dist>12 && value>score && walk>65) || !vehicle_free_seats(v,pl))continue;
        best=j;score=value;goal=k;air=heli;ride=v;
    }
    if(best<0 || player_vehicle(H->bots[best])!=ride || !bot_board(i,ride))return;
    bp_loaded[best]=H->frame;
    bp_lift[i]=(BPLift){so,ride,H->frame,best,goal,air};
    bot_log("lift: boarded b=%d driver=%d flag=%d air=%d gain=%.0f",i,best,goal,air,score);
}
static void bp_lift_tick(void){
    unsigned f=H->frame;
    for(int i=0;i<H->botCount;i++){
        BPLift *r=bp_lift+i;
        if(!r->vehicle)continue;
        int j=r->driver;char *pl=H->bots[i],*v=player_vehicle(pl);
        if(!v || v!=r->vehicle || r->body!=player_soldier(pl) || DRIVE(i)->manual ||
           rd32(pl+0x14e0)==0 || !vehicle_valid(v)){r->vehicle=NULL;continue;}
        if(g_exitUntil[i] || bp_essential(i,v) || f-r->at<60 || (bp_unloaded[j] && f-bp_unloaded[j]<30))continue;
        int side=player_team(pl),defend=0;float vp[3],fp[3];
        if(!vehicle_pos(v,vp) || !sane_pos(vp))continue;
        if(j<H->botCount && player_vehicle(H->bots[j])==v && player_team(H->bots[j])==side){
            int k=squad_objective(side,player_squad(H->bots[j]),&defend);
            if(k>=0 && !defend && !flag_ours(k,side))r->goal=k;
        }
        float distance=r->goal>=0 && r->goal<g_flagN && flag_pos(r->goal,fp)?
            hypotf(vp[0]-fp[0],vp[2]-fp[2]):1e6f;
        float speed=vehicle_speed(v);
        int overdue=f-r->at>1800;
        if(r->air){
            if(!bp_landing(vp,overdue?0:distance,speed))continue;
        }else if(vehicle_kind(v)==VK_BOAT || !(speed<9 && (distance<38 || overdue)))continue;
        bot_exit_vehicle(i);bp_unloaded[j]=f;
        bot_log("lift: exit b=%d air=%d dist=%.0f age=%u",i,r->air,distance,f-r->at);
    }
}
