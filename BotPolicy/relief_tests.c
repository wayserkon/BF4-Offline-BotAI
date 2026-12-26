/* Tiny fixtures for dispatch, delivery and changes of player life. */
#define main team_tests
#include "team_tests.c"
#undef main
#include "field.h"
#define ORD_NEED_AMMO 3
#define IN_QUICK_GADGET1 11
#define IN_THROW_GADGET2 16
static struct {int walking,bot,act;char who[24];unsigned at;}g_give[8];
static struct {int n,hash[1];}g_inject[8];
static unsigned g_hitAt[8];
static int bf_capacity[8]={0,90};
static float g_driveTy[8];
#define bot_index(pl) 1
static char *bf_patient[8],*client;
static int obstacle,stock=8,radio;
static int ray_hit(float *a,float *b,float *p,float *n){return obstacle;}
static int bot_say(int i,int type){return ++radio;}
static int bf_primary(char *pl,int *m,int *r){*m=5;*r=stock;return 1;}
#define bp_can_supply(i) (!g_giveOn[i] && !g_reviving[i] && !drive[i].enemy)
#define gear_entry(pl,patterns) 13
static char *find_player_by_name(const char *name){return client;}
#include "relief.inc"
#undef bot_index
#define bot_index(pl) ((pl)==host.bots[0]?-1:1)
#define ORD_NEED_MEDIC 1
#define player_name(p,b,n) snprintf(b,n,"fixture")
#define bf_signal(t,k,p) ((void)0)
static int g_ordN;
static struct{char *from; int type;} g_ord[8];
#include "priority.inc"
int main(void){
    host.frame=1600;host.botCount=6;
    CHECK(!bf_depleted(13,13) && bf_depleted(5,13) && !bf_depleted(6,13));
    CHECK(!bf_depleted(0,0) && bf_depleted(96,240) && !bf_depleted(97,240));
    for(int i=0;i<6;i++)host.bots[i]=(char*)actors[i];
    bf_patient[1]=client=host.bots[1];actors[1][2]=3.f;
    g_giveOn[0]=g_give[0].walking=1;
    bf_jobs[0]=(BFJob){client,client,host.bots[0],1,1600,1600,1e6f};
    CHECK(bf_continue(0)==1 && bf_claimed(client,1));
    obstacle=1;CHECK(bf_continue(0)==-10);obstacle=0;
    actors[1][1]=2;CHECK(bf_continue(0)==-9);actors[1][1]=0;
    g_hitAt[0]=1599;CHECK(bf_continue(0)==-3);g_hitAt[0]=0;
    stock=70;CHECK(bf_continue(0)==-7);stock=8;
    client=host.bots[2];CHECK(bf_continue(0)==-1);client=host.bots[1];
    host.frame+=180;CHECK(bf_continue(0)==-6);
    bf_end_give(0);CHECK(!bf_claimed(client,1));
    bf_observe(1,1);CHECK(bf_watch[1][1].before==13);
    bf_observe(1,2);CHECK(bf_watch[1][2].before==90);
    bf_request(1,client,3);bf_request(1,client,3);CHECK(radio==1);
    stock=12;host.frame=1799;bf_check_gain(1,client);
    CHECK(!bf_watch[1][1].until && !bf_need[1][1] && bf_watch[1][2].until);
    bf_observe(1,1);bf_check_gain(1,host.bots[3]);CHECK(!bf_watch[1][1].until && !bf_watch[1][2].until);
    host.frame=3000;
    actors[0][2]=2.f;actors[1][2]=5.f;actors[2][2]=7.f;
    g_reviving[3]=1;drive[4].enemy=client;g_giveOn[5]=1;
    g_ordN=5;for(int j=0;j<5;j++){g_ord[j].from=host.bots[0];g_ord[j].type=3;}
    bf_priority();CHECK(bf_ticket[1].tries==1 && g_giveOn[1] && !g_giveOn[2]);
    g_ordN=0;g_giveOn[1]=0;host.frame+=31;
    bf_priority();CHECK(bf_ticket[1].tries==2 && g_giveOn[2]);
    bf_priority_done(2);CHECK(!bf_ticket[1].since);
    g_giveOn[2]=0;g_ordN=1;host.frame+=15;
    bf_priority();CHECK(!bf_ticket[1].since && !g_giveOn[1]);
    g_giveOn[1]=g_give[1].walking=1;actors[3][2]=18.f;
    bf_jobs[1]=(BFJob){host.bots[3],host.bots[3],host.bots[1],1,host.frame,host.frame,13.f};
    CHECK(bf_redirect(1,1));
    actors[3][2]=6.f;CHECK(!bf_redirect(1,1));
    actors[3][2]=18.f;drive[1].enemy=client;CHECK(!bf_redirect(1,1));
    drive[1].enemy=NULL;actors[2][2]=28.f;host.frame+=200;
    bf_priority();CHECK(bf_jobs[1].client==host.bots[0] && bf_ticket[1].tries==1);
    g_ordN=0;bf_priority_done(1);g_giveOn[1]=0;
    host.frame=3525;bf_priority();
    CHECK(bf_ticket[1].retried && g_giveOn[2] && !g_giveOn[1]);
    bf_priority_done(2);g_giveOn[2]=0;stock+=30;
    host.frame+=30;bf_priority();CHECK(!bf_ticket[1].watch && !bf_ticket[1].since);
    host.frame+=270;bf_priority();CHECK(!g_giveOn[1] && !g_giveOn[2]);
    printf("Supply simulation: %d passed\n",tests);
    return 0;
}
