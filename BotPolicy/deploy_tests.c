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
#define BF_FIELD 1
static uint64_t level_id=1;
static uint64_t current_level(void){return level_id;}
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
    float recent=bp_return_cost(25,12,0,1,299);
    float later=bp_return_cost(25,12,0,1,738);
    EXPECT(recent<0 && later>0 && later<25 && bp_return_cost(25,12,0,1,900)==25);
    EXPECT(bp_raid_chance(&raid,4,recent)==0 && bp_raid_chance(&raid,4,later)>0);
    EXPECT(bp_return_cost(1e6f,1,0,1,650)==1e6f);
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
    /* A five-person squad. Cursor points at two fresh casualties. The
       older casualty can use the survivor now, the fourth still awaits
       revive. A round-robin pass would spend both opportunities on denials. */
    world.botCount=5;
    for(int i=0;i<5;i++)players[i]=(Player){.team=1,.squad=1,.alive=1,.anchor=-1};
    world.frame+=20;bp_deploy_one();
    players[3].alive=players[4].alive=0;
    players[3].timer=1;players[4].down=1;
    old=calls;
    for(int t=0;t<20;t++){world.frame+=20;bp_deploy_one();}
    EXPECT(calls==old);
    players[1].alive=players[2].alive=0;
    players[1].deny=players[2].deny=1;
    players[3].timer=0;players[3].anchor=0;
    world.frame+=20;bp_deploy_one();
    EXPECT(calls==old+1 && last==3 && via==0 && players[3].alive && !players[4].alive);
    players[4].down=0;
    world.frame+=20;bp_deploy_one();EXPECT(last==4 && players[4].alive);
    world.frame+=20;bp_deploy_one();EXPECT(calls==old+3 && last==1);
    /* Persistent denials must not starve a newly eligible soldier. */
    world.botCount=12;
    for(int i=0;i<12;i++){
        world.bots[i]=(char*)&players[i];
        players[i]=(Player){.team=1,.squad=1+i/5,.alive=1,.anchor=-1};
    }
    world.frame+=20;bp_deploy_one();
    for(int i=0;i<11;i++){players[i].alive=0;players[i].deny=1;}
    for(int t=0;t<64;t++){world.frame+=20;bp_deploy_one();}
    players[11].alive=0;
    for(int t=0;t<24 && !players[11].alive;t++){world.frame+=20;bp_deploy_one();}
    EXPECT(players[11].alive);
    BPRetry swapped={0};
    bp_presence(&swapped,1,50,1);bp_result(&swapped,70,0);
    bp_presence(&swapped,2,90,0);
    EXPECT(!swapped.deployed && !swapped.failures && !bp_queue_age(&swapped,90,12));
    bp_result(&swapped,110,0);
    bp_presence(&swapped,2,7,0);
    EXPECT(!swapped.failures && !bp_queue_age(&swapped,7,12));
    BPDeployWindow w={0};
    bp_window_tick(&w,1500);
    bp_window_success(&w,&swapped,1500);
    EXPECT(!w.n);
    BPRetry oldlife={.deployed=1,.last_body=780,.failures=2,.failed_at=1340};
    BPRetry fresh={.deployed=1,.last_body=900,.failures=1,.failed_at=1110};
    for(int k=0;k<4;k++)bp_window_success(&w,&oldlife,1500+20*k);
    EXPECT(bp_queue_priority(&oldlife,&w,1500,64)<bp_queue_priority(&fresh,&w,1500,64));
    bp_window_success(&w,&oldlife,1580);
    EXPECT(w.earliest==720 && bp_queue_priority(&oldlife,&w,1500,64)>bp_queue_priority(&fresh,&w,1500,64));
    EXPECT(!bp_eligible(&oldlife,1,1500,1));
    oldlife=(BPRetry){.deployed=1,.last_body=780,.failures=3,.failed_at=1500};
    EXPECT(bp_queue_priority(&oldlife,&w,1620,64)==bp_queue_age(&oldlife,1620,64));
    for(int k=0;k<16;k++)bp_window_success(&w,&oldlife,1680);
    EXPECT(w.earliest==900);
    bp_window_success(&w,&fresh,1200);
    EXPECT(w.earliest==300);
    bp_window_tick(&w,20);EXPECT(!w.n && !w.earliest);
    /* Same roster objects, increasing frames and a new level. First wave
       must stagger again. Mid-round respawns are not a first wave. */
    world.botCount=2;
    for(int i=0;i<2;i++)players[i]=(Player){.team=1,.squad=1,.alive=1,.anchor=-1};
    world.frame+=20;bp_deploy_one();
    players[0].alive=players[1].alive=0;
    level_id++;old=calls;
    world.frame+=20;bp_deploy_one();EXPECT(calls==old+1 && last==0);
    world.frame+=20;bp_deploy_one();EXPECT(calls==old+1 && !players[1].alive);
    world.frame+=140;bp_deploy_one();EXPECT(calls==old+2 && last==1);
    players[0].alive=0;world.frame+=20;bp_deploy_one();EXPECT(calls==old+3 && last==0);
    players[0].alive=players[1].alive=0;
    world.frame=30;bp_deploy_one();EXPECT(calls==old+4 && last==0);
    world.frame+=20;bp_deploy_one();EXPECT(calls==old+4 && !players[1].alive);
    world.botCount=0;old=calls;bp_deploy_one();EXPECT(calls==old);
    printf("Deployment dispatcher: %d passed\n",checks);
    return 0;
}
