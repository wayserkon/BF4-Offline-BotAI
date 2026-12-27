/* Exercise the adapted fight_tick in a small world with two teams.
   Test-only types and callbacks. No game files, network or process access. */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "engagement.h"
#include "handling.h"

enum { MAX_BOTS=1, OFF_SOLDIER_POS=0, OFF_SOLDIER_YAW=12, OFF_SOLDIER_PITCH=16,
       ACT_FIRE=1, ACT_RELOAD, IN_PRIMARY, IN_SECONDARY, VK_LIGHT_FWD, VK_BOAT_FWD };
typedef uint32_t DWORD;
typedef struct {
    int nact,act[2],manual,mode,on,aimOn,pistol,sprint;
    unsigned seenAt,swapAt,reloadUntil,fireFrames,burstAt,jumpStart,jumpUntil;
    float tx,tz,fwd,strafe;
    char *enemy,aimAt[64];
} BotDrive;
static BotDrive drive;
static BPHandling bp_hand[MAX_BOTS];
static BPAim bp_aim[MAX_BOTS];
#include "gaze.h"
static BPGaze bp_gaze[MAX_BOTS];
static int pose_value;
#define rd32(address) pose_value
#define BULLET_SPEED 600.f
#define BULLET_GRAVITY 15.f
static struct { int front; } bp_team[MAX_BOTS];
static unsigned sightings;
#define bp_report(i,p) (++sightings)
static int g_reviving[1],g_prone[1],g_inCover[1],g_nadeAt[1],g_placeAt[1],g_rocketVeh[1];
static const BPGun *test_gun;
#define bp_carried(i,p,s,k) test_gun
static struct {char *bots[1]; int botCount; unsigned frame;} world;
static struct {unsigned hash[1],n; float val[1];} g_inject[1];
static unsigned g_passive[1],g_climbUntil[1],g_fightSoldierAt[1],g_smMode[1],g_giveOn[1],
    g_hold[1],g_fightEndAt[1],g_fightStart[1],g_noFoeSince[1],g_fightClimbed[1],g_fightCrouch[1],g_primaryDry[1];
static float g_climbSpot[1][3],g_stopNear[1],self[5],other[5];
static char *g_fightSoldier[1],*g_lastFoe[1],g_hunt[1][24];
static int g_ssK=-1,role,clear_path,other_team;
static DWORD clock_ms;
#define H (&world)
#define DRIVE(i) (&drive)
#define BOT_CLASS(i) role
#define GetTickCount() clock_ms
#define player_soldier(p) ((char *)(p))
#define safe_read(src,dst,n) (memcpy(dst,src,n)!=NULL)
#define player_vehicle(p) NULL
#define player_team(p) ((p)==(char*)self?1:other_team)
#define bot_log(...) ((void)0)
#define bot_spot(...) ((void)0)
#define player_name(p,n,s) "target"
#define is_pilot_bot(i) 0
#define vehicle_kind(p) 0
#define vehicle_pos(p,v) 0
#define can_see(...) clear_path
#define player_ammo(...) 0
#define bot_index(p) (-1)
#define plan_budget_left() 0
#define perf_now_ms() 0
#define vantage_find(...) 0
#define plan_spent(...) ((void)0)
#define wrap_pi(x) (x)
#define _stricmp strcmp
static int all_players(char **a,int n) { (void)n; a[0]=(char*)other;return 1; }

#include "tick_only.inc"

