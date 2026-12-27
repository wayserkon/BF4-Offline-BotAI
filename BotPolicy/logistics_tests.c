/* Exercise the actual squad staffing path with a mock redeployment. */
#define main other_main
#include "team_tests.c"
#undef main
#include "strength.h"
#include "field.h"
#undef player_team
#undef player_squad
#undef BOT_CLASS
#undef bp_since_hit
#undef rd64
static int roles[8]={1,0,0,3,1,2,1,3},charges=3,recalled;
static char *g_kitOkFor[8],*g_pickPack[8],*g_pack[1];
static unsigned bp_spawned[8],bf_recent[8][3],bf_vehicle_seen[8];
static int g_packTeam[1],g_packKind[1],g_packN;
static BPForce bp_units[3][33];
#define BOT_CLASS(i) roles[i]
#define player_team(p) 1
#define player_squad(p) (bot_index(p)<4?1:2)
#define bp_since_hit(i) 1000u
#define gear_entry(...) 13
#define class_gear_ok(...) 1
#define roster_role(t) (-1)
static int is_pilot_bot(int i){return 0;}
static float relay,siege;
static float bp_relay_offer(int i){return relay;}
static float bp_infiltration(int team,int sq){return siege;}
#include "roster.inc"
#define PACK_AMMO 1
#define pack_valid(p) 0
#define bf_claimed(...) 0
#define bf_handoff(...) 1
#define bf_carrier(...) charges
#define bf_launcher(...) 0
typedef void (*SoldierKill_t)(char *,int);
static void mock_redeploy(char *p,int v){recalled=bot_index(p)+1;}
#define rd64(...) ((uintptr_t)mock_redeploy)
#include "logistics.inc"
int main(void){
    host.botCount=8;host.frame=12000;
    for(int i=0;i<8;i++){
        host.bots[i]=(char*)actors[i];
        bp_team[i]=(BPTeam){.team=1,.squad=i<4?1:2,.body=host.bots[i],.mobile=1};
        bf_owner_role[i]=host.bots[i];bp_spawned[i]=500;
    }
    BPForce *u=&bp_units[1][1];u->count=4;u->empty=1;
    BFShortage *gap=&bf_shortage[1][1];
    CHECK(!bf_want_beacon(4,1,2) && bf_want_beacon(3,1,1));
    relay=1;CHECK(bf_want_beacon(4,1,2));
    relay=0;siege=1;
    CHECK(bf_want_beacon(4,1,2) && !bf_want_beacon(4,1,0));
    bf_vehicle_seen[0]=host.frame;
    bf_logistics(1);CHECK(!gap->since); /* cross-squad carrier */
    charges=0;bf_logistics(1);CHECK(gap->since==host.frame);
    for(int i=0;i<3;i++){host.frame+=180;bf_vehicle_seen[0]=host.frame;bf_logistics(1);}
    bf_choose_role(0,1,1);CHECK(roles[0]==1);
    bf_choose_role(3,1,1);CHECK(roles[3]==2 && !recalled);
    roles[3]=3;bp_spawned[3]=501;host.frame+=2000;
    gap->since=host.frame-3000;gap->at=host.frame;
    u->fighting=1;bf_backup(1,1,gap);CHECK(!recalled);
    u->fighting=0;bp_captain[1][1]=host.bots[3];bf_backup(1,1,gap);CHECK(!recalled);
    bp_captain[1][1]=NULL;bf_backup(1,1,gap);
    CHECK(recalled==4 && gap->volunteer==host.bots[3]);
    bf_choose_role(3,1,1);CHECK(roles[3]==2 && !gap->reserved);
    /* The same squad now has its supply volunteer. A later deployment
       near a raider can spare one of two medics, but never both. */
    host.frame+=3000;
    roles[6]=0;
    for(int j=0;j<8;j++)bf_confirmed[j]=1;
    bf_demand_by_team[1]=(BFNeeds){0};
    siege=0;relay=1;
    bf_choose_role(1,1,1);
    CHECK(roles[1]==3 && roles[0]==1 && roles[2]==0 && roles[3]==2);
    host.frame+=3000;bf_choose_role(2,1,1);CHECK(roles[2]==0);
    puts("Supply availability, staffing and last-resort deployment passed");
    return 0;
}
