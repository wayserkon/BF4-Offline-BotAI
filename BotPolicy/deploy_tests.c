/* Exercise the same one-slot dispatcher as the server without engine data. */
#include "tempo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MAX_BOTS=64, OFF_PLAYER_SPAWN_TIMER=0 };
static struct {unsigned frame;int botCount;char *bots[MAX_BOTS];} world;
#define H (&world)
typedef struct {float timer; int slot,alive,down,team,squad,anchor,deny;} Player;
static Player players[MAX_BOTS];
static unsigned g_mateSpawnAt[MAX_BOTS],g_removingAt;
static char *g_removingPl;
static int calls,last,via,checks;
static char *player_soldier(char *p){return ((Player*)p)->alive?p:NULL;}
static int player_team(char *p){return ((Player*)p)->team;}
static int player_squad(char *p){return ((Player*)p)->squad;}
static int squad_spawn_mate(int i){return players[i].anchor;}
static int bot_wait_revive(char *p){return ((Player*)p)->down;}
static int safe_read(const void *p,void *out,int n){memcpy(out,p,n);return 1;}
#define bot_log(...) ((void)0)
static void cmd_spawnfull(const char *args){
    calls++;
    last=-1;via=-1;
    sscanf(args,"%d @%d",&last,&via);
    if(last<0 || last>=world.botCount)abort();
    if(!players[last].deny)players[last].alive=1;
}
#include "deploy_host.inc"
#define EXPECT(v) do{checks++;if(!(v)){fprintf(stderr,"Deployment line %d: %s\n",__LINE__,#v);return 1;}}while(0)
int main(void){
    BPRaidPool raid={0},weak={0},far={0};
    bp_raid_offer(&raid,2,0,25,0);
    bp_raid_offer(&raid,2,NAN,25,0);
    bp_raid_offer(&raid,2,1,NAN,0);
    bp_raid_offer(&raid,2,1,1e6f,0);
    bp_raid_offer(&raid,2,1,-3,0);
    EXPECT(!raid.sum && bp_raid_pick(&raid,4,25,0)==4);
    bp_raid_offer(&raid,2,1,50,65535);
    bp_raid_offer(&weak,2,.5f,50,0);
    bp_raid_offer(&far,2,1,280,0);
    EXPECT(bp_raid_pick(&raid,-1,25,0)==-1);
    EXPECT(bp_raid_pick(&raid,4,bp_return_cost(25,12,0,1,40),0)==4);
    EXPECT(bp_raid_pick(&raid,4,25,65535)==4);
    int forward=0,nearby=0,distant=0;
    for(unsigned roll=0;roll<65536;roll++){
        forward+=bp_raid_pick(&raid,4,25,roll)==2;
        nearby+=bp_raid_pick(&weak,4,25,roll)==2;
        distant+=bp_raid_pick(&far,4,25,roll)==2;
    }
    EXPECT(forward>58000 && forward<60000 && nearby>29000 && nearby<30000);
    EXPECT(distant>0 && distant<nearby);
    /* At equal distance, half the drive means a quarter of the weight. */
    BPRaidPool pool=raid;
    bp_raid_offer(&pool,5,.5f,50,14000);
    EXPECT(pool.slot==2);
    pool=raid;bp_raid_offer(&pool,5,.5f,50,12000);
    EXPECT(pool.slot==5 && bp_raid_pick(&pool,4,25,0)==5);
    world.botCount=6;
    for(int i=0;i<6;i++){
        world.bots[i]=(char*)&players[i];
        players[i]=(Player){.slot=i,.team=1+i%2,.squad=1+i/2,.anchor=-1};
    }
    players[0].deny=1;
    players[1].timer=2;
    players[2].down=1;
    g_removingPl=world.bots[3];g_removingAt=1900;
    world.frame=2000;bp_deploy_one();EXPECT(calls==1 && last==0);
    world.frame+=20;bp_deploy_one();EXPECT(calls==2 && last==4);
    world.frame+=20;bp_deploy_one();EXPECT(calls==3 && last==5);
    EXPECT(!players[1].alive && !players[2].alive && !players[3].alive);
    players[1].timer=0;players[0].deny=0;
    world.frame+=20;bp_deploy_one();EXPECT(last==0 && players[0].alive);
    world.frame+=20;bp_deploy_one();EXPECT(last==1 && players[1].alive);
    players[2].down=0;players[2].anchor=4;
    world.frame+=20;bp_deploy_one();EXPECT(last==2 && via==4 && g_mateSpawnAt[4]==world.frame);
    EXPECT(!players[3].alive);
    g_removingPl=NULL;players[3].anchor=5;players[3].deny=1;
    world.frame+=20;bp_deploy_one();EXPECT(!players[3].alive && !g_mateSpawnAt[5]);
    int old=calls;
    world.frame+=20;bp_deploy_one();EXPECT(calls==old);
    players[3].deny=0;
    world.frame+=20;bp_deploy_one();EXPECT(players[3].alive && g_mateSpawnAt[5]==world.frame);
    world.botCount=2;players[0].alive=0;
    world.frame+=20;bp_deploy_one();EXPECT(players[0].alive);
    world.botCount=0;old=calls;bp_deploy_one();EXPECT(calls==old);
    printf("Deployment dispatcher: %d passed\n",checks);
    return 0;
}
