#include "composition.h"
static BFNeeds bf_demand_by_team[3];
static BFShortage bf_shortage[3][33];
static int is_pilot_bot(int);
static void bf_signal(int team,int role,int urgent){
    if(team==1 || team==2)bf_demand(bf_demand_by_team+team,role,H->frame,urgent);
}
static unsigned bf_picked[MAX_BOTS],bf_changed[MAX_BOTS],bf_last_change[3];
static char *bf_owner_role[MAX_BOTS];
static int bf_confirmed[MAX_BOTS];
static float bf_relay_intent(int i,int team,int sq){
    if(team<1 || team>2 || sq<1 || sq>32)return 0;
    float mate=bp_relay_offer(i),squad=bp_infiltration(team,sq);
    return fmaxf((mate>0 && mate<=1)?mate:0,(squad>0 && squad<=1)?squad:0);
}
static int bf_want_beacon(int i,int team,int sq){
    /* Retain the ordinary 4-in-5 rotation. For a rear deployment the
       previously omitted kits can also seek a radio, using the same
       bounded equipment reroll and the same fallback. */
    if(((unsigned)i+H->frame/1800)%5)return 1;
    float intent=bf_relay_intent(i,team,sq);
    return intent>0 && bf_mix(i*3271u+bp_spawned[i]+H->frame/1800)%1000<intent*1000.f;
}
static void bf_choose_role(int i,int team,int sq){
    char *pl=H->bots[i];unsigned f=H->frame;
    if(!bp_spawned[i] || roster_role(team)>=0 || BOT_CLASS(i)>3 || is_pilot_bot(i) ||
       bf_owner_role[i]!=pl || bf_picked[i]==bp_spawned[i])return;
    bf_picked[i]=bp_spawned[i];
    BFShortage *gap=sq>0 && sq<=32?&bf_shortage[team][sq]:NULL;
    int booked=gap && gap->volunteer==pl && gap->reserved>f;
    if(!booked && (f-bf_last_change[team]<240 || (bf_changed[i] && f-bf_changed[i]<1800)))return;
    int count[4]={0},ready[4]={0},squad[4]={0};
    for(int j=0;j<H->botCount;j++){
        char *other=H->bots[j];
        if(!other || player_team(other)!=team || BOT_CLASS(j)>3 || is_pilot_bot(j))continue;
        int c=BOT_CLASS(j);
        count[c]++;
        if(sq>0 && player_squad(other)==sq)squad[c]++;
        if(bf_owner_role[j]==other && bf_confirmed[j] && player_soldier(other) &&
           !player_vehicle(other))ready[c]++;
    }
    int old=BOT_CLASS(i);
    BFNeeds *need=bf_demand_by_team+team;
    int role=bf_role(old,count,ready,squad,need,f);
    float intent=bf_relay_intent(i,team,sq);
    if(!booked && (!gap || (!gap->since && !gap->reserved)))
        role=bf_relay_role(old,role,count,ready,squad,need,f,intent,
                           bf_mix(1277u*i+bp_spawned[i]+sq*1999u));
    if(gap && (booked || (gap->since && f-gap->since>=540 && f-gap->at<=720))){
        if(bf_spare(old,count,squad) && (!gap->reserved || booked))role=2;
        if((old==2 && squad[2]<=1) || (old==1 && squad[1]<=1))role=old;
        if(booked || role==2)*gap=(BFShortage){0};
    }
    if(old==role)return;
    bf_changed[i]=bf_last_change[team]=f;
    BOT_CLASS(i)=(unsigned char)role;
    g_kitOkFor[i]=NULL;bf_confirmed[i]=0;
    bot_log("staff: change b=%d side=%d old=%d new=%d med=%d armor=%d ammo=%d defib=%d relay=%.2f",i,team,old,role,
        bf_count_need(need,0,f),bf_count_need(need,1,f),bf_count_need(need,2,f),ready[0],intent);
}
static void bf_check_role(int i,int team){
    char *pl=H->bots[i];
    if(bf_owner_role[i]!=pl){bf_changed[i]=bf_picked[i]=0;bf_owner_role[i]=pl;}
    int k=BOT_CLASS(i);
    if(k>3)return;
    int radio=k==3 && kit_gadget_action(pl,"beacon");
    bf_confirmed[i]=k==0?class_gear_ok(pl,0):k==1?gear_entry(pl,kClassGear[1][1])!=0:
                    k==2?gear_entry(pl,kClassGear[2][0])!=0:radio || class_gear_ok(pl,3);
    bot_log("staff: kit b=%d side=%d role=%d pilot=%d verified=%d beacon=%d",i,team,k,is_pilot_bot(i),bf_confirmed[i],radio);
}
