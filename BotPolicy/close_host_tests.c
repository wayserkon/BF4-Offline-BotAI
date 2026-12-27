/* Run the same action controller as fight_tick, with a simulated input
   buffer. The observed weapon slot is independent of the requested slot. */
#include <stdio.h>
#include "close_arms.h"
enum { MAX_BOTS=2, ACT_FIRE=5, ACT_RELOAD=8, ACT_KNIFE=11, IN_PRIMARY=1, IN_SECONDARY=2,
       OFF_SOLDIER_YAW=0, BP_RECON=3 };
typedef struct {
    int manual,pistol,fireFrames,nact,act[1],sprint;
    unsigned swapAt,reloadUntil,jumpUntil;
    char *enemy;
} BotDrive;
typedef struct {float distance,facing;int visible,kit,recent_attacker;} BPView;
typedef struct {int team,armor;unsigned until,recorded;} BPMarker;
static struct {unsigned frame;int botCount;char *bots[MAX_BOTS];} host,*H=&host;
static struct {int n,hash[1],val[1];} g_inject[MAX_BOTS];
static int bp_active=1,bpg_trial=0,g_nav=1,g_driveMask=1,g_navBuilding,bp_mark_count;
static BPMarker bp_marks[1];
static int g_passive[2],g_ssK=-1,g_reviving[2],g_giveOn[2],g_placeAt[2],g_nadeAt[2],
    g_rocketVeh[2],g_repVeh[2],g_gliding[2],g_boardUntil[2],g_climbUntil[2],bp_bots[2],
    g_primaryDry[2],g_prone[2],g_inCover[2];
static unsigned g_fightStart[2],g_fightSoldierAt[2];
static int slot,mag[]={0,8},reserve[]={0,8},spent,clear=1,friendNear,wet;
static BotDrive drive[2];
#define DRIVE(i) (&drive[i])
#define BOT_CLASS(i) (i)
#define is_rush_mode() 0
#define bp_siege_level(t) 0.f
#define OFF_SOLDIER_POS 0
#define bp_water_weapon(g,p) ((void)(p),wet)
#define player_team(p) 1
#define player_soldier(p) (p)
#define player_vehicle(p) 0
#define kit_gadget_action(p,s) 0
#define bot_log(...) ((void)0)
#define bp_reset(p) (*(p)=0)
#define bf_spent_gear(i,s,k) (spent++)
#define bf_target_height(e) 1.f
#define soldier_health(p) 100
#define bp_since_hit(i) 150
#define bf_line_open(a,b) (clear && (a)[1]>(b)[1])
#define bf_friend(i,a,b,p,t) friendNear
#define safe_read(p,q,n) (memcpy(q,p,n)!=NULL)
static int bf_stock(char *so,int k,int *m,int *r){
    if(!so || (unsigned)k>1)return 0;
    *m=mag[k];*r=reserve[k];return 1;
}
static int bc_ammo(char *pl,int *m,int *r,int *s){
    *s=slot;return bf_stock(pl,slot,m,r);
}
#include "close_arms.inc"
static int checks;
#define CHECK(x) do{checks++;if(!(x)){fprintf(stderr,"close controller %d: %s\n",__LINE__,#x);return 1;}}while(0)
int main(void){
    char life[16];float yaw=0,me[]={0,0,0},eye[]={0,1.5f,0},ep[]={0,0,1};
    char *so=life,*enemy=(char *)&yaw;
    BotDrive *d=DRIVE(0);BCHands *b=bc_hands;
    H->bots[0]=so;d->enemy=enemy;H->frame=600;
    BPView v={.distance=9,.facing=1,.visible=1};
#define CHOOSE() bc_decide(0,so,d,enemy,me,eye,ep,&v,slot,mag[slot],reserve[slot])
#define TICK(f) (H->frame=(f),bc_pending(0,so,d))
    CHECK(!bc_gear_variant(0,0,2) && !bc_pending(0,so,d));
    CHECK(CHOOSE() && b->pending && !d->pistol && g_inject[0].hash[0]==IN_SECONDARY);
    CHECK(TICK(616) && !g_inject[0].n && !d->pistol);
    slot=-1;
    CHECK(TICK(620) && !d->pistol && b->pending);
    CHECK(TICK(660) && !b->pending && !d->pistol);
    slot=0;H->frame=800;
    CHECK(CHOOSE());slot=1;
    CHECK(TICK(820) && d->pistol && b->watch && !b->pending);
    mag[1]--;
    CHECK(!TICK(822) && spent==1 && !b->watch);
    d->enemy=NULL;H->frame=900;
    CHECK(bc_idle(0,so,d) && !b->pending && g_primaryDry[0]);
    mag[1]=0;
    CHECK(bc_idle(0,so,d) && d->nact && d->act[0]==ACT_RELOAD);
    d->nact=0;reserve[0]=12;H->frame=1100;
    CHECK(bc_idle(0,so,d) && b->pending && d->pistol);
    slot=0;
    CHECK(TICK(1120) && !d->pistol && d->nact && d->act[0]==ACT_RELOAD);
    d->nact=0;reserve[0]=reserve[1]=0;d->enemy=enemy;H->frame=1400;
    CHECK(CHOOSE() && !b->pending && b->dry);
    H->frame++;
    CHECK(CHOOSE() && !b->pending && !d->nact);
    v.distance=1;clear=0;H->frame=1500;
    CHECK(CHOOSE() && !d->nact);
    clear=1;friendNear=1;H->frame=1550;
    CHECK(CHOOSE() && !d->nact);
    friendNear=0;H->frame=1600;
    CHECK(CHOOSE() && d->nact && d->act[0]==ACT_KNIFE);
    CHECK(TICK(1605) && !d->nact && !g_inject[0].n);
    CHECK(TICK(1637) && b->pending && g_inject[0].hash[0]==IN_PRIMARY);
    g_reviving[0]=1;
    CHECK(!TICK(1638) && !g_inject[0].n && !b->pending);
    g_reviving[0]=0;bc_select(0,d,b,1);
    d->manual=1;g_inject[0].hash[0]=88;
    CHECK(!TICK(1639) && !b->pending && g_inject[0].n==1);
    d->manual=0;bc_select(0,d,b,1);so=life+1;H->bots[0]=so;
    CHECK(!TICK(1640) && !b->pending && !g_inject[0].n && !b->enemy);
    CHECK(!bc_restored(0,so,130));H->frame+=6;
    CHECK(bc_restored(0,so,136));
    bc_select(0,d,b,1);bp_active=0;
    CHECK(!TICK(1647) && !b->pending && !g_inject[0].n);
    bp_active=wet=1;slot=d->pistol=1;d->enemy=NULL;mag[0]=31;mag[1]=7;
    H->frame=1800;
    CHECK(bc_idle(0,so,d) && !b->pending);
    wet=0;H->frame=1830;
    CHECK(bc_idle(0,so,d) && !b->pending);
    H->frame=1920;CHECK(bc_idle(0,so,d) && b->pending);
    CHECK(TICK(1980) && d->pistol && !b->pending);
    H->frame=2220;CHECK(bc_idle(0,so,d) && !b->pending);
    slot=0;H->frame=2250;CHECK(bc_idle(0,so,d) && !d->pistol && !b->blocked);
    printf("Close weapon controller: %d checks passed\n",checks);
    return 0;
}
