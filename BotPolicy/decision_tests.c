#include <stdio.h>
#include <stdlib.h>
#include "handling.h"
#include "response.h"
#include "duel.h"
#include "contact.h"
#define CHECK(expr) do { if(!(expr)){fprintf(stderr,"line %d: %s\n",__LINE__,#expr);exit(1);} } while(0)
int main(void){
    unsigned fast=0,slow=0,flickFast=0,flickSlow=0;
    for(unsigned i=0;i<12000;i++){
        BPState s={0};BPHandling h={.swing=1,.cross=.8f,.move=.7f};
        BPView v={i*137u,11,23,BP_RIFLE,12,1,0,1,1,NULL};
        bp_first_pull(&h,&s,&v,1.f);
        float first=h.flick;unsigned gate=s.delay;
        CHECK(gate>=192 && gate<=306);
        if(gate<=218){fast++;flickFast+=first!=0;}
        if(gate>=280){slow++;flickSlow+=first!=0;}
        v.now+=100;bp_first_pull(&h,&s,&v,-.4f);
        CHECK(h.flick==first && s.delay==gate && bp_tick(&s,&v)==BP_WAIT);
        v.now=s.first+gate;bp_first_pull(&h,&s,&v,0);
        CHECK(h.flick==first && bp_tick(&s,&v)==BP_FIRE);
        v.now+=145;bp_first_pull(&h,&s,&v,0);
        CHECK(fabsf(h.flick)<=fabsf(first));
        v.now+=120;bp_first_pull(&h,&s,&v,0);CHECK(h.flick==0);
    }
    CHECK(fast>2000 && slow>2000 && flickFast*slow>flickSlow*fast);
    printf("Large pull errors, fast %u/%u slow %u/%u\n",flickFast,fast,flickSlow,slow);
    for(int i=0;i<256;i++){
        CHECK(bp_glance_limit(0,200,i)<bp_glance_limit(1,200,i));
        CHECK(bp_glance_limit(1,24,i)<bp_glance_limit(0,200,i));
    }
    CHECK(!bp_travel_jump(7,0,200,0) && !bp_travel_jump(20,.3f,0,0));
    CHECK(bp_travel_jump(18,0,30,20) && !bp_travel_jump(18,0,250,20));
    int weak=0,strong=0,bold=0,angles=0;
    for(int j=0;j<5;j++)for(int k=1;k<=4;k++)for(int u=0;u<16;u++){
        int wall=u&1,aid=u&2,hit=u&4,exitRoute=u&8;
        int low=bp_duel_choice(18,j,k,25,wall,exitRoute,aid,0,hit);
        weak+=low==BP_CONTEST_LANE;
        strong+=bp_duel_choice(95,j,k,25,wall,exitRoute,aid,0,hit)==BP_CONTEST_LANE;
        bold+=bp_duel_choice(18,j,k,25,wall,exitRoute,aid,1,hit)==BP_CONTEST_LANE;
        angles+=low==BP_HOLD_ANGLE;
        CHECK(low!=BP_BREAK_CONTACT || exitRoute);
        CHECK(low!=BP_HOLD_ANGLE || wall);
    }
    printf("Contests in 320 situations: wounded %d healthy %d aggressive wounded %d, holds %d\n",
           weak,strong,bold,angles);
    CHECK(weak<strong && weak<bold && angles>0);
    int choice[4]={0},marks[2]={0};
    unsigned seed=932;
    for(int n=0;n<4096;n++){
        float x[13];int share;
        for(int j=0;j<13;j++){seed=1664525u*seed+1013904223u;x[j]=(seed>>16)/65535.f;}
        for(int j=0;j<13;j++)if(j==5 || j==6 || j>=10)x[j]=x[j]>.5f;
        unsigned mask=1|((!x[10] && !x[5])?2:0)|(x[11]?4:0)|((x[10]||x[0]<.55f)?8:0);
        int a=bp_open_policy(x,mask,&share);
        CHECK((mask&(1u<<a))!=0);
        choice[a]++;marks[share]++;
        CHECK(bp_open_policy(x,1,&share)==BP_SHOOT);
    }
    printf("Opener: fire %d approach %d cover %d evade %d share %d\n",
           choice[0],choice[1],choice[2],choice[3],marks[1]);
    CHECK(choice[0] && choice[1] && choice[2] && choice[3] && marks[0] && marks[1]);
    return 0;
}
