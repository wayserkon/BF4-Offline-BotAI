/* Reuse the roster and fake vehicle from vehicle_tests.c. */
#include "siege.h"
#define BP_LANE_TEST 1
#define bf_screen_reset() ((void)0)
static int g_brain=1,bpg_trial;
static int bf_grenade[8];
static unsigned bp_spawned[8];
#include "vehicle_tests.c"
int main(void){
 host.frame=900;host.botCount=6;
 for(int j=0;j<6;j++){
    host.bots[j]=(char*)actors[j];
    bp_team[j]=(BPTeam){.team=1,.squad=j/2+1,.body=host.bots[j],.mobile=1,.position={20,0,5}};
 }
 bp_flag_update();bp_siege_reset();
 BPCorridor a={.from=0,.to=1,.goal=1,.sign=1,.start=g_flag[0],.end=g_flag[1]};
 float x[BF_DIM]={1,.4f,.9f};
 bpl_begin(1,1,&a,x);
 CHECK(bpl_runs[1][1].count==2);
 bpl_runs[1][1].applied=1;
 for(int j=0;j<3;j++){
    host.frame+=180;
    bp_team[0].position[0]+=15;bp_team[1].position[0]+=15;
    bpl_review(1);
 }
 CHECK(bpl_covered(&bpl_coverage[1][0][1],2,host.frame));
 CHECK(!bpl_covered(&bpl_coverage[2][0][1],2,host.frame));
 CHECK(bpl_route[2].examples==1 && bpl_height[a.altitude+1].examples==1 && bpl_shape[a.join>0].examples==1);
 CHECK(bpl_runs[1][1].added && bpl_runs[1][1].passed==2);
 bp_siege_reset();
 CHECK(!bpl_route[2].examples && !bpl_covered(&bpl_coverage[1][0][1],2,host.frame));
 bpl_begin(1,2,&a,x);bp_spawned[2]=host.frame;
 for(int j=0;j<3;j++){
    host.frame+=180;
    bp_team[2].position[0]+=15;bp_team[3].position[0]+=33;
    bpl_review(1);
 }
 CHECK(!bpl_covered(&bpl_coverage[1][0][1],2,host.frame));
 CHECK(!bpl_runs[1][2].added && !bpl_runs[1][2].passed);
 for(int j=0;j<6;j++)bp_team[j].position[0]=j<2?-50.f:18.f;
 BPFront z[32]={0};owner[0]=owner[1]=2;
 bp_flags[0].last=bp_flags[1].last=2;
 for(int k=0;k<12;k++){
    host.frame+=180;
    bp_break_plan(1,2,0,2,z,18,20);
 }
 CHECK(bp_breakout[1].front==0 && bp_breakout[1].isolated);
 CHECK(bp_breakout[1].origin[0]< -45);
 CHECK(bp_siege_level(1)>.5f);
 CHECK(bp_breakout[1].wing[1]+bp_breakout[1].wing[2]+bp_breakout[1].wing[3]==0);
 printf("confirmed squad feedback, no warp/respawn credit, new origin on losing all flags, role and round reset\n");
 return 0;
}
