/* Tiny fixtures for dispatch, delivery and changes of player life. */
#define main team_tests
#include "team_tests.c"
#undef main
#include "field.h"
#define ORD_NEED_AMMO 3
#define IN_QUICK_GADGET1 11
#define IN_THROW_GADGET2 16
#define IN_PRIMARY 17
static struct {int walking,bot,act;char who[24];unsigned at;}g_give[8];
static struct {int n;unsigned hash[1];float val[1];}g_inject[8];
static unsigned g_hitAt[8];
static int bf_capacity[8]={0,90};
static float g_driveTy[8];
#define bot_index(pl) ((pl)==host.bots[0]?-1:1)
static char *bf_patient[8],*client;
static int obstacle,stock=8,radio;
static int ray_hit(float *a,float *b,float *p,float *n){return obstacle;}
static int bot_say(int i,int type){return ++radio;}
static int bf_primary(char *pl,int *m,int *r){*m=5;*r=stock;return 1;}
#define bp_can_supply(i) (!g_giveOn[i] && !g_reviving[i] && !drive[i].enemy)
static int rockets=4,action=13,sidearm=4;
static int bf_stock(char *body,int k,int *m,int *r){
    if(!body || rockets<0)return 0;
    *m=0;*r=k==5?rockets:k==1?sidearm:4;return 1;
}
#define gear_entry(pl,patterns) action
#include "stores.h"
static char *find_player_by_name(const char *name){return client;}
#include "relief.inc"
#define ORD_NEED_MEDIC 1
#define player_name(p,b,n) snprintf(b,n,"fixture")
#define bf_signal(t,k,p) ((void)0)
static int g_ordN;
static struct{char *from; unsigned type;char *to;} g_ord[8];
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
    stock=70;CHECK(bf_continue(0)==-7);
    action=14;rockets=-1;CHECK(!bf_low_rocket(1));
    rockets=0;CHECK(bf_low_rocket(1) && bf_continue(0)==1 && !bf_carrier(client,2));
    bf_observe(1,1);CHECK(bf_watch[1][1].entry==5 && !bf_watch[1][1].before);
    host.frame=1604;stock=80;bf_check_gain(1,client);CHECK(bf_watch[1][1].until);
    rockets=1;bf_check_gain(1,client);CHECK(!bf_watch[1][1].until && !bf_low_rocket(1));
    bf_vehicle_seen[1]=1600;CHECK(bf_low_rocket(1));
    action=13;stock=80;rockets=0;
    CHECK(!bf_missing_gear(1,client));
    bf_spent_gear(1,client,5);
    CHECK(bf_missing_gear(1,client)==5 && !bf_missing_gear(1,host.bots[2]));
    bf_observe(1,1);CHECK(bf_watch[1][1].entry==5 && bf_watch[1][1].before==0);
    rockets=-1;CHECK(!bf_missing_gear(1,client));
    rockets=1;CHECK(!bf_missing_gear(1,client));bf_check_gain(1,client);
    CHECK(!bf_watch[1][1].until);
    sidearm=2;bf_spent_gear(1,client,1);
    host.frame+=2340;rockets=0;bf_spent_gear(1,client,5);
    CHECK(bf_missing_gear(1,client)==1);
    host.frame+=61;CHECK(bf_missing_gear(1,client)==5);
    host.frame+=2340;CHECK(!bf_missing_gear(1,client));
    rockets=1;sidearm=4;
    action=13;stock=8;host.frame=1600;bf_recent[1][1]=0;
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
    /* The first native Q listener is busy and cannot supply. Do not
       reserve the ticket for that listener or exhaust the event queue. */
    for(int j=0;j<28;j++)bf_native_order(host.bots[0],host.bots[1+(j+2)%5],ORD_NEED_AMMO);
    CHECK(g_ordN==1 && !g_ord[0].to && g_ord[0].type==ORD_NEED_AMMO);
    bf_native_order(host.bots[0],host.bots[3],ORD_NEED_MEDIC);
    CHECK(g_ordN==2 && !g_ord[1].to && g_ord[1].type==ORD_NEED_MEDIC);
    bf_native_order(host.bots[0],host.bots[4],8);
    CHECK(g_ordN==3 && g_ord[2].to==host.bots[4]);
    bf_native_order(host.bots[2],host.bots[1],ORD_NEED_AMMO);
    CHECK(g_ordN==4 && g_ord[3].from==host.bots[2]);
    g_ordN=1;
    bf_priority();CHECK(!bf_ticket[1].only && bf_ticket[1].tries==1 && g_giveOn[1] && !g_giveOn[2]);
    g_ordN=0;g_giveOn[1]=0;host.frame+=31;
    bf_priority();CHECK(bf_ticket[1].tries==2 && g_giveOn[2]);
    bf_priority_done(2);CHECK(!bf_ticket[1].since);
    BFTicket hint=bf_ticket[1];hint.watch=0;
    CHECK(bf_wants_location(&hint,host.frame+1320));
    CHECK(!bf_wants_location(&hint,host.frame+1500));
    hint.located=1;CHECK(!bf_wants_location(&hint,host.frame+1320));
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
    host.frame+=30;bf_priority();CHECK(!bf_ticket[1].watch && !bf_ticket[1].since &&
                                      !bf_wants_location(&bf_ticket[1],host.frame));
    host.frame+=270;bf_priority();CHECK(!g_giveOn[1] && !g_giveOn[2]);
    host.frame=4500;client=host.bots[0];
    actors[1][0]=5;actors[1][2]=7;actors[1][1]=1.25f;
    CHECK(bf_in_zone(actors[0],actors[1]));
    actors[1][1]=1.26f;CHECK(!bf_in_zone(actors[0],actors[1]));
    actors[1][1]=NAN;CHECK(!bf_in_zone(actors[0],actors[1]));
    actors[1][1]=0;actors[1][0]=5.01f;CHECK(!bf_in_zone(actors[0],actors[1]));
    actors[1][0]=5;g_ordN=1;
    bf_patient[0]=host.bots[0];bf_need[0][1]=host.frame;
    drive[0]=(BotDrive){.mode=3,.fwd=1,.sprint=1};
    g_giveOn[1]=1;bf_jobs[1]=(BFJob){client,client,host.bots[1],1,host.frame,host.frame,10.f};
    CHECK(!bf_rendezvous(0,actors[0]) && drive[0].sprint && drive[0].fwd==1 && drive[0].mode==3);
    g_giveOn[1]=0;bf_need[0][1]=0;
    drive[1]=(BotDrive){.mode=3,.sprint=1,.fwd=1,.tx=32,.tz=18,.strafe=.2f};
    g_driveTy[1]=4;bf_priority();CHECK(g_giveOn[1]);
    drive[1].jumpUntil=host.frame+2;bf_delivery_tick();
    CHECK(g_giveOn[1] && !g_inject[1].n);
    host.frame+=2;
    bf_delivery_tick();
    CHECK(!g_giveOn[1] && drive[1].mode==3 && drive[1].sprint && drive[1].fwd==1 &&
          drive[1].strafe==.2f && !drive[1].aimOn && drive[1].tx==32 && g_driveTy[1]==4);
    CHECK(g_inject[1].n==1 && g_inject[1].hash[0]==IN_QUICK_GADGET1);
    host.frame+=25;bf_delivery_tick();CHECK(!g_inject[1].n);
    bf_press(1,IN_THROW_GADGET2);host.frame+=40;bf_delivery_tick();
    CHECK(g_inject[1].n && g_inject[1].hash[0]==IN_PRIMARY);
    host.frame+=18;bf_delivery_tick();CHECK(!g_inject[1].n);
    bf_press(1,IN_THROW_GADGET2);host.frame+=42;g_inject[1].hash[0]=777;
    bf_delivery_tick();CHECK(g_inject[1].n && g_inject[1].hash[0]==777);
    bf_press(1,IN_THROW_GADGET2);host.bots[1]=host.bots[4];bf_delivery_tick();
    CHECK(!g_inject[1].n && !bf_pulse[1].key);
    /* Remote teammate on a different floor. The long approach must
       keep normal combat control. Never drop through the ceiling. */
    host.bots[1]=(char*)actors[1];host.frame=7000;g_ordN=1;
    bf_ticket[1]=(BFTicket){0};g_ord[0].to=host.bots[1];
    actors[1][1]=8;actors[1][2]=82;actors[1][0]=0;
    bf_priority();g_ordN=0;
    CHECK(bf_ticket[1].only==host.bots[1] && bf_ticket[1].since && !g_giveOn[1] && bf_ammo_run[1].until>host.frame);
    CHECK(bf_supply_route(1,host.bots[1],&drive[1],actors[1]));
    CHECK(drive[1].mode==3 && drive[1].tz==actors[0][2] && g_driveTy[1]==actors[0][1]);
    drive[1].enemy=client;
    CHECK(!bf_supply_route(1,host.bots[1],&drive[1],actors[1]));
    drive[1].enemy=NULL;host.frame+=78;
    CHECK(!bf_supply_route(1,host.bots[1],&drive[1],actors[1]));
    host.frame+=700;actors[1][2]=19;bf_priority();
    CHECK(g_giveOn[1] && bf_ammo_run[1].until==0);
    actors[1][2]=4;bf_delivery_tick();
    CHECK(g_giveOn[1] && !g_inject[1].n);
    actors[1][1]=0;obstacle=1;bf_delivery_tick();
    CHECK(g_giveOn[1] && !g_inject[1].n);
    obstacle=0;bf_delivery_tick();
    CHECK(!g_giveOn[1] && g_inject[1].n && bf_ticket[1].watch);
    CHECK(!bf_wants_location(&bf_ticket[1],host.frame));
    printf("Supply simulation: %d passed\n",tests);
    return 0;
}
