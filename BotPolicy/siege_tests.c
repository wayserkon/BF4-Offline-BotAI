#include "siege.h"
#include <stdio.h>
#define CHECK(test) do{if(!(test)){fprintf(stderr,"siege line %d: %s\n",__LINE__,#test);return 1;}}while(0)
int main(void){
    {
        /* Projected A -> B samples. Empty wing is determined from the
           approach, excluding rear spawns and other floors. */
        float p[][3]={{-20,0,-36},{12,0,-28},{60,1,-30},{2,0,3},{7,8,29},{-58,0,28}};
        int left=0,right=0;
        for(int i=0;i<6;i++){
            int s=bp_gate_side(p[i],128);left+=s<0;right+=s>0;
        }
        CHECK(left==3 && right==0 && bp_gap_side(left,right)==1);
        CHECK(bp_gap_side(right,left)==-1 && !bp_gap_side(3,2) && !bp_gap_side(1,0));
        CHECK(bp_gap_runner((float[]){-55,0,-8},1) && bp_gap_runner((float[]){-55,0,8},-1));
        CHECK(!bp_gap_runner(p[0],1) && !bp_gap_runner(p[2],-1) && !bp_gap_runner(p[4],1));
        CHECK(bp_gap_odds(.85f,.7f,0)>bp_gap_odds(.85f,.3f,0));
        CHECK(bp_gap_odds(.85f,.7f,0)>bp_gap_odds(.85f,.7f,1));
    }
    float split=bp_outer_odds(40,-22,118,.9f,BP_SPLIT,.25f,0);
    CHECK(split>.75f && split<1);
    CHECK(bp_outer_odds(-40,-22,118,.9f,BP_SPLIT,.25f,0)==split);
    CHECK(bp_outer_odds(40,-22,118,.9f,BP_SPLIT,-.25f,1)<split);
    CHECK(!bp_outer_odds(40,-22,118,.9f,BP_FRONT,.25f,0));
    CHECK(!bp_outer_odds(40,-22,118,.1f,BP_SPLIT,.25f,0));
    CHECK(!bp_outer_odds(7,-22,118,.9f,BP_RAID,.25f,0));
    CHECK(!bp_outer_odds(40,101,118,.9f,BP_RAID,.25f,0));
    CHECK(bp_outer_recall(10,14,-48,3) && bp_outer_recall(10,-5,-48,-46));
    CHECK(!bp_outer_recall(10,16,-48,-41) && !bp_outer_recall(10,120,-48,0));
    {
        BPLCoverage c={0};
        float p[]={30,0,15},q[]={45,0,16};
        CHECK(bpl_passage(p,q,100)==5 && bpl_passage(q,p,100)<0);
        CHECK(bpl_open(&c,5,180) && !bpl_open(&c,5,360));
        CHECK(bpl_covered(&c,2,400) && !bpl_covered(&c,0,400));
        CHECK(!bpl_covered(&c,2,1800) && bpl_open(&c,5,1800));
        p[1]=q[1]=-4;CHECK(bpl_passage(p,q,100)==2);
        p[1]=q[1]=4;CHECK(bpl_passage(p,q,100)==8);
        p[2]=q[2]=-17;CHECK(bpl_passage(p,q,100)==6);
        p[2]=q[2]=2;CHECK(bpl_passage(p,q,100)==7);
        q[0]=81;CHECK(bpl_passage(p,q,100)<0);
        CHECK(bpl_reward(.5f,1,.5f,1,1)>bpl_reward(.5f,1,.5f,1,0));
        CHECK(bpl_reward(0,1,0,0,1)==bpl_reward(0,1,0,0,0));
        CHECK(bpl_reward(1,1,1,0,0)>bpl_reward(.1f,.3f,.1f,1,1));
        BFRouter arms[3];float x[BF_DIM]={1,.5f,.8f};
        for(int j=0;j<3;j++)bf_router_reset(arms+j);
        for(int j=0;j<24;j++)for(int k=0;k<3;k++)CHECK(bf_learn(arms+k,x,k==2?.89f:.13f));
        int picked[3]={0};
        for(int j=0;j<1000;j++)picked[bpl_draw(arms,3,x,bf_mix(j))]++;
        CHECK(picked[0] && picked[1] && picked[2]>600);
    }
    {
        BPWave groups[33]={0};signed char wing[33]={0};float lateral[33]={0};
        groups[1]=groups[2]=groups[3]=(BPWave){.n=4,.odds=3};
        lateral[2]=-40;lateral[3]=48;
        bp_march_wings(groups,lateral,wing,10);
        CHECK(!wing[1] && wing[2]==-1 && wing[3]==1);
        bp_march_wings(groups,lateral,wing,99);
        CHECK(!wing[1] && wing[2]==-1 && wing[3]==1);
        groups[2].n=0;bp_march_wings(groups,lateral,wing,20);
        CHECK(!wing[1] && !wing[2] && wing[3]==1);
        groups[1].n=0;bp_march_wings(groups,lateral,wing,31);
        CHECK(!wing[1] && !wing[2] && !wing[3]);
    }
    CHECK(!bp_raid_sector(15,0,1) && !bp_raid_sector(4,3.5f,1));
    CHECK(!bp_raid_sector(10,1,0) && bp_raid_sector(10,1,1) && bp_raid_sector(4,1,0));
    CHECK(bp_raid_duration(50)==2160 && bp_raid_duration(215)>3600 && bp_raid_duration(450)==4800);
    BPSiege a={0};
    /* Reinforcement waves interrupt the crowd threshold. A single
       alarm must still expire, even if sporadic contacts continue. */
    BPSiege waves={0},brief={0},through={0},noContact={0};
    for(unsigned t=180;t<=900;t+=180){
        int home=(t/180)%2?11:7;
        bp_siege_sample(&waves,t,3,1,2,26,home,2,0,0);
        CHECK(!bp_siege_sample(&brief,t,3,1,2,26,t==180?11:7,2,0,0));
        CHECK(!bp_siege_sample(&through,t,3,1,2,26,home,2,home==7,0));
        CHECK(!bp_siege_sample(&noContact,t,3,1,2,26,home,home==7?0:2,0,0));
    }
    CHECK(waves.level>=.5f);
    CHECK(!bp_siege_sample(&waves,1080,3,2,1,26,11,2,0,0) && !waves.lastTrap);
    unsigned f=180;
    /* Neutral opening, ordinary 1 vs 2 control with a push already on B. */
    for(;f<=1800;f+=180)CHECK(!bp_siege_sample(&a,f,3,0,1,28,26,16,0,1));
    for(;f<=3600;f+=180)CHECK(!bp_siege_sample(&a,f,3,1,2,28,16,11,8,1));
    for(int j=0;j<3;j++,f+=180)CHECK(!bp_siege_sample(&a,f,3,1,2,28,18,6,0,1));
    CHECK(bp_siege_sample(&a,f,3,1,2,28,18,6,0,1)==.25f);
    CHECK(bp_siege_sample(&a,f,3,1,2,28,18,6,0,1)==.25f);
    for(int j=0;j<4;j++)bp_siege_sample(&a,f+=180,3,1,2,28,18,6,0,1);
    CHECK(a.level>.9f && a.level<=1);
    float peak=a.level;
    BPSiege tied=a;
    CHECK(bp_siege_sample(&tied,f+180,3,1,1,25,16,5,2,0)>.8f);
    CHECK(bp_siege_sample(&tied,f+360,3,2,1,25,16,5,2,0)==0);
    tied=a;
    for(int j=1;j<=9;j++)bp_siege_sample(&tied,f+180*j,3,1,1,25,20,1,1,0);
    CHECK(tied.level>.32f && tied.level<peak);
    for(int j=10;j<=20;j++)bp_siege_sample(&tied,f+180*j,3,1,1,25,20,1,1,0);
    CHECK(!tied.level);
    BPSiege empty={0};
    for(unsigned x=180;x<=1800;x+=180)CHECK(!bp_siege_sample(&empty,x,3,1,1,25,20,8,0,1));
    for(unsigned x=1980;x<=2700;x+=180)bp_siege_sample(&empty,x,3,1,2,25,10,1,0,0);
    CHECK(empty.level>=.5f);
    CHECK(bp_siege_sample(&a,f+=180,3,1,2,28,4,3,10,0)<peak && a.level>0);
    CHECK(!bp_siege_sample(&a,f+=180,3,2,1,28,20,14,0,1));
    for(int j=0;j<7;j++)bp_siege_sample(&a,f+=180,3,0,3,10,0,0,0,0);
    CHECK(a.level==1);
    CHECK(!bp_siege_sample(&a,60,3,0,3,10,0,0,0,0));
    CHECK(!bp_siege_sample(&a,600,3,0,3,10,0,0,0,0));
    BPBalance base={.round=42},effective=bp_siege_balance(base,1500,1499,0,.85f);
    CHECK(effective.side==2 && effective.level==.85f && !base.side);
    int teams[64];for(int i=0;i<64;i++)teams[i]=1+i%2;
    CHECK(bp_select(&effective,teams,64)==8);
    CHECK(bp_select_pressure(&effective,teams,64,.5f)==8);
    CHECK(bp_select_pressure(&effective,teams,64,1)==12);
    CHECK(bp_select_pressure(&(BPBalance){0},teams,64,1)==0);
    for(int i=0;i<64;i+=2)CHECK(!bp_bonus(i+1));
    CHECK(!bp_siege_balance(base,0,0,1,0).level);
    CHECK(!bp_siege_balance(base,900,1300,0,1).level);
    CHECK(!bp_siege_balance((BPBalance){0},900,1300,1,0).level);
    base.side=1;base.level=.8f;
    CHECK(bp_siege_balance(base,900,1300,.54f,0).level==.8f);
    CHECK(bp_siege_balance(base,900,1300,.95f,0).level==.95f);
    CHECK(!bp_siege_balance(base,0,0,1,0).side);
    float urgent=bp_advance_odds(95,0,0,90,1,3,0,2);
    CHECK(urgent>.55f && urgent<1 && urgent>bp_advance_odds(43,1,0,90,8,8,4,2));
    BPWave wave[33]={0};
    for(int q=1;q<=7;q++)wave[q]=(BPWave){.n=4,.smoke=q==2,.odds=q==2?3.8f:1.5f};
    unsigned char roles[33]={0};
    for(unsigned seed=0;seed<80;seed++){
        bp_wave_roles(wave,roles,.96f,2,seed);
        int counts[4]={0};for(int q=1;q<=7;q++)counts[roles[q]]++;
        CHECK(roles[2]==BP_FRONT && counts[BP_FRONT]==1 && counts[BP_RAID]<=2 && counts[BP_SPLIT]>=4);
        signed char wing[33]={0};float lat[33]={0};
        lat[1]=84;lat[4]=-80;
        bp_wave_wings(wave,roles,lat,wing,seed);
        CHECK(!wing[2] && wing[1]==1 && wing[4]==-1);
        int sum=0;
        for(int q=1;q<=7;q++)sum+=wing[q];
        CHECK(sum==0);
    }
    bp_wave_roles(wave,roles,1,1,7);
    for(int q=1;q<=7;q++)CHECK(roles[q] && roles[q]!=BP_RAID);
    bp_wave_roles(wave,roles,0,2,9);
    for(int q=0;q<33;q++)CHECK(!roles[q]);
    float scores[32],mass=0;
    for(int k=0;k<32;k++)scores[k]=-INFINITY;
    CHECK(bp_raid_sample(scores,.5f,123,&mass)==-1 && mass==0);
    scores[4]=bp_raid_logit(90,0,2,0,30,160,1,155,0,2);
    bp_raid_sample(scores,.5f,123,&mass);
    float first=mass;
    CHECK(first>0 && first<1);
    scores[17]=scores[4];
    bp_raid_sample(scores,.5f,123,&mass);
    CHECK(fabsf(first-mass)<1e-5f);
    scores[17]-=2;
    int quiet=0,crowded=0,keep=0;
    for(unsigned seed=0;seed<10000;seed++){
        int k=bp_raid_sample(scores,.5f,seed,&mass);
        CHECK(k==bp_raid_sample(scores,.5f,seed,&mass));
        if(k==4)quiet++;
        else if(k==17)crowded++;
        else if(k==-1)keep++;
        else CHECK(0);
    }
    CHECK(quiet>5*crowded && crowded>0 && keep>0 && fabsf(keep/10000.f+mass-1)<.025f);
    CHECK(!bp_pass_contact(.9f,35,.4f,1,0) && !bp_pass_contact(.9f,25,.94f,0,0));
    CHECK(!bp_pass_contact(.9f,15,.3f,0,0) && bp_pass_contact(.9f,35,.3f,0,500));
    CHECK(!bp_pass_contact(.25f,35,.3f,0,500));
    {
        BPFlank flank={0,1,.8f};
        CHECK(!bp_peripheral(flank,15,0) && !bp_peripheral(flank,5,29));
        CHECK(bp_peripheral(flank,19,2) && bp_peripheral(flank,-20,-3));
        CHECK(!bp_peripheral((BPFlank){0},40,0));
        CHECK(bp_focus_roll(flank,.85f,680) && !bp_focus_roll(flank,.15f,680));
        CHECK(!bp_focus_roll((BPFlank){0},.99f,0));
        CHECK(bp_step_credit(flank,0,2.2f)>.99f);
        CHECK(bp_step_credit(flank,2.2f,0)<.41f && bp_step_credit(flank,0,-2.2f)>.39f);
        CHECK(bp_step_credit((BPFlank){0},2.2f,0)>.99f);
    }
    {
        float easy=bp_stall_odds(.75f,.06f,.20f,.5f,.96f,.4f,.4f);
        float stuck=bp_stall_odds(.08f,.55f,0,.5f,.62f,.4f,.4f);
        float normal,locked,home;
        float options[32];for(int k=0;k<32;k++)options[k]=-INFINITY;
        options[5]=1.3f;
        bp_raid_sample(options,bp_stay_cost(easy,0,0),9,&normal);
        bp_raid_sample(options,bp_stay_cost(stuck,0,0),9,&locked);
        bp_raid_sample(options,bp_stay_cost(stuck,1,BP_RAID),9,&home);
        CHECK(stuck>easy && normal>0 && normal<locked && locked<home && home<1);
        float start[3]={0},goal[]={0,0,200};
        CHECK(!bp_depth(start,goal,(float[]){80,0,-20},20));
        CHECK(!bp_depth(start,goal,(float[]){0,0,115},110));
        CHECK(!bp_depth(start,goal,(float[]){0,20,168},98));
        CHECK(bp_depth(start,goal,(float[]){20,3,142},110)>.5f);
    }
    puts("siege: pressure, recovery, sides, roster, model and role bounds OK");
}
