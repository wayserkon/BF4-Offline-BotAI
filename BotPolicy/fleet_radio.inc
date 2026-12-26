/* A visible line and a team-scoped task share the same driver event.
   A player typing these words cannot mark a vehicle for disposal. */
static void bp_fleet_message(int i,char *v,int state){
    char *p=H->bots[i];int t=player_team(p),sq=player_squad(p);
    if(t<1 || t>2 || !br_driver(p) || player_vehicle(p)!=v)return;
    char text[96],where[20]="";float pos[3];int flag=-1;
    if(vehicle_pos(v,pos))flag=bp_sector(pos,190);
    if(flag>=0 && flag<26)snprintf(where,sizeof where,"%c 点附近，",'A'+flag);
    const char *line=state==2?"准备弃车，工程兵确认清场后协助清理。":
        state==1?"载具卡死，仍在交战，留车防守。":"载具被卡，正在尝试脱困。";
    snprintf(text,sizeof text,"%s%s",where,line);
    br_message(t,sq,BR_SIDE,i,text,1);
    bot_log("fleet: report b=%d side=%d state=%d flag=%d",i,t,state,flag);
}
static int bp_can_help(int i,BPHulk *h){
    char *pl=H->bots[i];BPTeam *s=bp_team+i;
    return s->mobile && s->body && s->body==player_soldier(pl) && s->team==h->team &&
        (BOT_CLASS(i)&3)==1 && !player_vehicle(pl) && !g_boardUntil[i] && !g_reviving[i] &&
        !g_giveOn[i] && !g_repVeh[i] && !g_gliding[i] && !g_inCover[i] &&
        !DRIVE(i)->manual && !DRIVE(i)->enemy && bp_since_hit(i)>600 &&
        !g_rocketVeh[i] && !g_hold[i] && !g_placeAt[i] && bf_launcher(pl)>=3 &&
        !(br_moves[i].until>H->frame && br_moves[i].rank>=8);
}
static void bp_help_tick(void){
    unsigned f=H->frame;
    static unsigned next;
    if(f<next && next-f<=60)return;
    next=f+60;
    for(int k=0;k<16;k++){
        BPHulk *h=bp_hulks+k;
        if(!h->v || f-h->at<240 || f-h->at>=7200 || h->attempts>=3)continue;
        if(h->attempts && h->observed!=h->shot && (!vehicle_valid(h->v) || f-h->shot>=180)){
            h->observed=h->shot;
            bot_log("fleet: recovery check driver=%d valid=%d before=%.3f after=%.3f",
                h->driver,vehicle_valid(h->v),h->hp,vehicle_valid(h->v)?vehicle_health_frac(h->v):-1.f);
        }
        if(!vehicle_valid(h->v) || vehicle_occupied(h->v) || vehicle_used_at(h->v)>h->at+180){
            h->v=NULL;continue;
        }
        if(!bp_clear_hulk(h) || (h->attempts && f-h->shot>450 &&
           vehicle_health_frac(h->v)>=h->hp-.005f)){
            h->helper[0]=h->helper[1]=NULL;
            continue;
        }
        /* One responder at a time. A second can take over if the first
           runs out of rockets, gets diverted, or cannot find a clear shot. */
        for(int slot=0;slot<2;slot++){
            if(h->helper[slot] && f<h->expires[slot])break;
            if(h->expires[slot])continue;
            float cost=110;int best=-1;
            for(int i=0;i<H->botCount;i++){
                BPTeam *s=bp_team+i;
                if(s->team!=h->team || !s->mobile || (BOT_CLASS(i)&3)!=1 ||
                   H->bots[i]==h->helper[0] || !bp_can_help(i,h))continue;
                float d=bp_metres(h->p,s->position);
                if(d>=cost || fabsf(s->position[1]-h->p[1])>10)continue;
                cost=d;best=i;
            }
            if(best<0)break;
            h->helper[slot]=H->bots[best];h->expires[slot]=f+1500;
            bot_log("fleet: assist b=%d driver=%d side=%d",best,h->driver,h->team);
            break;
        }
    }
}
static int bp_help_route(int i,const float *pos){
    if((BOT_CLASS(i)&3)!=1 || !g_nav || g_navBuilding)return 0;
    unsigned f=H->frame;
    for(int k=0;k<16;k++){
        BPHulk *h=bp_hulks+k;char *pl=H->bots[i];
        if(!h->v || f-h->at>=7200 || h->attempts>=3 ||
           !((h->helper[0]==pl && f<h->expires[0]) ||
             (h->helper[1]==pl && f<h->expires[1])) || !bp_can_help(i,h))continue;
        float dx=pos[0]-h->p[0],dz=pos[2]-h->p[2],d=hypotf(dx,dz),q[3];
        if(d<52 || d>115 || !nav_snap(g_nav,h->p[0]+dx*43/d,pos[1],h->p[2]+dz*43/d,q) ||
           !sane_pos(q) || fabsf(pos[1]-q[1])>4 || bp_metres(h->p,q)<34)continue;
        BotDrive *a=DRIVE(i);a->mode=3;a->on=1;a->tx=q[0];a->tz=q[2];g_driveTy[i]=q[1];
        return 1;
    }
    return 0;
}
