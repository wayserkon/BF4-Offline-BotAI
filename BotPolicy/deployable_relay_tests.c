/* Test the real dispatcher with simulated engine acknowledgements. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tempo.h"
#include "deployable.h"
#define BF_COMPOSITION_H
enum {MAX_BOTS=3, OFF_PLAYER_SPAWN_TIMER=0, OFF_SOLDIER_POS=0};
typedef struct {float timer; int alive,team,sq,vehicle,pilot; float pos[3];} Player;
static Player player[MAX_BOTS];
static struct {unsigned frame;int botCount;char *bots[MAX_BOTS];} world;
static struct {int manual;} drive[MAX_BOTS];
static struct {unsigned serial;} nav,*g_nav=&nav;
#define H (&world)
#define DRIVE(i) (drive+(i))
#define bot_log(...) ((void)0)
static unsigned bp_spawned[MAX_BOTS],g_mateSpawnAt[MAX_BOTS],g_removingAt;
static char *g_removingPl,*g_flag[1];
static int g_navBuilding,g_flagN=1,owner,selected,denied,commandCount,lifts;
static float flag[3],roleIntent,mateIntent,defaultIntent;
static float bp_relay_offer(int i);
static char *player_soldier(char *pl){
    Player *p=(Player *)pl;
    return p->alive?(char *)p->pos:NULL;
}
static int player_team(char *pl){return ((Player *)pl)->team;}
static int player_squad(char *pl){return ((Player *)pl)->sq;}
static int player_vehicle(char *pl){return ((Player *)pl)->vehicle;}
static int is_pilot_bot(int i){return player[i].pilot;}
static int bot_wait_revive(char *pl){return !pl;}
static int safe_read(const void *p,void *out,int n){memcpy(out,p,n);return 1;}
static int sane_pos(const float *p){return isfinite(p[0]+p[1]+p[2]);}
static float bp_foothold(int team,const float *p){return team==1 && p[0]>=45?.8f:0;}
static int flag_pos(int k,float *pos){memcpy(pos,flag,12);return k==0;}
static int flag_ours(int k,int team){return !k && team==owner;}
static int squad_spawn_mate(int i){return i?-1:selected;}
static void bf_choose_role(int i,int team,int sq){
    if(team!=1 || sq!=2)abort();
    roleIntent=bp_relay_offer(i);
}
static void bf_check_role(int i,int team){if(i || team!=1)abort();}
static void bp_take_lift(int i,int mate){
    if(i || mate>1 || bp_relay_offer(i))abort();
    lifts++;
}
static void cmd_spawnfull(const char *args){
    int i=-1,m=-1;
    sscanf(args,"%d @%d",&i,&m);
    if(i || m>1)abort();
    commandCount++;
    if(m>=0){
        mateIntent=bp_relay_offer(i);
        if(denied)return;
    }else defaultIntent=bp_relay_offer(i);
    player[i].alive=1;
    bp_spawned[i]=world.frame;
}
#include "deploy_host.inc"

static void setup(int mate){
    bp_relay_reset();world.frame+=2500;nav.serial++;
    owner=1;g_flag[0]=(char *)flag;flag[0]=100;flag[1]=6;
    world.botCount=2;
    for(int i=0;i<2;i++){
        world.bots[i]=(char *)(player+i);
        player[i]=(Player){.team=1,.sq=2,.alive=i,.pos={102,6,0}};
        drive[i].manual=0;
    }
    selected=mate;denied=commandCount=lifts=0;
    roleIntent=mateIntent=defaultIntent=-1;
}
static int checks;
#define CHECK(x) do{checks++;if(!(x)){fprintf(stderr,"Relay line %d: %s\n",__LINE__,#x);return 1;}}while(0)
int main(void){
    setup(1);bp_deploy_one();
    CHECK(commandCount==1 && lifts==1 && roleIntent==.8f && mateIntent==.8f && !bp_relay_offer(0));
    CHECK(bp_relay(0)==.8f && !bp_rear_spawn(1,flag));
    player[0].sq=3;CHECK(!bp_relay(0));
    player[0].sq=2;player[0].vehicle=1;CHECK(!bp_relay(0));
    player[0].vehicle=0;world.frame+=720;CHECK(!bp_relay(0));

    setup(1);denied=1;bp_deploy_one();
    CHECK(commandCount==2 && mateIntent>0 && !defaultIntent && !bp_rear_spawn(1,flag) && !bp_relay(0));
    setup(1);player[0].pos[0]+=20;bp_deploy_one();
    CHECK(!bp_relay(0) && !bp_rear_spawn(1,flag));
    setup(1);drive[0].manual=1;bp_deploy_one();CHECK(!roleIntent && !bp_relay(0));
    setup(1);player[1].pilot=1;bp_deploy_one();CHECK(!roleIntent && !bp_relay(0));
    setup(1);player[0].timer=2;bp_deploy_one();CHECK(!commandCount && !lifts);

    setup(-1);bp_deploy_one();
    CHECK(!roleIntent && !defaultIntent && bp_rear_spawn(1,flag) && !bp_rear_spawn(2,flag));
    CHECK(!bp_rear_spawn(1,(float[]){100,10,0}) && !bp_rear_spawn(1,(float[]){111,6,0}));
    owner=2;CHECK(!bp_rear_spawn(1,flag));owner=1;CHECK(!bp_rear_spawn(1,flag));
    setup(-1);bp_deploy_one();world.frame+=1200;CHECK(!bp_rear_spawn(1,flag));
    setup(-1);bp_deploy_one();nav.serial++;CHECK(!bp_rear_spawn(1,flag) && !bp_relay(0));
    setup(-1);bp_deploy_one();bp_relay_reset();CHECK(!bp_rear_spawn(1,flag) && !bp_relay(0));
    setup(-1);owner=2;bp_deploy_one();CHECK(!bp_rear_spawn(1,flag));
    setup(-1);flag[0]=player[0].pos[0]=10;bp_deploy_one();CHECK(!bp_rear_spawn(1,flag));
    setup(-1);player[0].pos[0]=131;bp_deploy_one();CHECK(!bp_rear_spawn(1,flag));
    setup(-1);player[0].pos[1]+=3;bp_deploy_one();CHECK(!bp_rear_spawn(1,flag));
    printf("Rear deployment: %d passed\n",checks);
    return 0;
}