static int count;
#define TEST(x) do {count++; if(!(x)){fprintf(stderr,"test failed: %s at %d\n",#x,__LINE__);return 1;}}while(0)
static void start(float metres) {
    drive=(BotDrive){0};
    world.botCount=1; world.bots[0]=(char*)self; world.frame=900;
    clock_ms=15000;
    role=BP_RIFLE; other_team=2; clear_path=1; other[2]=metres;
    self[4]=atan2f(-.4f,metres);
    g_fightSoldier[0]=(char*)self; g_fightSoldierAt[0]=1;
    g_fightEndAt[0]=0; g_lastFoe[0]=NULL;
    bp_owner[0]=bp_threat[0]=NULL;
    bp_reset(&bp_bots[0]);
    bp_hand[0]=(BPHandling){0};bp_gaze[0]=(BPGaze){0}; test_gun=NULL;
}
static int step(void) {
    fight_tick(); world.frame++; clock_ms+=16;
    return drive.nact && drive.act[0]==ACT_FIRE;
}
static int trigger(int ticks) {
    for(int t=0;t<ticks;t++)if(step())return t;
    return -1;
}
int main(void) {
    start(20); int t=trigger(60);
    TEST(t>=14 && t<=21);
    clear_path=0; TEST(!step() && !drive.enemy);
    clear_path=1; TEST(trigger(10)<0);
    TEST(trigger(50)>=0);
    other[2]=140; TEST(!step() && !drive.enemy);
    start(100); TEST(trigger(150)<0);
    drive.enemy=(char*)other; drive.seenAt=world.frame;
    TEST(!step() && !drive.enemy);
    bp_owner[0]=(char*)self; bp_threat[0]=(char*)other; bp_hit_time[0]=clock_ms;
    TEST(trigger(55)>=0);
    clock_ms=bp_hit_time[0]+3000; TEST(!step() && !drive.enemy);
    start(100); bp_owner[0]=(char*)self; bp_threat[0]=(char*)self; bp_hit_time[0]=clock_ms;
    TEST(trigger(70)<0);
    start(45); role=BP_RECON; TEST(trigger(55)>=0);
    drive.pistol=1; TEST(!step() && !drive.enemy);
    start(15); other_team=1; TEST(trigger(60)<0);
    start(12); TEST(trigger(50)>=0);
    other_team=1; TEST(!step());
    start(20); clear_path=0; TEST(trigger(90)<0);
    start(20); role=BP_SUPPORT; TEST(trigger(55)>=0);
    drive.reloadUntil=world.frame+150; TEST(!step() && drive.act[0]==ACT_RELOAD);
    /* An unopposed top-up must release the input before another task
       inspects nact, including on a frame reserved for placement. */
    start(20);clear_path=0;drive.mode=3;drive.reloadUntil=world.frame+2;
    TEST(!step() && drive.nact==1 && drive.act[0]==ACT_RELOAD);
    TEST(!step() && drive.nact==1);
    g_placeAt[0]=1;
    TEST(!step() && drive.nact==0);
    drive.nact=1;drive.act[0]=ACT_RELOAD;drive.manual=1;
    TEST(!step() && drive.nact==1);
    drive.manual=0;drive.nact=2;drive.act[1]=IN_PRIMARY;
    TEST(!step() && drive.nact==2 && drive.act[1]==IN_PRIMARY);
    drive.nact=1;drive.act[0]=IN_PRIMARY;
    TEST(!step() && drive.nact==1);
    g_placeAt[0]=0;
    start(35);test_gun=bp_lookup("U_SPAS12"); TEST(trigger(90)<0);
    test_gun=bp_lookup("U_M200"); TEST(trigger(90)>=0);
    test_gun=bp_lookup("U_P90"); other[2]=60; TEST(!step());
    start(18);bp_team[0].front=1;drive.mode=3;
    TEST(!step() && !drive.sprint && drive.fwd>0);
    TEST(trigger(55)>=0 && !drive.sprint);
    TEST(sightings>0);sightings=0;
    start(18);clear_path=0;
    TEST(trigger(60)<0 && !sightings);
    start(16);g_inCover[0]=1;TEST(trigger(60)<0);g_inCover[0]=0;
    start(16);g_nadeAt[0]=1;TEST(trigger(60)<0);g_nadeAt[0]=0;
    start(16);g_rocketVeh[0]=1;TEST(trigger(60)<0);g_rocketVeh[0]=0;
    start(16);g_placeAt[0]=1;TEST(trigger(60)<0);g_placeAt[0]=0;
    start(6);pose_value=2;self[4]=atan2f(-1.25f,6);
    TEST(trigger(25)>=0 && bp_aim[0].pitch<-.16f);pose_value=0;
    start(10);self[3]=.85f;
    int swung=-1;
    for(int n=0;n<40;n++){
        if(step()){swung=n;break;}
        float e=bp_angle(bp_aim[0].yaw-self[3]);
        BPGaze *s=bp_gaze;
        self[3]+=5.f*.016f*bpg_motor(bpg_w,e,0,s->vx,s->tx,s->speed,s->range,5);
    }
    TEST(swung>=10 && swung<32);
    /* Vertical-only offsets must withhold the trigger when the reticle is
       level. Drive the same pitch motor as aim_tick, then check both signs. */
    for(int sign=-1;sign<=1;sign+=2){
        start(10);self[3]=self[4]=0;other[1]=sign*6.f;
        TEST(trigger(40)<0 && bp_aim[0].pitch*sign>.4f);
        int fired=0;
        for(int n=0;n<60;n++){
            BPGaze *s=bp_gaze;
            float ey=bp_angle(bp_aim[0].yaw-self[3]),ep=bp_aim[0].pitch-self[4];
            self[3]+=5.f/60*bpg_motor(bpg_w,ey,ep,s->vx,s->tx,s->speed,s->range,5);
            self[4]+=12.f/60*bpg_motor(bpg_w,ep,ey,s->vy,s->ty,s->speed,s->range,12);
            if(step()){fired=1;break;}
        }
        TEST(fired && self[4]*sign>.34f);
    }
    printf("Adapted fight_tick: %d scenarios passed\n",count);
    return 0;
}
