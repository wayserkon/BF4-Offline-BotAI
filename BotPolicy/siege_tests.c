#include "siege.h"
#include <stdio.h>
#define CHECK(test) do{if(!(test)){fprintf(stderr,"siege line %d: %s\n",__LINE__,#test);return 1;}}while(0)
int main(void){
    CHECK(!bp_raid_sector(15,0,1) && !bp_raid_sector(4,3.5f,1));
    CHECK(!bp_raid_sector(10,1,0) && bp_raid_sector(10,1,1) && bp_raid_sector(4,1,0));
    CHECK(bp_raid_duration(50)==2160 && bp_raid_duration(215)>3600 && bp_raid_duration(450)==4800);
    BPSiege a={0};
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
    for(int q=1;q<=7;q++)wave[q]=(BPWave){4,q==2,q==2?3.8f:1.5f};
    unsigned char roles[33]={0};
    for(unsigned seed=0;seed<80;seed++){
        bp_wave_roles(wave,roles,.96f,2,seed);
        int counts[4]={0};for(int q=1;q<=7;q++)counts[roles[q]]++;
        CHECK(roles[2]==BP_FRONT && counts[BP_FRONT]==1 && counts[BP_RAID]<=2 && counts[BP_SPLIT]>=4);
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
    puts("siege: pressure, recovery, sides, roster, model and role bounds OK");
}
