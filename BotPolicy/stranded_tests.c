/* Test the live stall, evacuation and recycling checks with no game input. */
#define BP_STRANDED_TEST 1
#include "vehicle_tests.c"
#undef main
#undef vehicle_bad
#undef bp_since_hit
#define vehicle_bad(v) 1
#define bp_since_hit(i) 2000
#define vehicle_used_at(v) 0
#define bf_launcher(p) 4
#define gun_sees(...) 0
static int notices[3],g_vstuckN[8],g_badN,g_badUntil[16],g_rideFor[8],g_gnShotAt[8],
    g_tgGun[8],g_tgTarget[8],g_vreverseUntil[8];
static char *g_gnVeh[8],*g_tgFor[8],*g_badVeh[16];
typedef struct BPHulk BPHulk;
static BPHulk *bp_scrapping[8];
#include "stranded.inc"
static void bp_fleet_message(int i,char *v,int state){notices[state]++;}
int main(void){
    host.botCount=7;host.frame=4800;
    for(int j=0;j<7;j++){
        host.bots[j]=(char*)actors[j];
        actors[j][0]=location[0]+45;actors[j][2]=location[2];
    }
    rides[0]=rides[1]=rides[2]=&vehicle;
    fixture_seat[1]=1;fixture_seat[2]=2;
    g_gnVeh[1]=&vehicle;g_gnGun[1]=g_gnTarget[1]=g_turOn[1]=1;
    g_progAt[0]=100;
    bp_jammed(0,&vehicle,location);
    CHECK(notices[1]==1 && !notices[2] && !exits[0] && !exits[1] && exits[2]==1);
    rides[2]=NULL;g_gnTarget[1]=0;host.frame+=30;
    bp_jammed(0,&vehicle,location);CHECK(!exits[0] && exits[1]==1);
    rides[1]=NULL;actors[6][0]=location[0]+230;
    host.frame+=870;bp_jammed(0,&vehicle,location);CHECK(!exits[0] && !notices[2]);
    host.frame+=30;bp_jammed(0,&vehicle,location);CHECK(exits[0]==1 && notices[2]==1);
    BPHulk *h=bp_hulks;
    CHECK(h->v==&vehicle && !bp_clear_hulk(h));
    rides[0]=NULL;CHECK(bp_clear_hulk(h));
    h->helper[0]=host.bots[3];h->expires[0]=host.frame+1600;
    CHECK(!bp_recycle(3,1,actors[3]));
    host.frame+=960;
    CHECK(!bp_recycle(4,1,actors[4]) && bp_recycle(3,1,actors[3])==&vehicle);
    rides[4]=&vehicle;CHECK(!bp_scrap(3,&vehicle,1));rides[4]=NULL;
    actors[6][0]=location[0]+80;CHECK(!bp_scrap(3,&vehicle,1));actors[6][0]=location[0]+230;
    actors[1][0]=location[0]+10;CHECK(!bp_scrap(3,&vehicle,1));actors[1][0]=location[0]+45;
    CHECK(bp_scrap(3,&vehicle,1) && h->attempts==1);
    CHECK(!bp_scrap(3,&vehicle,1)); /* no health reduction */
    puts("Stall, gunner, evacuation and recovery order scenarios passed");
    return 0;
}
