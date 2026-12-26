/* Engine seat choices and boarding are simulated. The fleet selector and
   the eligibility checks use the production code. */
#define BP_STRANDED_TEST 1
#include "vehicle_tests.c"
#undef vehicle_team
#undef player_squad
#undef BOT_CLASS
#undef is_pilot_bot
#undef bot_board
#undef sane_pos
#define sane_pos(p) isfinite((p)[0])
#define vehicle_team(v) 1
#define player_squad(pl) squads[bot_index(pl)]
#define BOT_CLASS(i) roles[i]
#define is_pilot_bot(i) ((i)==3)
#define vehicle_boxed_in(v) 0
#define drive_vehicle(...) 0
#define vehicle_transform(v,m) 0
#define heli_ground_below(...) 0.f
#define boat_landing(...) 0
static int g_pilotTest=-1,g_vstuckN[8],g_vreverseUntil[8];
static unsigned bp_spawned[8],g_pilotClaimAt[8];
static int squads[8]={1,1,2,2,3,3},roles[8]={0,1,1,1,2,3};
static char *g_pilotClaim[8];
static float g_hcUp[8],g_hcDown[8],g_hcPitch[8],g_hcRoll[8],g_hcYaw[8],g_hcOn[8];
static int pick(char *v,char *p,int preferred){
    for(int i=0;i<7;i++)if(rides[i]==v && fixture_seat[i]==0)return 1;
    return 0;
}
typedef int (*PickSeat_t)(char *,char *,int);
#define RVA_PICK_SEAT pick
static int board(int i,char *v){
    fixture_seat[i]=pick(v,host.bots[i],-1);rides[i]=v;return 1;
}
#define bot_board(i,v) board(i,v)
#include "fleet.inc"
int main(void){
    host.botCount=7;host.frame=1800;g_brain=1;
    for(int j=0;j<7;j++){
        host.bots[j]=(char*)actors[j];memcpy(actors[j],location,12);
    }
    bp_fleet_home[1]=2;
    bp_dispatch();
    CHECK(rides[3]==&vehicle && !fixture_seat[3] && bp_crew_driver(3));
    CHECK(rides[2]==&vehicle && fixture_seat[2]==1 && bp_essential(2,&vehicle));
    CHECK(!rides[1] && !rides[0] && !rides[4]);
    host.frame+=180;rides[2]=NULL;bp_stalled[3]=&vehicle;
    bp_dispatch();CHECK(!rides[2]);
    rides[3]=NULL;bp_stalled[3]=NULL;
    int human[33]={0,0,1};
    bp_assign_crew(&vehicle,1,location,0,human);
    CHECK(rides[1]==&vehicle && !rides[3] && !rides[2]);
    rides[1]=NULL;bp_manual_exit[1]=host.frame+900;
    bp_assign_crew(&vehicle,1,location,0,human);
    CHECK(rides[0]==&vehicle && !rides[1]);
    fixture_kind=VK_JET;CHECK(!bp_seat_role(&vehicle));
    fixture_kind=VK_BOAT;fixture_name="PWC";CHECK(!bp_key_vehicle(&vehicle));
    fixture_name="RCB";CHECK(bp_seat_role(&vehicle));
    puts("Engine seat choice, crew assignment and player order precedence passed");
    return 0;
}
