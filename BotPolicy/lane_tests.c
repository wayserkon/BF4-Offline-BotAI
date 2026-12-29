/* Reuse the roster and fake vehicle from vehicle_tests.c. */
#include "siege.h"
#define BP_LANE_TEST 1
#define bf_screen_reset() ((void)0)
static int g_brain=1,bpg_trial;
static int bf_grenade[8];
static unsigned bp_spawned[8];
static int rearSeen;
static float joined[8];
#define bp_relay(i) joined[i]
#define bp_rear_spawn(t,pos) rearSeen
#define bp_relay_reset() ((void)(rearSeen=0))
#include "vehicle_tests.c"
#include "deployable.h"
#include "tempo.h"
static int radioHere;
#define bp_live_beacon(t,q,p) radioHere
#include "relay.inc"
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
 /* Three friendly infantry are on the left, one on the centre, two
    approaching from behind the lost flag. Only the free member of
    the right squad may start its next leg early. */
 bp_siege_reset();
 BPBreakout *wave=&bp_breakout[1];
 wave->front=0;wave->deep=1;wave->isolated=1;
 wave->pressure=(BPSiege){.last=host.frame,.level=.91f};
 wave->wing[1]=1;wave->role[1]=BP_SPLIT;wave->role[2]=BP_FRONT;
 bp_orders[1][1]=(BPIntent){g_flag[1],1,host.frame,host.frame};
 bp_raiders[1].home=g_flag[0];bp_raiders[1].index=0;
 for(int i=0;i<6;i++){
    bp_team[i].position[0]=i<2?-40:43;
    bp_team[i].position[2]=i<2?26:i==2?20:35;
    bp_rush[i]=(BPRush){.body=host.bots[i],.side=1,.squad=bp_team[i].squad,.push=.8f};
 }
 drive[1].enemy=host.bots[4];
 float context[33][BF_DIM]={{0}};
 int diverted=0;
 for(int j=0;j<100;j++){
    wave->wave=host.frame-j;
    bp_outer_plan(1,context);
    int selected=bp_outer_order(0,1)!=NULL;
    bp_outer_plan(1,context);
    CHECK((bp_outer_order(0,1)!=NULL)==selected);
    CHECK(!bp_outer_order(1,1) && !bp_outer_order(0,0));
    diverted+=selected;
 }
 CHECK(diverted>0 && diverted<100);
 wave->isolated=0;bp_outer_plan(1,context);
 CHECK(!bp_outer_order(0,1));
 wave->isolated=1;wave->wave=host.frame-105;
 bp_team[3].position[2]=20;bp_outer_plan(1,context);
 CHECK(!bp_outer_order(0,1));
 drive[1].enemy=NULL;
 bp_march[1][1]=a;
 float side[]={40,0,5};
 BPFlank axis=bp_flank_axis(0,side);
 CHECK(axis.drive>0 && axis.x==1 && axis.z==0);
 CHECK(!bp_flank_axis(0,(float[]){40,0,32}).drive);
 CHECK(!bp_flank_axis(0,(float[]){40,7,5}).drive);
 CHECK(!bp_flank_axis(0,(float[]){105,0,5}).drive);
 drive[0].manual=1;CHECK(!bp_flank_axis(0,side).drive);drive[0].manual=0;
 bp_march[1][1].end=NULL;CHECK(!bp_flank_axis(0,side).drive);
 /* Still own home but unable to leave. The mobile squad can split early
    even behind the old 90 m cut. Do not borrow one in the opposite lane. */
 wave->isolated=0;wave->held=1;wave->front=1;wave->deep=-1;owner[0]=1;
 bp_team[3].position[2]=35;
 bp_team[0].position[0]=-90;
 drive[1].enemy=host.bots[4];
 for(int sign=-1;sign<=1;sign+=2){
    wave->wing[1]=sign;diverted=0;
    for(int j=0;j<60;j++){
        wave->wave=host.frame-200-j;
        bp_outer_plan(1,context);
        const BPCorridor *o=bp_outer_order(0,1);
        if(o){CHECK(o->sign==1);diverted++;}
        CHECK(!bp_outer_order(1,1));
    }
    CHECK(diverted && diverted<60);
 }
 wave->held=2;bp_outer_plan(1,context);CHECK(!bp_outer_order(0,1));
 wave->held=1;owner[0]=2;bp_outer_plan(1,context);CHECK(!bp_outer_order(0,1));
 drive[1].enemy=NULL;
 /* No home lock. Keep a normal raid through a casualty, stop combat
    detours only for that squad, confirm location before spawn preference. */
 bp_siege_reset();owner[0]=1;owner[1]=2;active[0]=1;active[1]=2;
 bp_flag_update();
 for(int i=0;i<6;i++){
    bp_team[i].position[0]=20;bp_team[i].position[2]=20;
 }
 int selected=0;
 for(int j=0;j<100 && !selected;j++){
    host.frame+=180;
    bp_raid_update(1,z);
    for(int q=1;q<=3;q++)if(bp_infiltration(1,q)>0){CHECK(!selected);selected=q;}
 }
 CHECK(selected && !bp_siege_level(1));
 BPIncursion *o=&bp_raiders[1].order[selected];
 int runner=2*(selected-1);
 CHECK(bp_raid_goal(runner)==1 && !bp_foothold(1,bases[0]));
 CHECK(bp_raid_origin(runner)==90 && bp_raid_goal(runner+1)==1);
 CHECK(!bp_infiltration(2,selected) && !bp_infiltration(1,33));
 float earlier=bp_disengage(runner);
 bp_team[runner].mobile=0;
 CHECK(bp_raid_goal(runner)<0 && bp_raid_goal(runner+1)==1);
 bp_team[runner].mobile=1;
 bp_team[runner].position[0]=96;
 host.frame+=180;
 CHECK(bp_incursion_review(1,selected,0) && o->anchored);
 CHECK(bp_foothold(1,bp_team[runner].position)>.5f && bp_disengage(runner)>earlier);
 drive[runner].manual=1;CHECK(bp_raid_goal(runner)<0);
 drive[runner].manual=0;
 bp_flags[1].state[1]=BP_TAKING;
 CHECK(bp_incursion_review(1,selected,0) && !o->captured);
 owner[1]=1;bp_flags[1].state[1]=BP_OWN;
 CHECK(bp_incursion_review(1,selected,0) && o->captured);
 CHECK(bp_raid_goal(runner)<0 && bp_foothold(1,bases[1])>0);
 host.frame+=180;
 CHECK(bp_incursion_review(1,selected,0));
 owner[1]=2;bp_flags[1].state[1]=BP_HOSTILE;
 CHECK(bp_incursion_review(1,selected,0) && !o->captured);
 owner[1]=1;bp_flags[1].state[1]=BP_OWN;
 CHECK(bp_incursion_review(1,selected,0));rearSeen=1;
 host.frame+=180;CHECK(!bp_incursion_review(1,selected,0));
 CHECK(!bp_foothold(1,bases[1]));
 *o=(BPIncursion){.flag=g_flag[1],.goal=1,.until=host.frame+900,.intent=1};
 CHECK(!bp_incursion_review(1,selected,1) && !bp_infiltration(1,selected));
 *o=(BPIncursion){.flag=g_flag[1],.goal=1,.until=host.frame+900,.intent=1};
 bp_siege_reset();CHECK(!rearSeen && !bp_infiltration(1,selected));
 /* A real flank can be reinforced without any squad raid order.
    The two friendly reports agree and one forward outlier cannot move it. */
 owner[1]=2;bp_flags[1].last=2;bp_flags[1].state[1]=BP_HOSTILE;
 bp_raiders[1].index=0;bp_raiders[1].home=g_flag[0];bp_raiders[1].stall=.48f;
 for(int i=0;i<6;i++){
    bp_team[i].position[0]=20;bp_team[i].reported=0;
    bp_team[i].contact[0]=i==2?103:50;bp_team[i].contact[2]=20;
 }
 bp_team[0].reported=host.frame;
 bp_contact_line(1,2,bases[0]);
 CHECK(!bp_current_line(1));
 bp_team[1].reported=bp_team[2].reported=host.frame;
 bp_contact_line(1,2,bases[0]);
 CHECK(bp_current_line(1) && bp_raiders[1].line.front==30);
 CHECK(!bp_foothold(1,(float[]){25,0,64}) && !bp_foothold(1,(float[]){18,0,20}));
 CHECK(!bp_foothold(1,(float[]){55,0,20}) && !bp_foothold(1,(float[]){82,0,127}));
 float *point=bp_team[1].position;point[0]=82;
 CHECK(bp_foothold(1,point)>0 && bp_foothold(2,point)==0 && !bp_raid_drive(1));
 float cost=28,priority=bp_relay_value(0,1,1,1,point,&cost);
 CHECK(priority>.4f && priority<1 && cost<28);
 radioHere=1;cost=28;
 CHECK(bp_relay_value(0,1,1,1,point,&cost)>priority);
 CHECK(bp_relay_value(0,1,1,1,bases[0],&cost)==0);
 /* Same two legal choices. One is the usual objective-nearest
    candidate, the other is an observed flank 32 m beyond the line. */
 float choose[4];
 for(int j=0;j<4;j++){
    radioHere=j>=2;
    bp_raiders[1].stall=j?.72f:.36f;
    bp_breakout[1].pressure=(BPSiege){.last=host.frame,.level=j?.88f:0};
    for(int i=2;i<6;i++){
        bp_team[i].position[0]=j==3?84:20;
        drive[i].enemy=j==3?host.bots[1]:NULL;
    }
    cost=28;
    float weight=bp_relay_value(0,1,1,1,point,&cost);
    BPRaidPool pool={0};
    bp_raid_offer(&pool,1,weight,cost,0);
    choose[j]=bp_raid_chance(&pool,3,18);
    CHECK(bp_raid_pick(&pool,3,-1,0)==3);
    unsigned picked=0;
    for(int roll=0;roll<65536;roll++)picked+=bp_raid_pick(&pool,3,18,roll)==1;
    CHECK(fabsf(picked/65536.f-choose[j])<.00002f);
 }
 CHECK(choose[0]<choose[1] && choose[1]<choose[2] && choose[3]<choose[0]);
 printf("Eligible flank fixture: regular %.3f pinned %.3f radio %.3f crowded %.3f\n",
     choose[0],choose[1],choose[2],choose[3]);
 for(int i=2;i<6;i++){bp_team[i].position[0]=20;drive[i].enemy=NULL;}
 int joins=0;
 joined[1]=.8f;
 for(int j=0;j<100;j++){
    bp_spawned[1]=host.frame-j;
    bp_join_flank(1,z);int take=bp_raid_goal(1)==1;
    joins+=take;
    bp_join_flank(1,z);CHECK((bp_raid_goal(1)==1)==take);
    CHECK(bp_raid_goal(0)<0);
 }
 CHECK(joins>0 && joins<100);
 joined[1]=0;CHECK(bp_raid_goal(1)<0);
 owner[1]=1;CHECK(!bp_foothold(1,point));
 owner[1]=2;host.frame+=541;CHECK(!bp_foothold(1,point));
 bp_siege_reset();CHECK(!bp_current_line(1));
 printf("confirmed squad feedback, no warp/respawn credit, new origin on losing all flags, role and round reset\n");
 return 0;
}
