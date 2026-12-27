/* Exercise the live policy against a tiny mock host. No game files used. */
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define MAX_BOTS 4
#define VREG_MAX 6
#define VT_VEHICLE 42
#define EXE(x) (x)
#define OFF_SOLDIER_POS 0
#define OFF_SOLDIER_YAW 12
#define OFF_SOLDIER_PITCH 16
#define TURN_SIGN 1
#define PITCH_SIGN 1
#define PITCH_UP 1
typedef struct {
    int manual,enemy,nact,pistol,mode,sprint;
    unsigned reloadUntil,sideUntil,vaultUntil,jumpUntil,backUntil;
    float turn,strafe,fwd;
} BotDrive;
typedef struct { int waiting,action,team; char *life; unsigned at; int sq; } BPSBeacon;
static struct { unsigned frame; int botCount; char *bots[MAX_BOTS]; } host,*H=&host;
static struct { unsigned serial; } level,*g_nav=&level;
static BPSBeacon bps_nodes[MAX_BOTS];
static int g_navBuilding,bp_active=1,g_brain=1;
static int g_inCover[MAX_BOTS],g_giveOn[MAX_BOTS],g_reviving[MAX_BOTS],g_rocketVeh[MAX_BOTS];
static int g_boardUntil[MAX_BOTS],g_nadeAt[MAX_BOTS],g_gliding[MAX_BOTS],g_hideVeh[MAX_BOTS];
static int g_repVeh[MAX_BOTS],g_passive[MAX_BOTS],g_pitchCmdOn[MAX_BOTS];
static unsigned g_placeAt[MAX_BOTS],g_fightSoldierAt[MAX_BOTS];
static float g_pitchCmd[MAX_BOTS];
static struct { int n; } g_inject[MAX_BOTS];
static char *g_vscanOut[VREG_MAX];
static int stock=1,smoke,ffOff,scans,clear=1,barrel=1,magazine=30;
static float soldiers[MAX_BOTS][5],location[3]={10,0,10};
static char vehicle[64],copy[64],data[640],path[80]="Gameplay/Gadgets/RadioBeacon/RadioBeacon_Projectile";
static int team[MAX_BOTS]={1,2,2,1};
static uint64_t rd64(const char *q){uint64_t n;memcpy(&n,q,8);return n;}
static void set64(char *q,uint64_t n){memcpy(q,&n,8);}
static int safe_read(const char *p,void *v,size_t len){memcpy(v,p,len);return 1;}
static float bp_metres(const float *a,const float *b){
    return hypotf(hypotf(a[0]-b[0],a[2]-b[2]),a[1]-b[1]);
}
static int player_team(char *pl){
    for(int i=0;i<MAX_BOTS;i++)if(pl==H->bots[i])return team[i];
    return 0;
}
static int bf_primary(char *pl,int *m,int *r){(void)pl;*m=magazine;*r=40;return 1;}
static int nav_snap(void *grid,float x,float y,float z,float *p){
    (void)grid;p[0]=x;p[1]=y;p[2]=z;return clear;
}
static int vehicle_pos(char *v,float *p){(void)v;memcpy(p,location,12);return 1;}
static void bot_log(const char *fmt,...){(void)fmt;}
#define sane_pos(p) (isfinite((p)[0]+(p)[1]+(p)[2]))
#define is_rush_mode() 0
#define player_soldier(p) (p)
#define player_vehicle(p) 0
static int bf_gadget_count(char *pl,int act){(void)pl;(void)act;return stock;}
#define bp_angle(x) (x)
#define bf_eye_height(so) 1.6f
static int bf_smoked(const float *eye,const float *q){(void)eye;(void)q;return smoke;}
#define bf_line_open(eye,q) (clear && sane_pos(eye) && sane_pos(q))
#define bf_floor_link(a,b) (clear && sane_pos(a) && sane_pos(b))
#define bf_barrel(eye,yaw,pitch,r) barrel
#define player_ammo(pl,m,r) bf_primary(pl,m,r)
#define vehicle_health_frac(v) 1.f
#define bf_exiting(i) 0
#define bp_since_hit(i) 200
/* Exercise the shared friendly-fire check and both actual callers. */
#define BF_FIELD 1
#include "field.h"
typedef struct {int team,squad,mobile,front;unsigned reported;float contact[3],position[3];} BPTeam;
typedef struct {int team,armor;unsigned until,recorded;float pos[3];} BPMarker;
typedef struct {char *player;int removed,team;unsigned at;float pos[3];} Downed;
static BPTeam bp_team[MAX_BOTS];
static BPMarker bp_events[64];
static Downed g_downed[64];
static BotDrive drive[MAX_BOTS];
static uint64_t caster=1;
#define RVA_RAYCASTER ((const char *)&caster)
#define DRIVE(i) (&drive[i])
#define player_squad(p) 1
#define BOT_CLASS(i) 1
#define bf_record_use(i,kind,p) ((void)0)
static int bp_ff_off(void){return ffOff;}
static int all_players(char **v,int capacity){
    assert(capacity>=H->botCount);scans++;
    memcpy(v,H->bots,H->botCount*sizeof(*v));return H->botCount;
}
#include "intel.inc"
#include "countergear.inc"

