#pragma once
/* A gadget action maps to a weapon entry. Never infer depletion from
   the selected weapon or a failed inventory read. */
static int bf_rounds(char *so,int entry){
    int mag,left;
    return bf_stock(so,entry,&mag,&left)?mag+left:-1;
}
static int bf_gadget_count(char *pl,int action){
    if(action!=13 && action!=14)return -1;
    return bf_rounds(player_soldier(pl),action==13?2:5);
}
static int bf_launcher(char *pl){
    return bf_gadget_count(pl,gear_entry(pl,kClassGear[1][1]));
}
static int bf_carrier(char *pl,int role){
    int a=gear_entry(pl,kClassGear[role][0]);
    return a && bf_gadget_count(pl,a)!=0?a:0;
}
/* Prefer the last rocket while an enemy vehicle is actually in play.
   An empty grenade slot alone is only a reason to use a nearby box. */
static unsigned bf_vehicle_seen[MAX_BOTS];
static int bf_low_rocket(int i){
    char *pl=H->bots[i];
    if(!pl || (BOT_CLASS(i)&3)!=1)return 0;
    int rounds=bf_launcher(pl);
    return rounds==0 || (rounds==1 && bf_vehicle_seen[i] && H->frame-bf_vehicle_seen[i]<720);
}
