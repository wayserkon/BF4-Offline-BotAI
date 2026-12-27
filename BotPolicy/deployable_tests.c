/* Standalone host fixture. No installation, game or entity mutation. */
#include <stdio.h>
#include <string.h>
#include "response.h"
#include "countergear.h"
#define MAX_BOTS 3
#define OFF_SOLDIER_POS 0
#define OFF_SOLDIER_YAW 12
#define ACT_FIRE 7
static int tests;
#define CHECK(v) do{tests++;if(!(v)){fprintf(stderr,"deployable %d: %s\n",__LINE__,#v);return 1;}}while(0)
typedef struct {int team,squad,mobile;char *body;unsigned reported;float position[3],contact[3];} BPTeam;
typedef struct {int mode,nact,act[4],manual;char *enemy;unsigned swapAt,sideUntil,backUntil;} BotDrive;
typedef struct {int team,armor;unsigned recorded,until;float pos[3];} BPMarker;
typedef struct {int team;char *who;float pos[3];} BPWalker;
typedef struct {int state[3];float pos[3];} BPFlag;
static struct {unsigned frame;int botCount;char *bots[MAX_BOTS];} h;
static struct {unsigned serial;} nav,*g_nav=&nav;
static struct {unsigned hash[2];int val[2],n;} g_inject[MAX_BOTS];
static struct {unsigned until;char *life;int waiting;} bps_nodes[MAX_BOTS];
static BPMarker bp_marks[4];
static BPTeam bp_team[MAX_BOTS];
static BPWalker bp_walk[MAX_BOTS];
static BPFlag bp_flags[1];
static BotDrive dlist[MAX_BOTS];
static BPCGDrop bpcg_drops[3*MAX_BOTS];
static int bp_active=1,g_navBuilding,g_driveMask=1,bp_walk_count,bp_mark_count;
static int g_giveOn[3],g_reviving[3],g_boardUntil[3],g_gliding[3],g_nadeAt[3],g_prone[3],
           g_rocketVeh[3],g_repVeh[3],g_passive[3],g_hold[3];
