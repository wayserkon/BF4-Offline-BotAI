#include "fleet.h"
static char *bp_driver_vehicle[MAX_BOTS],*bp_driver_body[MAX_BOTS];
static char *bp_stalled[MAX_BOTS];
static unsigned bp_recent_combat[MAX_BOTS],bp_last_report[MAX_BOTS];
static unsigned bp_crew_next[MAX_BOTS];
static int bp_key_vehicle(char *v){
    int k=vehicle_kind(v);
    if(k==VK_TANK || k==VK_IFV || k==VK_AA || k==VK_ATTACK_HELI ||
       k==VK_TRANSPORT_HELI || k==VK_JET)return 1;
    char name[48];vehicle_name(v,name,sizeof name);
    return bp_artillery(name) || (k==VK_BOAT && bp_armed_boat(name));
}
static int bp_essential(int i,char *v){
    char *pl=H->bots[i];
    if(!v || !vehicle_valid(v) || !bp_key_vehicle(v))return 0;
    int seat=rd32(pl+0x14e0);
    if(seat<=0 || g_exitUntil[i])return 0;
    int k=vehicle_kind(v),intended=k!=VK_TRANSPORT_HELI && k!=VK_AA && k!=VK_JET;
    if(!bp_hold_seat(g_gnGun[i]!=0,intended,seat,g_exitUntil[i],1))return 0;
    for(int j=0;j<H->botCount;j++)
        if(j!=i && player_vehicle(H->bots[j])==v && rd32(H->bots[j]+0x14e0)==0 &&
           !g_exitUntil[j] && player_team(H->bots[j])==player_team(pl))return 1;
    return 0;
}
static int bp_crew_driver(int i){
    char *v=bp_driver_vehicle[i],*pl=H->bots[i];
    if(!v)return 0;
    if(v!=player_vehicle(pl) || !bp_driver_body[i] || bp_driver_body[i]!=player_soldier(pl) ||
       rd32(pl+0x14e0)!=0){
        bp_driver_vehicle[i]=bp_driver_body[i]=NULL;
        if(!player_vehicle(pl) && !g_sRider[i])DRIVE(i)->manual=0;
        return 0;
    }
    return 1;
}
static void bp_keep_driver(int i,char *v){
    bp_driver_vehicle[i]=v;bp_driver_body[i]=player_soldier(H->bots[i]);
    bp_stalled[i]=NULL;bp_recent_combat[i]=0;
    g_vpathN[i]=0;g_progAt[i]=0;g_owHave[i]=0;
}
/* Explicit Get Out orders still use the original command. */
static void bp_auto_exit(int i,char *v){
    if(!v || !vehicle_valid(v) || player_vehicle(H->bots[i])!=v)return;
    if(bp_essential(i,v))return;
    if(rd32(H->bots[i]+0x14e0)==0 && bp_key_vehicle(v)){
        if(!is_pilot_bot(i) && !bp_crew_driver(i))bp_keep_driver(i,v);
        return;
    }
    bp_crew_next[i]=H->frame+240;
    bot_exit_vehicle(i);
}
static void bp_driver_risk(int i,char *v,float hp){
    static char *episode[MAX_BOTS];
    if(hp>.30f || episode[i]!=v)episode[i]=NULL;
    if(!(hp>0 && hp<=.16f) || episode[i] || !bp_key_vehicle(v))return;
    episode[i]=v;
    if(bp_stalled[i]==v || (bp_recent_combat[i] && H->frame-bp_recent_combat[i]<900) ||
       bp_since_hit(i)<900 || g_turFire[i] || g_turOn[i] || g_hcFire[i])return;
    char *people[128];int n=all_players(people,128);float pos[3];
    if(n<1 || n>128 || !vehicle_pos(v,pos))return;
    for(int j=0;j<n;j++){
        char *p=people[j],*body=player_soldier(p),*ride=player_vehicle(p);float q[3];
        if(ride==v && bot_index(p)>=0 && g_turFire[bot_index(p)])return;
        if((!body && !ride) || player_team(p)==player_team(H->bots[i]))continue;
        if(ride?!vehicle_pos(ride,q):!safe_read(body+OFF_SOLDIER_POS,q,12))return;
        if(!(bp_metres(pos,q)>140))return;
    }
    if(!bp_bail(hp,vehicle_speed(v)<2 || g_turFire[i],bf_mix(i*391u+H->frame)))return;
    if(vehicle_is_heli(v)){
        float p[3];if(!vehicle_pos(v,p) || !bp_landing(p,0,vehicle_speed(v)))return;
    }
    bot_exit_vehicle(i);g_pilotRideAt[i]=H->frame;
    bot_log("crew: critical exit b=%d",i);
}
/* Only the last occupant's side is retained, never an enemy position.
   A fresh occupancy check also catches another bot that boarded this tick. */
