/* Run the real decision paths with an eight-slot fake roster and vehicle. */
#define main team_suite
#include "team_tests.c"
#undef main
#undef vehicle_pos
#undef player_vehicle
#undef rd32
enum { VK_TANK,VK_IFV,VK_AA,VK_LIGHT,VK_BOAT,VK_ATTACK_HELI,VK_TRANSPORT_HELI,VK_JET,VK_STATIC };
static char vehicle,*rides[8],*g_vreg[]={&vehicle};
static float location[]={22,0,20};
static int fixture_kind=VK_TANK,occupied,blocked,fixture_seat[8],exits[8],g_vregN=1,g_vehHold;
static int g_sRider[8],g_exitUntil[8],g_vpathN[8],g_progAt[8],g_owHave[8],g_pilotRideAt[8],
    g_turFire[8],g_turOn[8],g_gnGun[8],g_gnTarget[8],g_hitAt[8];
static struct {int n;} g_inject[8];
static unsigned bp_manual_exit[8];
static char *fixture_name="M2HB";
#define player_vehicle(p) rides[bot_index(p)]
#define rd32(p) fixture_seat[bot_index((p)-0x14e0)]
#define vehicle_pos(v,out) (memcpy(out,location,12)!=NULL)
#define vehicle_kind(v) fixture_kind
#define vehicle_valid(v) ((v)==&vehicle)
#define vehicle_board_safe(v) 1
#define vehicle_bad(v) 0
#define vehicle_health_frac(v) .9f
#define vehicle_speed(v) 0
#define vehicle_name(v,b,n) snprintf(b,n,"%s",fixture_name)
#define vehicle_team(v) 0
#define vehicle_occupied(v) occupied
#define vehicle_is_heli(v) (fixture_kind==VK_TRANSPORT_HELI)
#define is_pilot_bot(i) 0
#define g_hcFire g_turFire
#define bot_exit_vehicle(i) (exits[i]++)
#define bp_landing(...) 1
#define bf_handoff(...) (!blocked)
#define ray_hit(...) blocked
static int bot_board(int i,char *v){rides[i]=v;return 1;}
static char *gunner_target(int i,const float *gp,float *tp){return host.bots[6];}
#include "strategy.inc"
#include "station.inc"
#include "crew.inc"
#if !defined(BP_STRANDED_TEST) && !defined(BP_LANE_TEST)
int main(void){
    CHECK(bp_armed_boat("RCB") && bp_armed_boat("DV15") && !bp_armed_boat("RIB") && !bp_armed_boat("PWC"));
    CHECK(bp_fit_driver(1,0,0,0,0,1,60)>bp_fit_driver(0,0,1,1,0,1,5));
    CHECK(bp_fit_driver(1,1,1,0,0,0,300)>bp_fit_driver(1,0,0,0,0,1,10));
    CHECK(bp_grounded(2699,900,0,0,1)==BP_RETRY && bp_grounded(2700,900,0,0,1)==BP_RELEASE);
    CHECK(bp_grounded(4900,899,0,0,1)==BP_ANCHOR && bp_grounded(9000,900,1,0,1)==BP_ANCHOR);
    CHECK(bp_grounded(9000,900,0,1,1)==BP_RETRY && bp_grounded(9000,900,0,0,0)==BP_RETRY);
    CHECK(bp_stay_gunner(.3f,1,1,1) && !bp_stay_gunner(.3f,0,1,1) && !bp_stay_gunner(.1f,1,1,1));
    CHECK(!bp_stay_gunner(.9f,0,0,1) && bp_stay_gunner(.9f,0,1,0));
    BPJet a=bp_jet_axes(2,0,0,25,50);CHECK(a.pitch<0 && a.thrust==1 && !a.roll);
    host.botCount=7;host.frame=900;
    for(int j=0;j<7;j++){
        host.bots[j]=(char*)actors[j];memcpy(actors[j],location,12);
        bp_team[j]=(BPTeam){.team=j==6?2:1,.squad=1,.body=host.bots[j],.mobile=1};
        memcpy(bp_team[j].position,location,12);
    }
    bp_flag_update();bp_strategy();
    CHECK(bp_strategy_goal(1,1)==1);
    CHECK(bp_command[1].ready && bp_command[2].ready && !bp_command[1].native && !bp_command[2].native);
    CHECK(bp_command[1].main==1 && bp_command[2].main==0);
    CHECK(bp_command[1].other==-1);
    CHECK(bp_authority(4,95,0,1)>bp_authority(2,45,.8f,1));
    CHECK(bp_authority(4,95,0,1)>bp_authority(4,95,0,0));
    bp_roster(5,120,19,0);
    host.frame+=181;bp_strategy();
    CHECK(bp_command[1].native && !bp_command[1].pending && bp_command[1].main<0);
    CHECK(!bp_command[2].native && bp_command[2].main==0);
    bp_directive[1]=(BPDirective){19,host.frame+200,g_flag[1],1,0};
    host.frame+=181;bp_strategy();CHECK(bp_command[1].main==1 && !bp_command[1].pending);
    host.frame+=181;bp_strategy();CHECK(bp_command[1].main<0);
    bp_roster(5,15500,19,0);
    host.frame+=181;bp_strategy();CHECK(!bp_command[1].native && bp_command[1].main==1);
    float weights[32];for(int i=0;i<32;i++)weights[i]=-INFINITY;
    CHECK(bp_pick_front(weights,-1,33,3)==-1);
    weights[0]=0;weights[1]=10;weights[2]=11;
    int second=0;
    for(int i=0;i<500;i++){
        int choice=bp_pick_front(weights,-1,i,3);
        CHECK(choice==1 || choice==2);second+=choice==1;
        CHECK(bp_pick_front(weights,2,i,3)==1);
    }
    CHECK(second>120 && second<250);
    owner[1]=1;CHECK(bp_strategy_goal(1,1)==-1);
    owner[1]=2;host.frame+=241;CHECK(bp_strategy_goal(1,1)==-1);
    BPFront z={.armor=1};
    CHECK(bp_front_value(z,0,40,0,0,1,0,0,0)>bp_front_value(z,0,40,0,0,0,0,0,0));
    float first=bp_front_value(z,0,40,0,0,0,0,0,0);z.assigned++;
    CHECK(bp_front_value(z,0,40,0,0,0,0,0,0)<first);
    CHECK(bp_mount_kind("HIMARS")==0 && bp_mount_kind("KORD")==BP_MOUNT_MG);
    CHECK(!bp_mount_accept(BP_MOUNT_MG,1,1,0,50));
    CHECK(bp_mount_accept(BP_MOUNT_AT,1,1,0,50));
    CHECK(!bp_mount_accept(BP_MOUNT_AT,0,0,0,50));
    CHECK(!bp_mount_accept(BP_MOUNT_AT,1,1,0,3));
    host.frame=1260;fixture_kind=VK_STATIC;blocked=1;bp_station_tick();CHECK(!rides[0]);
    blocked=0;bp_station_tick();CHECK(bp_operating(0,&vehicle));
    host.frame+=181;bp_station_tick();CHECK(exits[0]==1);
    rides[0]=NULL;bp_station_tick();CHECK(!bp_station[0].gun);
    fixture_kind=VK_TANK;rides[6]=&vehicle;bp_vehicle_history();host.frame+=60;
    bp_salvage(0,host.bots[0],host.bots[0]);CHECK(!rides[0]);
    rides[6]=NULL;blocked=1;bp_salvage(0,host.bots[0],host.bots[0]);CHECK(!rides[0]);
    blocked=0;bp_salvage(0,host.bots[0],host.bots[0]);CHECK(bp_crew_driver(0));
    bp_auto_exit(0,&vehicle);CHECK(exits[0]==1);
    rides[1]=&vehicle;fixture_seat[1]=1;bp_auto_exit(1,&vehicle);CHECK(!exits[1]);
    fixture_seat[1]=2;bp_auto_exit(1,&vehicle);CHECK(exits[1]==1);
    fixture_kind=VK_LIGHT;bp_auto_exit(0,&vehicle);CHECK(exits[0]==2);
    fixture_kind=VK_STATIC;fixture_name="M142_HIMARS";bp_auto_exit(0,&vehicle);CHECK(exits[0]==2);
    rides[0]=NULL;CHECK(!bp_crew_driver(0));
    printf("Strategy, mounted weapons and vehicle ownership: %d passed\n",tests);
    return 0;
}
#endif
