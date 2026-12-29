#include <stdio.h>
#include "smoke.h"

#define CHECK(expr) do{if(!(expr)){fprintf(stderr,"smoke %d: %s\n",__LINE__,#expr);return 1;}}while(0)
int main(void){
    float p[]={0,0,0},leg[]={20,0,0},aim[3];
    {
        CHECK(!bf_toss_ready(12,0,0) && bf_toss_ready(18,-.25f,.22f)==1);
        CHECK(!bf_toss_ready(30,.30f,0) && !bf_toss_ready(36,0,.26f));
        CHECK(bf_toss_ready(42,-.3f,0)<0 && bf_toss_ready(42,.1f,0)==1);
        CHECK(bf_toss_ready(43,0,0)<0 && bf_toss_ready(30,NAN,0)<0);
        BFFrontRisk squad={0};
        bf_risk_add(&squad,1,3,8,0,1,1,1);
        bf_risk_add(&squad,0,0,31,0,1,1,1);
        CHECK(!squad.close && !squad.fighting && !bf_front_risk(squad,60,85,1));
        bf_risk_add(&squad,0,0,10,0,1,0,0);
        float calm=bf_front_risk(squad,60,85,1);
        CHECK(calm>0 && calm<.25f && !bf_front_risk(squad,8,85,1));
        bf_risk_add(&squad,0,0,20,0,1,1,1);
        bf_risk_add(&squad,0,0,-5,0,1,1,0);
        CHECK(squad.close==2 && squad.ahead==2 && squad.fighting==1 && squad.injured==1 && squad.rear==1);
        CHECK(bf_front_risk(squad,60,85,1)>calm+.35f);
        float ally[]={0,0,13},contact[]={22,0,13};
        CHECK(bf_guard_aim(p,ally,contact,0,1,20,aim)>0 && aim[0]==8.5f && aim[2]==13);
        CHECK(!bf_guard_aim(p,ally,contact,0,-1,20,aim));
        CHECK(!bf_guard_aim(p,ally,contact,0,1,131,aim));
        CHECK(!bf_guard_aim(p,(float[]){0,3,13},contact,0,1,20,aim));
        CHECK(!bf_guard_aim(p,ally,(float[]){22,4,13},0,1,20,aim));
        float path[]={0,0,0,2,0,0,6,0,1,12,0,2,16,0,3};
        CHECK(bf_walk_leg(p,path,5,aim) && aim[0]==16 && aim[2]==3);
        CHECK(!bf_walk_leg(p,path,3,aim));
        path[9]=0;path[11]=12;
        CHECK(!bf_walk_leg(p,path,5,aim));
        path[9]=12;path[11]=0;path[10]=-4;
        CHECK(!bf_walk_leg(p,path,5,aim));
    }
    BFArea zones[]={{{9,0,0},200,740,1,BF_SMOKE},{{0,0,0},0,0,2,BF_FIRE}};
    BFScreen s=bf_screen_scan(zones,2,175,1,p,leg);
    CHECK(!s.cloud && s.pending==25 && !bf_relay_aim(p,leg,&s,aim));
    CHECK(!bf_screen_scan(zones,2,175,2,p,leg).pending);
    s=bf_screen_scan(zones,2,200,2,p,leg);
    CHECK(s.cloud==zones && !s.inside && s.distance==9);
    CHECK(!bf_relay_aim(p,leg,&s,aim));
    CHECK(!bf_screen_scan(zones,2,740,1,p,leg).cloud);
    CHECK(!bf_screen_scan(zones,2,300,1,p,(float[]){0,0,30}).cloud);
    zones[0].p[1]=3;
    CHECK(!bf_screen_scan(zones,2,300,1,p,leg).cloud);
    zones[0].p[1]=0;
    p[0]=6;
    s=bf_screen_scan(zones,2,300,2,p,leg);
    CHECK(s.cloud==zones && s.inside && bf_relay_aim(p,leg,&s,aim));
    CHECK(aim[0]==19.5f && aim[2]==0);
    CHECK(!bf_relay_aim(p,(float[]){15,0,0},&s,aim));
    CHECK(!bf_relay_aim(p,(float[]){23,5,0},&s,aim));
    CHECK(bf_screen_rush(&s,9,2,0,0));
    int normal=0,pinned=0;
    for(int i=0;i<2048;i++){
        int a=bf_screen_rush(&s,i,0,0,0),b=bf_screen_rush(&s,i,0,1,1);
        CHECK(b>=a && b==bf_screen_rush(&s,i,0,1,1));
        normal+=a;pinned+=b;
    }
    CHECK(normal>850 && normal<1450 && pinned>1800 && pinned<2048);
    CHECK(!bf_open_rush(0,0,85,.15f,32,0) && bf_open_rush(0,.87f,85,.15f,32,350));
    CHECK(!bf_open_rush(0,.87f,45,.15f,32,0) && !bf_open_rush(0,.87f,85,.15f,8,0));
    CHECK(!bf_open_rush(0,.87f,85,.85f,32,0) && !bf_open_rush(0,.87f,85,.15f,32,900));
    zones[1]=(BFArea){{13,0,0},265,490,1,BF_FIRE};
    s=bf_screen_scan(zones,2,300,2,p,leg);
    CHECK(s.cloud && s.fire && !bf_screen_rush(&s,3,2,1,1) && !bf_relay_aim(p,leg,&s,aim));
    CHECK(!bf_screen_scan(zones,2,501,2,p,leg).fire);
    p[0]=12;
    CHECK(!bf_screen_scan(zones,2,300,2,p,leg).fire);
    CHECK(bf_screen_roll(2,.5f,0,1000,55)>0 && bf_screen_roll(5,1,0,1000,15)>0);
    CHECK(!bf_screen_roll(2,0,0,1000,0) && !bf_screen_roll(2,1,900,1000,0));
    CHECK(!bf_screen_roll(3,1,0,1000,0) && !bf_screen_roll(4,1,0,1000,0));
    CHECK(bf_screen_roll(0,1,0,1000,20)<1500 && !bf_screen_roll(0,1,0,1000,980));
    printf("Smoke decisions: cautious inside %d/2048, full push %d/2048, safety and relay tests passed.\n",normal,pinned);
    return 0;
}