static unsigned g_placeAt[3],g_placeHash[3],g_fightSoldierAt[3],bps_brace[3];
static char *g_gadgetSoldier[3];
static float actor[3][4],dy,raid;
static int rush,key=13,rounds=1,clear=1,water,road=1,off=1,calls,recorded,radio;
static int held=-1,g_ssK=-1,g_climbUntil[MAX_BOTS];
static int spentSlot,spentCalls;
static const char *kit="/u_ugs";
#define DRIVE(i) (&dlist[i])
#define H (&h)
#define player_team(pl) ((pl)?1:0)
#define player_soldier(pl) (pl)
#define player_vehicle(pl) NULL
#define is_rush_mode() rush
#define bp_since_hit(j) 300
#define bp_ff_off() off
static int bp_raid_goal(int i){return !i && raid>0?0:-1;}
#define bp_siege_push(i) .4f
static float bp_raid_drive(int i){return !i?raid:0;}
#define bp_strategy_goal(t,q) 0
#define bp_sector(p,d) 0
#define bf_giver(i) 1
#define bf_exiting(i) 0
#define bf_site(i,p) clear
#define bf_line_open(a,b) (isfinite((a)[1]+(b)[1]) && clear)
#define bps_clear_drop(body,p) clear
#define nav_is_water(...) water
#define nav_mask_nearest(nav,mask,x,z,r,q) ((q)[0]=(x),(q)[1]=dy,(q)[2]=(z),road)
#define safe_read(p,out,n) (memcpy(out,p,n)!=NULL)
#define sane_pos(p) isfinite((p)[0])
static void bot_log(const char *fmt,...){(void)fmt;}
static int kit_gadget_action(char *pl,const char *name){
    return !pl?0:!strcmp(kit,name)?key:!strcmp(name,"beacon") && radio?14:0;
}
static int bf_gadget_count(char *pl,int act){
    return !pl?-1:act==key?rounds:act==14 && radio?1:-1;
}
static int bc_ammo(char *pl,int *mag,int *reserve,int *slot){
    *mag=rounds;*reserve=0;*slot=held;return pl && held>=0;
}
static void bf_spent_gear(int i,char *so,int slot){
    if(i==0 && so==h.bots[i]){spentSlot=slot;spentCalls++;}
}
static void bpcg_place(int i,char *so,int kind,int act,int team){
    if(i==0 && so && act==key && team==1){calls++;recorded=kind;}
}
static unsigned bf_mix(unsigned seed){return seed&127u;}
static float bp_metres(const float *p,const float *q){
    return hypotf(hypotf(p[0]-q[0],p[2]-q[2]),p[1]-q[1]);
}
#include "deployable.inc"
static void reset(const char *name){
    kit=name;key=13;rounds=1;rush=water=calls=recorded=radio=0;held=-1;
    clear=off=road=1;dy=raid=0;spentSlot=spentCalls=0;nav.serial++;
    h.botCount=2;h.frame=900;
    memset(g_placeAt,0,sizeof g_placeAt);memset(bps_nodes,0,sizeof bps_nodes);
    memset(bpcg_drops,0,sizeof bpcg_drops);memset(g_inject,0,sizeof g_inject);
    memset(actor,0,sizeof actor);bp_walk_count=bp_mark_count=0;
    for(int j=0;j<2;j++){
        h.bots[j]=g_gadgetSoldier[j]=(char*)actor[j];
        bp_team[j]=(BPTeam){.team=1,.squad=1,.mobile=1,.body=h.bots[j],.position={j*8.f,0,0}};
        dlist[j]=(BotDrive){.mode=3};
    }
    bp_flags[0]=(BPFlag){.pos={0,0,19},.state={0,BP_CONTEST,0}};
}
int main(void){
    BPDScene s={.range=26,.drive=.7f,.facing=1,.squad=1};
    float base=bpd_chance(BPD_SENSOR,&s);
    s.walls=2;s.shield=1;
    CHECK(base>0 && bpd_chance(BPD_SENSOR,&s)>base);
    CHECK(bpd_chance(BPD_CLAY,&s)>0 && bpd_chance(BPD_MINE,&s)==0);
    s.facing=-1;
    CHECK(!bpd_chance(BPD_CLAY,&s));
    s.road=1;s.armor=1;
    CHECK(bpd_chance(BPD_MINE,&s)>0 && !bpd_chance(BPD_APS,&s));
    s.facing=1;s.nearby=3;s.crowd=4;
    CHECK(bpd_chance(BPD_APS,&s)>0 && !bpd_chance(BPD_SENSOR,&s));
    s.urgent=1;CHECK(!bpd_chance(BPD_APS,&s));
    s.urgent=s.crowd=0;s.drive=NAN;CHECK(!bpd_chance(BPD_CLAY,&s));
    CHECK(!bpd_slot(13,-1) && !bpd_slot(12,1) && bpd_slot(14,1));
    reset("/u_ugs");rush=1;bpd_tick();
    CHECK(!bpd_managed(0) && !g_placeAt[0] && bpd_release(0,h.bots[0]));
    rush=0;rounds=-1;bpd_tick();CHECK(bpd_managed(0) && !g_placeAt[0]);
    rounds=0;bpd_tick();CHECK(!g_placeAt[0]);
    rounds=1;water=1;bpd_tick();CHECK(!g_placeAt[0]);
    water=0;dlist[0].manual=1;bpd_tick();CHECK(!g_placeAt[0]);
    dlist[0].manual=0;bps_nodes[0].waiting=1;bpd_tick();CHECK(!g_placeAt[0]);
    bps_nodes[0].waiting=0;g_placeAt[0]=887;bpd_tick();CHECK(g_placeAt[0]==887 && !calls);
    g_placeAt[0]=0;radio=1;raid=.85f;bp_flags[0].state[1]=BP_HOSTILE;bpd_tick();CHECK(!calls);
    radio=0;bpd_tick();
    CHECK(calls==1 && recorded==BPCG_SENSOR && g_placeAt[0]==900 && g_placeHash[0]==0x33ebbc16u);
    CHECK(g_inject[0].n==1 && bps_brace[0]==972 && bpd_taken(1,0,actor[0]));
    CHECK(!bpd_taken(1,0,(float[]){1,4,1}) && !bpd_taken(2,0,actor[0]));
    h.frame=950;CHECK(bpd_release(0,h.bots[0]));
    rounds=0;dlist[0].nact=1;dlist[0].act[0]=ACT_FIRE;h.frame++;
    CHECK(!bpd_release(0,h.bots[0]) && !dlist[0].nact);
    bpcg_drops[0]=(BPCGDrop){.team=1,.kind=BPCG_SENSOR,.at=952};
    h.frame=1002;bpd_tick();CHECK(bpd_units[0].used[0]==1 && calls==1 && !bpd_units[0].pending);
    h.frame=1350;g_placeAt[0]=0;rounds=1;bpd_tick();CHECK(!g_placeAt[0]);
    CHECK(spentCalls==1 && spentSlot==2);
    reset("/u_claymore");key=14;off=0;bp_walk_count=1;
    bp_walk[0]=(BPWalker){.team=1,.who=h.bots[1],.pos={2,0,1}};
    bpd_tick();CHECK(!calls);off=1;bp_walk[0].pos[0]=0;bpd_tick();CHECK(!calls);
    bp_walk[0].pos[0]=2;bpd_tick();
    CHECK(calls==1 && recorded==BPCG_CLAYMORE && g_placeHash[0]==0x33ebbc17u);
    h.frame=950;clear=0;CHECK(!bpd_release(0,h.bots[0]));
    h.frame=1002;bpd_tick();CHECK(!bpd_units[0].used[1] && !bpd_taken(1,1,actor[0]));
    CHECK(!spentCalls);
    reset("/u_m15");bp_mark_count=1;
    bp_marks[0]=(BPMarker){.team=1,.armor=1,.recorded=866,.until=980,.pos={0,0,45}};
    dy=3;bpd_tick();CHECK(!g_placeAt[0]);dy=0;road=0;bpd_tick();CHECK(!g_placeAt[0]);
    road=1;bp_marks[0].until=880;bpd_tick();CHECK(!g_placeAt[0]);
    bp_marks[0].until=980;bpd_tick();CHECK(g_placeAt[0] && !calls);
    h.frame=950;CHECK(bpd_release(0,h.bots[0]));
    rounds=0;h.frame=1002;bpd_tick();CHECK(bpd_units[0].used[2]==1 && !calls);
    reset("/u_mp_aps");bpd_tick();CHECK(!g_placeAt[0]);
    dlist[1].enemy=h.bots[1];bpd_tick();CHECK(g_placeAt[0] && !calls);
    h.frame=950;key=14;CHECK(!bpd_release(0,h.bots[0]));
    reset("/u_mp_aps");key=14;held=5;dlist[1].enemy=h.bots[1];bpd_tick();
    h.frame=950;CHECK(bpd_release(0,h.bots[0]));
    rounds=0;h.frame=1002;bpd_tick();CHECK(!calls && spentCalls==1 && spentSlot==5);
    reset("/u_motionsensor");bpd_tick();CHECK(!bpd_managed(0) && !g_placeAt[0]);
    reset("/u_ugs");bp_team[1].reported=870;bp_team[1].contact[2]=8;bpd_tick();CHECK(!calls);
    h.frame=1125;bpd_tick();CHECK(calls==1);
    held=0;h.frame+=50;CHECK(!bpd_release(0,h.bots[0]) && !bpd_units[0].pressed);
    held=-1;h.frame+=4;CHECK(!bpd_release(0,h.bots[0]));
    held=2;h.frame+=4;CHECK(bpd_release(0,h.bots[0]) && bpd_units[0].pressed);
    reset("/u_claymore");held=1;bpd_tick();h.frame+=66;
    CHECK(!bpd_release(0,h.bots[0]) && bpd_units[0].veto==3);
    reset("/u_ugs");bpd_tick();bp_team[0].team=2;h.frame+=25;bpd_tick();
    h.frame+=25;CHECK(!bpd_release(0,h.bots[0]));
    /* A missed mailbox update must not hand the in-flight drop back to
       the unconditional stock fire branch, even if the policy recovers. */
    reset("/u_ugs");bpd_tick();h.frame=915;bp_active=0;bpd_tick();
    CHECK(!bpd_managed(0) && g_placeAt[0]==900 && !bpd_units[0].pressed);
    h.frame=950;CHECK(!bpd_release(0,h.bots[0]));
    bp_active=1;bpd_tick();h.frame=969;CHECK(!bpd_release(0,h.bots[0]));
    h.frame=970;bpd_tick();CHECK(!bpd_units[0].pending && g_placeAt[0]==900 && !spentCalls);
    /* Losing navigation while holding fire releases only our fire input. */
    reset("/u_claymore");bpd_tick();h.frame=950;CHECK(bpd_release(0,h.bots[0]));
    dlist[0].nact=1;dlist[0].act[0]=ACT_FIRE;nav.serial++;bpd_tick();
    CHECK(!dlist[0].nact && !bpd_release(0,h.bots[0]));
    h.frame=951;g_navBuilding=1;bpd_tick();CHECK(!bpd_release(0,h.bots[0]));
    g_placeAt[0]=901;CHECK(bpd_release(0,h.bots[0]));
    g_navBuilding=0;bpd_tick();CHECK(!bpd_units[0].pending);
    reset("/u_ugs");bpd_tick();h.frame=950;CHECK(bpd_release(0,h.bots[0]));
    dlist[0].manual=1;dlist[0].nact=1;dlist[0].act[0]=ACT_FIRE;nav.serial++;bpd_tick();
    CHECK(dlist[0].nact==1 && !bpd_release(0,h.bots[0]));
    printf("Deployable decisions, input and review: %d passed\n",tests);
    return 0;
}
