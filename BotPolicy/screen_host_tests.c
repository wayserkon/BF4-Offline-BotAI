/* Exercise the real field throw scheduler in the existing squad fixture. */
#define BP_SCREEN_HOST 1
#include "team_tests.c"
#include "smoke.h"
#define BF_FIELD 1
static BFArea bf_screens[MAX_BOTS];
static int bf_grenade[MAX_BOTS],stock=2,inputs;
static unsigned bp_screening[MAX_BOTS],bp_screen_until[MAX_BOTS];
typedef struct {float danger[3];} BPRescue;
typedef struct {float pos[3];int team;char *player;} Downed;
static int bf_stock(char *so,int slot,int *m,int *r){*m=stock;*r=0;return 1;}
#define bf_near_cloud(team,p) 0
#define bf_screen_reserved(team,p) 0
#define bf_smoked(eye,p) 0
#define bf_area(i,p) (++inputs)
#include "gear_host.inc"

static void align_throw(void){
    const float *p=bp_throw_pos[0];
    actors[0][3]=atan2f(p[0],p[2]);
    actors[0][4]=atan2f(g_aimPt[0][1]-1.4f,hypotf(p[0],p[2]));
}
static void tick(int age){
    host.frame=g_nadeAt[0]+age;
    bp_finish_throw(0,host.bots[0],actors[0]);
}
int main(void){
    float q[]={0,0,16};
    host.bots[0]=(char*)actors[0];host.botCount=1;host.frame=1000;
    bf_grenade[0]=BF_SMOKE;
    CHECK(bp_start_throw(0,actors[0],q,1));
    align_throw();tick(17);CHECK(!inputs && drive[0].manual);
    tick(18);CHECK(inputs==1 && drive[0].nact && g_nadeLife[0]==1);
    tick(24);tick(30);tick(32);CHECK(inputs==1 && drive[0].nact);
    tick(33);CHECK(!drive[0].nact);
    tick(73);CHECK(!drive[0].manual && !g_nadeAt[0]);
    host.frame+=600;
    CHECK(bp_start_throw(0,actors[0],q,1));
    actors[0][3]=2;tick(18);tick(24);tick(30);tick(36);
    CHECK(inputs==1 && drive[0].manual);
    align_throw();tick(42);CHECK(inputs==2 && drive[0].nact);
    CHECK(bf_screens[0].end>host.frame+85);
    tick(97);CHECK(!drive[0].nact && !g_nadeAt[0]);
    host.frame+=700;g_nadeLife[0]=0;
    CHECK(bp_start_throw(0,actors[0],q,1));
    align_throw();launch_clear=0;tick(18);
    CHECK(inputs==2 && !drive[0].manual && !bf_screens[0].end);
    host.frame+=700;launch_clear=1;
    CHECK(bp_start_throw(0,actors[0],q,1));
    actors[0][3]=2;tick(42);CHECK(inputs==2 && !drive[0].nact && !drive[0].manual);
    host.frame+=700;stock=0;CHECK(!bp_start_throw(0,actors[0],q,1));stock=1;
    CHECK(bp_start_throw(0,actors[0],q,1));
    bp_screening[0]=host.frame;align_throw();tick(18);
    CHECK(inputs==2 && drive[0].manual);
    tick(30);CHECK(inputs==3 && bp_screen_until[0]==host.frame+135);
    printf("Screen release, abort, inventory and rescue: %u passed\n",tests);
    return 0;
}
