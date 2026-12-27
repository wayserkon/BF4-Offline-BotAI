/* Offline checks for timing, evidence expiry, smoke and supply gates. */
#include <stdio.h>
#include "field.h"
#include "medic.h"
#include "pace.h"
#include "composition.h"
#include "route_model.h"
#include "placement.h"
static int n;
#define CHECK(expr) do{n++;if(!(expr)){fprintf(stderr,"field %d %s\n",__LINE__,#expr);return 1;}}while(0)
int main(void){
    CHECK(bf_clock(0,4,0)==0 && bf_clock(0,-4,0)==6);
    CHECK(bf_clock(-4,0,0)==3 && bf_clock(4,0,0)==9);
    CHECK(bf_clock(4,0,1.5707963f)==0 && bf_clock(0,4,1.5707963f)==3);
    CHECK(bf_clock(0,0,0)<0 && bf_clock(1,0,NAN)<0);
    float hidden=bps_raid_chance(.80f,35,0,-.4f,1,2,0,0,0,0);
    float relay=bps_raid_chance(.80f,95,0,-.4f,1,2,0,0,0,0);
    CHECK(hidden>.55f && hidden<1 && relay>0 && relay<hidden);
    CHECK(hidden>bps_raid_chance(.24f,35,0,-.4f,1,2,0,0,0,0));
    CHECK(hidden>bps_raid_chance(.80f,35,0,.88f,1,2,2,0,0,0));
    CHECK(!bps_raid_chance(0,35,0,-.4f,1,2,0,0,0,0));
    CHECK(!bps_raid_chance(1,35,0,-.4f,0,0,0,0,0,0));
    CHECK(!bps_raid_chance(1,35,0,-.4f,1,4,0,0,0,0));
    CHECK(!bps_raid_chance(1,35,0,-.4f,1,1,0,1,0,0));
    CHECK(!bps_raid_chance(1,35,0,-.4f,1,1,0,0,1,0));
    CHECK(!bps_raid_chance(1,35,15,-.4f,1,1,0,0,0,0));
    CHECK(!bps_raid_chance(1,95,0,-.4f,1,0,0,0,0,0));
    CHECK(!bps_raid_chance(1,95,0,-.4f,0,2,0,0,0,0));
    CHECK(!bps_raid_chance(1,140,0,-.4f,1,2,0,0,0,0));
    CHECK(!bps_raid_chance(1,8,0,-.4f,1,2,0,0,0,0));
    float away=bps_raid_chance(.8f,205,3,.80f,1,1,0,0,0,40);
    CHECK(away>0 && away<relay && !bps_raid_reach(205,30) && !bps_raid_reach(205,NAN));
    CHECK(bps_raid_chance(.8f,205,3,.8f,1,1,0,0,0,65)>away);
    CHECK(!bps_raid_chance(.8f,205,3,.8f,1,1,0,0,1,65));
    CHECK(!bps_raid_chance(.8f,205,3,.8f,1,0,0,0,0,65));
    CHECK(bps_relay_ready(.8f,1,1400,45,28));
    CHECK(!bps_relay_ready(.8f,0,1400,45,28) && !bps_relay_ready(.8f,-1,1400,45,28));
    CHECK(!bps_relay_ready(.8f,1,400,45,28) && !bps_relay_ready(.8f,1,1400,45,-8));
    CHECK(!bps_relay_ready(.8f,1,1400,32,26));
    CHECK(bps_rear(1,.8f,0)==.8f && bps_rear(.5f,.4f,.8f)==.4f);
    CHECK(!bps_rear(0,1,1) && !bps_rear(NAN,1,1) && !bps_rear(1,0,NAN));
    CHECK(bps_rear_chance(.85f,relay,95,0,1,2,0,0,0)>relay);
    CHECK(bps_rear_chance(0,relay,95,0,1,2,0,0,0)==relay);
    CHECK(bps_rear_chance(.8f,0,155,2,1,1,0,0,0)>.2f);
    CHECK(!bps_rear_chance(1,relay,95,0,1,1,0,1,0));
    CHECK(!bps_rear_chance(1,relay,95,0,1,1,0,0,1));
    CHECK(!bps_rear_chance(1,relay,95,0,0,2,0,0,0));
    CHECK(!bps_rear_chance(1,relay,95,0,1,0,0,0,0));
    CHECK(!bps_rear_chance(1,relay,95,0,1,2,3,0,0));
    CHECK(bps_overlap(2,2,1,38,1) && !bps_overlap(2,2,1,38,0));
    CHECK(!bps_overlap(2,3,1,38,1) && !bps_overlap(2,2,4,10,1));
    CHECK(bf_accept_kit(0,1,1,BF_SMOKE,1));
    CHECK(bf_accept_kit(0,0,1,BF_SMOKE,10));
    CHECK(!bf_accept_kit(0,1,1,BF_FRAG,119));
    CHECK(!bf_accept_kit(0,1,1,BF_FRAG,299));
    CHECK(bf_accept_kit(0,0,0,BF_SMOKE,120));
    CHECK(bf_accept_kit(0,0,0,BF_UNKNOWN,300));
    CHECK(bf_accept_kit(2,1,1,BF_FRAG,1));
    CHECK(!bf_accept_kit(2,0,1,BF_FRAG,100));
    CHECK(bf_accept_kit(2,0,1,BF_FRAG,150) && bf_accept_kit(2,0,0,BF_FRAG,210));
    CHECK(bf_screen_time(12,20) && !bf_screen_time(12,135));
    CHECK(!bf_screen_time(7,0) && !bf_screen_time(22,0));
    CHECK(bf_item("Gameplay/Gadgets/M18/U_M18")==BF_SMOKE);
    CHECK(bf_item("U_M34")==BF_FIRE);
    CHECK(bf_item("U_M67")==BF_FRAG);
    CHECK(bf_item("U_Grenade_RGO")==BF_FRAG);
    CHECK(bf_item("U_V40")==BF_FRAG);
    CHECK(bf_item("U_Handflare")==BF_FLARE);
    CHECK(bf_item("U_Flashbang")==BF_FLASH);
    CHECK(bf_item("U_M180")==BF_UNKNOWN);
    CHECK(bf_item(NULL)==BF_UNKNOWN);
    float eye[]={0,1.6f,0},end[]={0,1,20},p[]={1,0,6};
    CHECK(bf_lane(eye,end,p));
    CHECK(bf_cloud(eye,end,p,5.7f));
    p[0]=3;CHECK(!bf_lane(eye,end,p));
    p[1]=6;CHECK(!bf_cloud(eye,end,p,5.7f));
    p[1]=0;p[2]=-8;CHECK(!bf_cloud(eye,end,p,5.7f));
    p[2]=30;CHECK(!bf_cloud(eye,end,p,5.7f));
    CHECK(!bf_usable(60,61,BF_RADAR));
    CHECK(!bf_usable(50,0,BF_EAR));
    CHECK(bf_usable(100,35,BF_EAR));
    CHECK(!bf_usable(101,35,BF_EAR));
    CHECK(!bf_usable(151,51,BF_RADAR));
    CHECK(!bf_usable(151,33,BF_EYE));
    CHECK(!bf_usable(151,73,BF_FALL));
    CHECK(!bf_call_safe(8,5,540,0));
    CHECK(!bf_call_safe(15,2,50,0));
    CHECK(!bf_call_safe(16,1,130,1));
    CHECK(bf_call_safe(35,2,540,0));
    CHECK(!bp_rescue_budget(18,249,1));
    CHECK(bp_rescue_budget(18,370,1));
    CHECK(!bp_rescue_budget(18,358,0));
    CHECK(bp_rescue_budget(1,140,1));
    CHECK(bp_rescue_side(1.2f,.2f,44,235));
    CHECK(!bp_rescue_side(1.2f,1,44,235));
    CHECK(!bp_rescue_side(4,.2f,44,190));
    CHECK(!bp_rescue_side(3,.2f,30,320));
    CHECK(bp_rescue_cost(7,1,1,0)<bp_rescue_cost(7,1,0,0));
    CHECK(bp_rescue_cost(7,1,0,0)<bp_rescue_cost(7,0,0,0));
    float cases[][8]={{.38,.86,.85,0,0,.25,.15,.1},{.96,.15,.21,0,.9,1,1,.1},
                      {.96,.14,.52,0,0,.9,.65,.1},{.96,.22,.27,1,.9,1,1,1}};
    CHECK(bf_timing(cases[0],1,BF_PIN,1,50,UINT32_MAX).p[0]==1);
    for(int j=1;j<4;j++){
        BFTiming t=bf_timing(cases[j],1,BF_RUSH,0,60,123);
        CHECK(t.allowed==15 && t.prior<1 && t.confidence>0);
        float sum=0;
        for(int k=0;k<4;k++){
            CHECK(t.model[k]<=t.model[j] && t.p[k]>=0 && t.p[k]<=1);
            sum+=t.p[k];
        }
        CHECK(fabsf(sum-1)<1e-6f);
    }
    BFTiming late=bf_timing(cases[2],1,BF_RUSH,0,11,0);
    BFTiming onTime=bf_timing(cases[2],1,BF_RUSH,0,12,0);
    CHECK(late.allowed==11 && late.p[2]==0 && onTime.p[2]>.2f);
    CHECK(late.p[1]==onTime.p[1] && late.p[3]==onTime.p[3]);
    CHECK(fabsf(late.p[0]-onTime.p[0]-onTime.p[2])<1e-6f);
    CHECK(bf_timing(cases[1],1,BF_RUSH,0,6,4).p[0]==1);
    CHECK(bf_timing(cases[1],1,BF_RUSH,0,0,UINT32_MAX).action==0);
    BFTiming rush=bf_timing(cases[2],0,BF_RUSH,0,60,UINT32_MAX);
    BFTiming hold=bf_timing(cases[2],0,BF_HOLD,0,60,0);
    CHECK(rush.prior==1 && rush.p[2]==rush.chance && rush.action==2);
    CHECK(hold.p[2]<rush.p[2] && hold.action==0 && hold.rule==2);
    CHECK(bf_timing(cases[3],0,BF_PIN,1,60,UINT32_MAX).action==3);
    float weak[]={.72f,.40078586f,.11771099f,0,0,.86650324f,.15f,.7f};
    BFTiming fallback=bf_timing(weak,1,BF_TEAM,0,60,UINT32_MAX);
    CHECK(fallback.confidence<.015f && fallback.allowed==15 && fallback.prior==1);
    CHECK(fallback.rule==1 && fallback.p[1]==fallback.chance && fallback.action==1);
    float mixed[]={.79f,.32f,.55f,0,0,.9f,.65f,.7f};
    BFTiming dist=bf_timing(mixed,1,BF_TEAM,0,60,0);
    int picked[4]={0};
    for(unsigned i=0;i<8192;i++){
        unsigned draw=i*524288u+262144u;
        BFTiming t=bf_timing(mixed,1,BF_TEAM,0,60,draw);
        picked[t.action]++;
        if(t.action!=bf_timing(mixed,1,BF_TEAM,0,60,draw).action)return 1;
    }
    for(int k=0;k<4;k++)CHECK(picked[k]>0 && fabsf(picked[k]/8192.f-dist.p[k])<.00013f);
    mixed[5]=.2f;CHECK(bf_timing(mixed,1,BF_RUSH,1,60,UINT32_MAX).p[0]==1);
    cases[1][0]=NAN;CHECK(!bf_timing(cases[1],1,BF_PIN,1,60,UINT32_MAX).action);
    unsigned mask=0;
    for(int i=0;i<60;i++)mask|=1u<<bf_style(i,1+(i&1));
    CHECK(mask==31);
    BFHistory h={0};
    float x[12],row[8]={.4f,.6f,.75f,.7f,.4f,0,0,0};
    CHECK(!bf_features(&h,x));
    for(int k=0;k<2;k++){
        h.count=0;
        float lead[][4]={{.57f,.52f,.46f,.4f},{.3f,.33f,.37f,.4f}};
        for(int t=0;t<4;t++){
            row[0]=lead[k][t];bf_append(&h,row);
            CHECK(h.count==(unsigned)t+1 && bf_features(&h,x));
        }
        CHECK(bf_q(x)==k);
    }
    float sprint[]={.7f,.8f,1,.2f,.8f,0,0,1,.8f,.2f,0,0};
    CHECK(bf_q(sprint)==2);
    sprint[8]=NAN;CHECK(bf_q(sprint)<0);
    row[2]=NAN;bf_append(&h,row);CHECK(!bf_features(&h,x));
    BFRouter router;
    bf_router_reset(&router);
    float l[BF_DIM]={1,0,-1},r[BF_DIM]={1,0,1};
    CHECK(bf_rank(&router,l)==bf_rank(&router,r));
    CHECK(!bf_learn(&router,l,NAN));
    CHECK(bf_route_result(0,0)==0 && bf_route_result(6,5)==1);
    CHECK(bf_route_result(3,3)>bf_route_result(3,-3));
    for(int j=0;j<2048;j++){
        bf_learn(&router,l,1);bf_learn(&router,r,0);
    }
    CHECK(router.examples==4096 && bf_rank(&router,l)>bf_rank(&router,r)+.95);
    bf_router_reset(&router);
    CHECK(!router.examples && bf_rank(&router,l)==bf_rank(&router,r));
    BFNeeds needs={0};
    int roster[]={6,6,6,6},equipped[]={5,5,5,4},local[]={1,1,1,1};
    CHECK(bf_role(3,roster,equipped,local,&needs,500)==3);
    bf_demand(&needs,1,505,0);
    CHECK(bf_role(3,roster,equipped,local,&needs,510)==1);
    bf_demand(&needs,2,550,1);
    CHECK(bf_role(3,roster,equipped,local,&needs,2350)==3);
    CHECK(bf_role(3,roster,equipped,local,&needs,2310)==2);
    equipped[0]=2;
    CHECK(bf_role(3,roster,equipped,local,&needs,2500)==0);
    CHECK(bf_role(0,roster,equipped,local,&needs,510)==0);
    BFShortage gap={0};
    int group[]={2,1,2,0},team[]={7,7,6,4};
    BFNeeds idle={0};equipped[0]=6;
    CHECK(bf_relay_role(0,0,team,equipped,group,&idle,3000,0,0)==0);
    CHECK(bf_relay_role(0,0,team,equipped,group,&idle,3000,.9f,500)==3);
    CHECK(bf_relay_role(0,0,team,equipped,group,&idle,3000,.2f,500)==0);
    CHECK(bf_relay_role(1,1,team,equipped,group,&idle,3000,1,0)==1);
    group[3]=1;
    CHECK(bf_relay_role(2,2,team,equipped,group,&idle,3000,1,0)==2);
    CHECK(bf_relay_role(3,2,team,equipped,group,&idle,3000,1,0)==3);
    bf_demand(&idle,2,2990,1);
    CHECK(bf_relay_role(3,2,team,equipped,group,&idle,3000,1,0)==2);
    group[3]=0;equipped[0]=2;
    CHECK(bf_relay_role(2,0,team,equipped,group,&idle,3000,1,0)==0);
    CHECK(!bf_need_support(&gap,180,1,1,0));
    CHECK(bf_need_support(&gap,720,1,1,0));
    CHECK(!bf_need_support(&gap,900,1,1,1));
    CHECK(!bf_need_support(&gap,1080,1,1,0));
    CHECK(!bf_need_support(&gap,1980,1,0,0));
    CHECK(!bf_spare(3,roster,local));
    local[2]=0;
    CHECK(bf_spare(3,roster,local));
    CHECK(!bf_spare(1,roster,local) && !bf_spare(0,roster,local));
    local[1]=2;CHECK(bf_spare(1,roster,local));
    printf("Field scenarios: %d passed\n",n);
    return 0;
}
