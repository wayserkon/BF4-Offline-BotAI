/* Exercise the actual paddle controller with simulated observations. */
#include <stdio.h>
#include <string.h>
#include "medic.h"
#include "bearing.h"
#define MAX_BOTS 3
#define DOWNED_WINDOW_FRAMES 600u
#define TURN_SIGN 1
#define OFF_SOLDIER_POS 0
#define OFF_SOLDIER_YAW 12
#define OFF_PLAYER_SPAWN_TIMER 0
enum { ACT_FIRE=1,ACT_RELOAD,ACT_CROUCH,ACT_GADGET1,ACT_GADGET2,IN_GADGET1,IN_GADGET2,IN_PRIMARY };
typedef struct {int mode,manual,on,act[5],nact,aimOn,sprint;unsigned jumpStart,jumpUntil,vaultUntil,sideUntil,swapAt;
    float yaw,turn,strafe,fwd,tx,tz;char *enemy,aimAt[2];} BotDrive;
typedef struct {int team,medic,removed;char *player,*helper;float pos[3];unsigned released,at;} Downed;
static float actors[3][4]={{0,0,0,0},{0,0,9,0},{0,0,12,0}};
static struct {unsigned frame;char *bots[3];} world,*H=&world;
static BotDrive drives[3];
#define DRIVE(i) (&drives[i])
static unsigned g_revStep[3],g_revAt[3],bp_charge_frames[3];
static int g_reviving[3],g_gliding[3],g_inCover[3],bp_nav_turn[3],g_aimPtOn[3];
static Downed *g_revTarget[3];
static float g_aimPt[3][3],g_stopNear[3];
static struct {unsigned jumped,jump_at;} bp_hand[3];
static struct {int hash[2],val[2],n;} g_inject[3];
static int wall,smoke,count,exits,stops;
#define GetTickCount() 5000u
#define bp_arc(a,b,c,d,e,f) ((d)-(e))
#define bot_log(...) ((void)0)
static int bot_index(char *p){return p==H->bots[0]?0:p==H->bots[1]?1:2;}
static int player_team(char *p){return 1+(bot_index(p)>0);}
static char *player_soldier(char *p){return p;}
static int player_vehicle(char *p){return 0;}
static int safe_read(char *p,void *out,int n){memcpy(out,p,n);return 1;}
static int all_players(char **out,int n){memcpy(out,H->bots,sizeof H->bots);return count;}
static int can_see(const float *a,const float *b,float d){return !wall;}
static int bf_smoked(const float *a,const float *b){return smoke;}
static int ray_hit(const float *a,const float *b,float *p,void *unused){
    if(p)memcpy(p,b,12);
    return wall || b[1]<a[1]-1;
}
static int kit_gadget_action(char *p,const char *s){return ACT_GADGET2;}
static void bp_stop_screen(int);
static void end_revive(int i,const char *reason){stops++;g_reviving[i]=0;}
#include "medic_host.inc"
static void bp_stop_screen(int i){bp_screening[i]=0;drives[i].manual=0;}
static void bp_exit_rescue(int i,char *p,const float *pos){exits++;}
static int total;
#define CHECK(a) do{total++;if(!(a)){fprintf(stderr,"rescue line %d: %s\n",__LINE__,#a);return 1;}}while(0)
int main(void){
    for(int i=0;i<3;i++)H->bots[i]=(char *)actors[i];
    H->frame=100;count=2;
    Downed e={.team=1,.player=H->bots[2],.medic=1,.pos={0,0,2.6f},.at=100};
    BPRescue run={0};float *me=actors[0];
    drives[1].act[0]=ACT_RELOAD;drives[1].nact=1;
    CHECK(bp_rescue_lane(0,me,&e,&run)&BP_RELOAD_GAP);
    count=3;
    CHECK(bp_rescue_lane(0,me,&e,&run)&BP_EXPOSED);
    smoke=1;
    CHECK(bp_rescue_lane(0,me,&e,&run)==(BP_CLEAR|BP_SCREEN));
    smoke=0;count=2;drives[1].act[0]=ACT_FIRE;
    CHECK(bp_rescue_lane(0,me,&e,&run)&BP_EXPOSED);
    drives[0].manual=1;g_reviving[0]=1;g_revTarget[0]=&e;
    drives[0].mode=1;
    for(int sign=-1;sign<=1;sign+=2){
        e.pos[0]=sign*1.5f;
        CHECK(bp_walk_to_body(0,drives,me,0) && sign*drives[0].strafe<0);
    }
    e.pos[0]=0;drives[0]=(BotDrive){.manual=1};
    bp_rescue[0].style=BP_PLAYER;bp_rescue_path[0]=(BPRescueProgress){2.6f,100};
    bp_screening[0]=100;bp_screen_until[0]=265;
    bp_paddles(0,drives,H->bots[0],&e,me);
    CHECK(!g_revStep[0] && !stops);
    for(H->frame=145;H->frame<210 && !e.released;H->frame++){
        if(H->frame==148)e.pos[2]=3.35f;
        if(H->frame==152)e.pos[2]=2.6f;
        if(H->frame==166)e.pos[2]=.9f;
        bp_paddles(0,drives,H->bots[0],&e,me);
        if(H->frame==145)CHECK(drives[0].manual && drives[0].mode && g_revStep[0]==1);
        if(H->frame==149)CHECK(!stops && !drives[0].aimOn && drives[0].mode);
        for(int k=0;k<drives[0].nact;k++)if(drives[0].act[k]==ACT_FIRE)bp_charge_frames[0]++;
        if(e.released)break;
    }
    CHECK(bp_charge_frames[0]==6 && e.released==183 && exits==1 && stops==1);
    bp_rescue_drive(0,drives);CHECK(!g_inject[0].n);
    H->frame+=3;bp_rescue_drive(0,drives);
    CHECK(g_inject[0].n && g_inject[0].hash[0]==IN_PRIMARY);
    wall=1;e.released=0;g_reviving[0]=1;g_revStep[0]=0;
    bp_paddles(0,drives,H->bots[0],&e,me);
    CHECK(!e.released && stops==2 && exits==1);
    wall=0;e.pos[1]=1.8f;g_reviving[0]=1;
    bp_paddles(0,drives,H->bots[0],&e,me);
    CHECK(!e.released && stops==3);
    printf("Rescue controller: %d passed\n",total);return 0;
}
