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
/* Follow up only verified uses. Empty, never-equipped slots do not
   generate a demand. Spent placeables justify a nearby box, not calling
   the whole squad away from a fight. */
typedef struct {char *life;unsigned mask,at[6];} BFSpent;
static BFSpent bf_used_gear[MAX_BOTS];
static void bf_spent_gear(int i,char *so,int slot){
    if(!so || (slot!=1 && slot!=2 && slot!=5))return;
    if(bf_used_gear[i].life!=so)bf_used_gear[i].mask=0;
    bf_used_gear[i].life=so;bf_used_gear[i].at[slot]=H->frame;
    bf_used_gear[i].mask|=1u<<slot;
}
static int bf_missing_gear(int i,char *so){
    if(!so || so!=bf_used_gear[i].life)return 0;
    for(int k=1;k<=5;k++)if(bf_used_gear[i].mask&(1u<<k)){
        if(H->frame-bf_used_gear[i].at[k]>2400){
            bf_used_gear[i].mask&=~(1u<<k);continue;
        }
        int remaining=bf_rounds(so,k);
        if(remaining>=0 && remaining<=(k==1?2:0))return k;
    }
    return 0;
}