static void advance(unsigned f){H->frame=f;bpcg_tick();}
static BotDrive walking(void){return (BotDrive){.mode=3,.fwd=1,.sprint=1};}
static void begin(void){
    for(int i=0;i<MAX_BOTS;i++){
        H->bots[i]=(char *)soldiers[i];
        soldiers[i][0]=i==2?14:10;soldiers[i][2]=i==0?10:2;
        soldiers[i][4]=atan2f(.19f-1.6f,8);
    }
    H->botCount=MAX_BOTS;
    set64(vehicle,VT_VEHICLE);set64(vehicle+0x30,(uintptr_t)data);set64(data+0x130,(uintptr_t)path);
    memcpy(copy,vehicle,sizeof copy);g_vscanOut[0]=vehicle;g_vscanOut[1]=copy;
    level.serial++;advance(180);
    stock=1;g_placeAt[0]=180;
    bps_nodes[0]=(BPSBeacon){1,13,1,H->bots[0],180,3};
    advance(180);
}
static int prefire(void){
    BotDrive d=walking();
    bf_info[1]=(BFIntel){.life=H->bots[1],.team=2,.at=H->frame-16,.source=BF_EYE,
        .expire=H->frame+10,.point={10,.19f,10}};
    return bf_pressure(1,&d);
}
static void check_fire_lane(void){
    begin();advance(255);
    bf_sound(1,H->bots[1],soldiers[1],0,8);
    assert(bf_info[1].source==BF_EAR);
    soldiers[2][0]=10.9f;soldiers[2][2]=6;
    ffOff=0;assert(!prefire());
    ffOff=-1;assert(!prefire()); /* an unknown state must never opt in */
    ffOff=1;assert(prefire());
    soldiers[2][0]=10.3f;assert(!prefire()); /* in the shot */
    soldiers[2][0]=10.55f;soldiers[2][2]=3;assert(!prefire()); /* near muzzle */
    soldiers[2][2]=6;assert(prefire()); /* same spacing, farther away */
    soldiers[2][0]=NAN;assert(!prefire());
    soldiers[2][0]=10.9f;
    clear=0;assert(!prefire());clear=1;
    barrel=0;assert(!prefire());barrel=1;
    magazine=3;assert(!prefire());magazine=30;
    ffOff=0;bf_info[1]=(BFIntel){0};
}
int main(void){
    check_fire_lane();
    assert(!bpcg_type("Gameplay/Gadgets/RadioBeacon/RadioBeacon_Projectile_Physics"));
    assert(!bpcg_type("Gameplay/Gadgets/Claymore/Claymore_projectile"));
    assert(bpcg_type("Gameplay/Gadgets/T-UGS/T-UGS_Vehicle")==BPCG_SENSOR);
    BPCGDrop a[]={{1,3,10,{10,0,10},0},{2,3,9,{10,0,10},0}};
    assert(bpcg_owner(a,2,3,location,20)<0);
    a[1].p[1]=3;
    assert(bpcg_owner(a,2,3,location,20)==0);
    assert(bpcg_owner(a,2,3,location,6000)<0);
    assert(!bpcg_visible(0,a,location,8,0) && !bpcg_visible(1,a,location,8,0));
    assert(!bpcg_visible(2,a,location,8,2) && !bpcg_visible(2,a,location,30,0));
    assert(!bpcg_aligned(BPCG_CLAYMORE,8,0,0) && !bpcg_aligned(BPCG_BEACON,8,.2f,0));

    begin();advance(282); /* unchanged inventory, entity alone cannot identify a team */
    bpcg_scan(1);advance(286);assert(!bpcg_live);
    assert(!bp_live_beacon(1,3,location));
    begin();stock=0;team[0]=2;advance(234);team[0]=1;bpcg_scan(1);advance(235);
    assert(!bpcg_live); /* no evidence transfers across team switches */
    begin();stock=0;H->bots[0]=(char *)soldiers[1];advance(234);
    H->bots[0]=(char *)soldiers[0];bpcg_scan(1);advance(235);assert(!bpcg_live);
    begin();bpcg_scan(1);stock=0;advance(234);bpcg_scan(1);advance(235);
    assert(!bpcg_live); /* entity existed before the drop */
    begin();stock=0;advance(234);bpcg_scan(2);advance(235);
    assert(!bpcg_live); /* two entities for one drop */
    begin();stock=0;advance(234);bpcg_scan(1);advance(235);
    for(unsigned f=1400;f<=6200;f+=1200){advance(f);bpcg_scan(1);assert(bpcg_live);}
    advance(8001);assert(!bpcg_live); /* missed scans stop renewals */
    begin();stock=0;advance(234);bpcg_scan(1);advance(235);
    bpcg_scan(2);advance(236);assert(!bpcg_live); /* later ambiguity also retires it */
    begin();stock=0;advance(234);bpcg_scan(1);advance(235);
    assert(bpcg_live==1);
    assert(bp_live_beacon(1,3,location));
    assert(!bp_live_beacon(1,1,location) && !bp_live_beacon(2,3,location));
    assert(!bp_live_beacon(1,3,(float[]){10,3,10}));
    assert(!bp_live_beacon(1,3,(float[]){10,0,29}));
    level.serial++;assert(!bp_live_beacon(1,3,location));level.serial--;
    bps_nodes[0].sq=2;
    assert(bp_live_beacon(1,3,location) && !bp_live_beacon(1,2,location));
    location[2]+=2;assert(!bp_live_beacon(1,3,location));location[2]-=2;
    BotDrive d=walking();
    ffOff=1;advance(245);assert(!bpcg_drive(3,&d)); /* same team */
    advance(255);smoke=1;assert(!bpcg_drive(1,&d));smoke=0;
    clear=0;assert(!bpcg_drive(1,&d));clear=1;
    d.enemy=1;assert(!bpcg_drive(1,&d));d.enemy=0;
    ffOff=0;
    soldiers[2][0]=10.9f;soldiers[2][2]=6;
    assert(!bpcg_drive(1,&d));
    ffOff=1;
    soldiers[2][0]=10.3f;assert(!bpcg_drive(1,&d));
    soldiers[1][3]=.02f; /* both rays still tested in the one scan */
    soldiers[2][0]=9.56f;assert(!bpcg_drive(1,&d)); /* target ray */
    soldiers[2][0]=10.50f;assert(!bpcg_drive(1,&d)); /* actual shot */
    soldiers[1][3]=0;
    soldiers[2][0]=10.9f;
    magazine=2;assert(!bpcg_drive(1,&d));magazine=30;
    scans=0;
    assert(bpcg_drive(1,&d) && !d.sprint && !d.nact);
    assert(scans==1); /* first sight and aligned shot use one roster */
    advance(263);assert(!bpcg_drive(2,&d)); /* claimed by the first bot */
    soldiers[2][0]=10;assert(!bpcg_drive(1,&d));soldiers[2][0]=14;
    assert(!bpcg_aim[1].until);
    advance(300);assert(!bpcg_aim[1].shot);
    advance(411);d=walking();barrel=0;assert(!bpcg_drive(1,&d));barrel=1;
    location[2]+=3;advance(433);assert(!bpcg_live);location[2]-=3;
    ffOff=0;

    begin();bps_nodes[0].waiting=0;
    bpcg_place(0,H->bots[0],BPCG_CLAYMORE,13,1);
    stock=0;advance(234);advance(255);d=walking();
    assert(!bpcg_drive(1,&d) && d.strafe!=0 && !d.sprint && !d.nact);
    advance(360);assert(!bpcg_live);

    begin();bps_nodes[0].waiting=0;
    strcpy(path,"Gameplay/Gadgets/T-UGS/T-UGS_Vehicle");
    bpcg_place(0,H->bots[0],BPCG_SENSOR,14,1);
    stock=0;advance(234);bpcg_scan(1);advance(255);
    d=walking();soldiers[1][4]=.2f;
    assert(!bpcg_drive(1,&d) && g_pitchCmdOn[1]); /* turns before shooting */
    soldiers[1][4]=atan2f(.19f-1.6f,8);advance(256);assert(bpcg_drive(1,&d));
    strcpy(path,"Gameplay/Vehicles/Unrelated");advance(257);
    assert(!bpcg_drive(1,&d)); /* stale entity, even at the exact same spot */
    level.serial++;advance(258);assert(!bpcg_live && !bpcg_aim[1].shot);
    puts("Countergear: inventory, ownership, revalidation, fire gates and mine avoidance passed.");
    return 0;
}
