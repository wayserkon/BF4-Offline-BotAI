/* Reuse the squad fixture and exercise the real prefire handler. */
#define main team_tests
#define bf_line_open team_line_open
#include "team_tests.c"
#undef bf_line_open
#undef main
#include "field.h"
static int g_brain=1,g_hideVeh[8],g_repVeh[8],g_passive[8],g_pitchCmdOn[8];
static unsigned g_fightSoldierAt[8];
static float g_pitchCmd[8];
static struct {int n;}g_inject[8];
typedef struct {char *player;unsigned at;float pos[3];int removed,team;}Downed;
static Downed g_downed[64];
static uint64_t caster=1;
#define RVA_RAYCASTER ((char*)&caster)
#define PITCH_UP 1.f
#define PITCH_SIGN 1.f
#define TURN_SIGN -1.f
static int smoke,wall,mag=30,orders;
static int bf_smoked(const float *a,const float *b){return smoke;}
static int g_rayMask=8,g_rayFlags=0x14;
static int ray_hit(const float *a,const float *b,float *x,float *n){
    if(wall==3)return g_rayMask==0xffff && g_rayFlags==0x34 && a[2]<.12f && b[2]>.12f;
    if(wall==4)return b[2]>11.8f;
    if(wall==5)return a[1]<1.5f && b[2]>5.f;
    return wall==1 || (wall==2 && b[0]<=.3f);
}
static int bf_primary(char *pl,int *m,int *r){*m=mag;*r=60;return 1;}
static void bf_record_use(int i,int type,const float *p){orders++;}
#define BF_FIELD 1
#define OFF_SOLDIER_POSE 0
#include "shot_check.inc"
#include "intel.inc"
int main(void){
    float a[]={0,1.6f,0},target[]={0,1.6f,12};
    wall=3;CHECK(!bf_line_open(a,target) && g_rayMask==8 && g_rayFlags==0x14);
    wall=4;CHECK(!bf_line_open(a,target) && !bf_barrel(a,0,0,12));
    wall=5;CHECK(bf_line_open(a,target) && !bf_barrel(a,0,0,12));
    wall=0;CHECK(bf_barrel(a,0,0,12) && !bf_barrel(a,NAN,0,12));
    host.frame=1600;host.botCount=6;
    for(int i=0;i<7;i++){
        host.bots[i]=(char*)actors[i];actors[i][0]=i?20.f:0.f;
    }
    float eye[]={0,1.6f,0},p[]={0,0,12},r;int fog;
    char *so=host.bots[0];
    bf_note(0,so,1,p,1598,BF_EYE);
    BFIntel *b=bf_info;
    CHECK(!bf_edge(b,eye,0,&fog,&r));
    wall=1;CHECK(!bf_edge(b,eye,0,&fog,&r));
    wall=2;CHECK(bf_edge(b,eye,0,&fog,&r) && b->point[0]>.3f);
    wall=0;smoke=1;CHECK(bf_edge(b,eye,0,&fog,&r) && fog);
    caster=0;CHECK(!bf_edge(b,eye,0,&fog,&r));caster=1;
    smoke=0;bf_sound(0,so,eye,1.f,7);
    CHECK(b->source==BF_EYE);
    b->expire=1620;b->ready=1600;b->action=1;
    b->point[0]=0;b->point[1]=1.6f;b->point[2]=12;
    CHECK(bf_pressure(0,drive) && orders==1 && !drive[0].enemy && !drive[0].nact);
    actors[1][0]=0;actors[1][2]=6;
    CHECK(!bf_pressure(0,drive) && !b->expire);
    actors[1][0]=20;
    b->expire=1620;mag=1;CHECK(!bf_pressure(0,drive));mag=30;
    b->expire=1620;wall=1;CHECK(!bf_pressure(0,drive));wall=0;
    b->expire=1620;g_reviving[0]=1;CHECK(!bf_pressure(0,drive));g_reviving[0]=0;
    b->expire=1620;drive[0].enemy=host.bots[6];CHECK(!bf_pressure(0,drive));drive[0].enemy=NULL;
    b->expire=1620;b->at=1200;CHECK(!bf_pressure(0,drive));
    bf_sound(0,so,eye,0,7);CHECK(b->source==BF_EAR && b->pos[2]==6);
    bf_owner(0,host.bots[2],1);CHECK(!b->at && !b->expire);
    /* The rule holds on this old ping. Refreshing the marker during
       the original window must not turn it into repeated trials. */
    bp_active=0;smoke=1;host.frame=1920;
    bf_note(0,so,1,p,1854,BF_RADAR);
    CHECK(!bf_pressure(0,drive) && b->previous==1854 && !b->expire);
    host.frame=1952;bp_active=1;
    bf_note(0,so,1,p,1943,BF_RADAR);
    CHECK(!bf_pressure(0,drive) && b->previous==1854 && b->at==1943);
    host.frame=1968;
    CHECK(!bf_pressure(0,drive) && b->previous==1943);
    bf_owner(0,host.bots[2],1);CHECK(!b->previous && !b->previousSource);
    bp_active=0;host.frame=2080;
    bf_note(0,so,1,p,2014,BF_RADAR);
    CHECK(!bf_pressure(0,drive) && b->previous==2014);
    host.frame=2112;p[1]=2;
    bf_note(0,so,1,p,2103,BF_RADAR);
    CHECK(!bf_pressure(0,drive) && b->previous==2103);
    printf("Prefire host simulation: %u passed\n",tests);
    return 0;
}