typedef struct {char *v;int side;unsigned seen;} BPFormer;
static BPFormer bp_former[128];
static void bp_vehicle_history(void){
    char *players[128];int count=all_players(players,128);
    if(count<1 || count>128)return;
    for(int i=0;i<count;i++){
        char *v=player_vehicle(players[i]);
        if(!v || rd32(players[i]+0x14e0)!=0)continue;
        int h=0;
        for(int j=0;j<128;j++){
            if(bp_former[j].v==v || !bp_former[j].v){h=j;break;}
            if(bp_former[j].seen<bp_former[h].seen)h=j;
        }
        bp_former[h]=(BPFormer){v,player_team(players[i]),H->frame};
    }
}
static void bp_salvage(int i,char *pl,char *so){
    float p[3];int side=player_team(pl);
    if(!safe_read(so+OFF_SOLDIER_POS,p,12) || !sane_pos(p))return;
    for(int k=0;k<g_vregN;k++){
        char *v=g_vreg[k];float q[3];
        if(!vehicle_valid(v) || !vehicle_pos(v,q) || bp_metres(p,q)>6 ||
           vehicle_occupied(v) || !vehicle_board_safe(v) || vehicle_bad(v))continue;
        int kind=vehicle_kind(v);
        if(kind!=VK_TANK && kind!=VK_IFV && kind!=VK_LIGHT && kind!=VK_AA &&
           kind!=VK_BOAT && kind!=VK_TRANSPORT_HELI && kind!=VK_ATTACK_HELI)continue;
        int j=0;while(j<128 && bp_former[j].v!=v)j++;
        if(j>=128 || !bp_can_claim(side,bp_former[j].side,H->frame-bp_former[j].seen,
             vehicle_occupied(v),vehicle_health_frac(v),bp_metres(p,q),p[1]-q[1],
             vehicle_speed(v),bf_handoff(p,q)))continue;
        char *players[128];int n=all_players(players,128),busy=n<1 || n>128;
        for(int h=0;h<n && !busy;h++)busy=player_vehicle(players[h])==v;
        if(busy)continue;
        bp_crew_next[i]=H->frame+240;
        if(bot_board(i,v) && rd32(pl+0x14e0)==0){
            bp_keep_driver(i,v);bp_former[j].side=side;
            bot_log("crew: captured b=%d kind=%d",i,kind);
        }
        return;
    }
}
static void bp_passenger(int i,char *pl,char *v){
    if(bp_essential(i,v))return;
    if(!vehicle_valid(v) || rd32(pl+0x14e0)==0 || g_exitUntil[i] || g_vehHold ||
       vehicle_speed(v)>=6 || (g_gnGun[i] && g_gnTarget[i]))return;
    int kind=vehicle_kind(v);
    if(kind!=VK_LIGHT && kind!=VK_IFV && kind!=VK_TANK && kind!=VK_AA)return;
    int driver=-1;
    for(int j=0;j<H->botCount;j++)
        if(player_vehicle(H->bots[j])==v && rd32(H->bots[j]+0x14e0)==0){driver=j;break;}
    if(driver<0)return; /* never override a human driver's orders */
    float p[3],goal[3];int defend=0;
    int k=squad_objective(player_team(pl),player_squad(H->bots[driver]),&defend);
    if(k<0 || !flag_pos(k,goal) || !vehicle_pos(v,p))return;
    float dx=goal[0]-p[0],dz=goal[2]-p[2],d=hypotf(dx,dz);
    if(!(d>1 && d<65))return;
    dx/=d;dz/=d;
    int walls=0;
    for(int h=-1;h<=1;h++){
        float a[]={p[0]+dx*3,p[1]+1.45f,p[2]+dz*3};
        float b[]={p[0]+dx*15+dz*h*9,a[1],p[2]+dz*15-dx*h*9};
        walls+=ray_hit(a,b,NULL,NULL)>0;
    }
    if(!bp_dismount(vehicle_speed(v),d,walls,g_turFire[i],!defend))return;
    g_sRider[i]=0;DRIVE(i)->manual=0;bot_exit_vehicle(i);
    bp_crew_next[i]=H->frame+240;
    bot_log("crew: urban exit b=%d flag=%d walls=%d",i,k,walls);
}
static void bp_crew_tick(void){
    unsigned f=H->frame;
    if(!(f%30))bp_vehicle_history();
    for(int i=0;i<H->botCount;i++){
        if((f+i)%45 || f<bp_crew_next[i] || f<bp_manual_exit[i])continue;
        char *pl=H->bots[i],*so=player_soldier(pl),*v=player_vehicle(pl);BotDrive *d=DRIVE(i);
        if(!so)continue;
        if(v){if(!d->manual || g_sRider[i])bp_passenger(i,pl,v);continue;}
        if(d->manual || d->enemy || d->nact || g_inCover[i] || g_gliding[i] ||
           g_giveOn[i] || g_placeAt[i] || g_boardUntil[i] || g_rocketVeh[i] ||
           g_reviving[i] || g_inject[i].n || g_sRider[i] || (g_hitAt[i] && f-g_hitAt[i]<100))continue;
        bp_salvage(i,pl,so);
    }
}
