/* Simulate the host's per-frame button buffer, never the sight animation. */
#include <stdio.h>
#include "zoom.h"
enum {MAX_BOTS=1, ACT_SPRINT=1, ACT_JUMP, ACT_CROUCH, ACT_PRONE, ACT_FIRE, ACT_RELOAD=8};
typedef struct {
    int manual,pistol,nact;
    unsigned reloadUntil,vaultUntil,jumpUntil;
    char *enemy;
} BotDrive;
typedef struct {
    int shared;
    char *body,*target;
    const BPGun *gun;
    unsigned start,shot;
} BPCCycle;
static struct {unsigned frame;char *bots[MAX_BOTS];} host,*H=&host;
static struct {int n;} g_inject[MAX_BOTS];
static struct {char *body;float speed;} bp_react[MAX_BOTS];
static BPHandling bp_hand[MAX_BOTS];
static BotDrive drive;
static char body,enemy,other;
static int bp_active=1,bpg_trial=1,g_inCover[MAX_BOTS],g_hcOn[MAX_BOTS],g_turOn[MAX_BOTS];
static unsigned g_pressUntil[MAX_BOTS];
static int busy,inVehicle,writes,reads,reject;
#define DRIVE(i) (&drive)
static int bc_busy(int i,BotDrive *d){(void)i;(void)d;return busy;}
static unsigned bp_since_hit(int i){(void)i;return 500;}
static char *player_soldier(char *who){return who?&body:NULL;}
static char *player_vehicle(char *who){return inVehicle?who:NULL;}
typedef float (*GetLevel_t)(void *,unsigned);
typedef void (*SetLevel_t)(void *,unsigned,float);
static float read_button(void *st,unsigned key){
    reads++;return key==1018302687u?*(float *)st:NAN;
}
static void put_button(void *st,unsigned key,float value){
    writes++;
    if(!reject && key==1018302687u)*(float *)st=value;
}
static void bot_log(const char *fmt,...){(void)fmt;}
#define RVA_INPUT_SET_LEVEL 1
#define EXE(addr) ((addr)==RVA_INPUT_SET_LEVEL?(uintptr_t)put_button:(uintptr_t)read_button)
#include "zoom_host.inc"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"zoom:%d failed %s\n",__LINE__,#x);return 1;}}while(0)

static BPZoomChoice trial(BPView v,float speed,int precise,int threat){
    BPZoomChoice choice={0};
    bp_zoom_choose(&choice,bp_zoom_arms,100,&body,&v,speed,precise,threat,0);
    return choice;
}
int main(void){
    bp_zoom_reset();
    H->bots[0]=&body;drive.enemy=&enemy;
    BPView v={.visible=1,.target=(uintptr_t)&enemy,.distance=17,.gun=bp_lookup("AK12")};
    CHECK(v.gun);
    float mid=trial(v,0,0,0).p;
    CHECK(mid>.45f && mid<.8f);
    CHECK(trial(v,5,0,0).p<mid && trial(v,0,0,1).p<mid && trial(v,0,1,0).p>mid);
    CHECK(!trial(v,NAN,0,0).body);
    v.gun=bp_lookup("M40A5");CHECK(trial(v,0,0,0).p>mid);
    v.gun=bp_lookup("M9");CHECK(trial(v,0,0,0).p<mid);
    v.gun=bp_lookup("AK12");v.distance=6;CHECK(trial(v,4,0,1).p<.08f);
    v.distance=53;CHECK(trial(v,0,0,0).p>.93f);
    v.distance=17;
    int requested=0;
    for(int p=1;p<=1000;p++){
        v.personality=p;
        BPZoomChoice pick=trial(v,0,0,0);
        CHECK(pick.prior==pick.p);
        requested+=pick.want;
    }
    CHECK(fabsf(requested/1000.f-mid)<.05f);
    BPZoomChoice s=trial(v,0,0,0);
    for(unsigned f=101;f<=170;f++)
        CHECK(!bp_zoom_choose(&s,bp_zoom_arms,f,&body,&v,5,1,1,f>=140));
    CHECK(s.start==100);
    CHECK(bp_zoom_choose(&s,bp_zoom_arms,171,&body,&v,5,1,1,0));
    CHECK(bp_zoom_choose(&s,bp_zoom_arms,172,&other,&v,5,1,1,0));
    v.target=(uintptr_t)&other;
    CHECK(bp_zoom_choose(&s,bp_zoom_arms,173,&other,&v,5,1,1,0));
    v.visible=0;CHECK(!trial(v,0,0,0).body);
    v.visible=1;v.distance=2;CHECK(!trial(v,0,0,0).body);
    v.target=(uintptr_t)&enemy;v.distance=17;
    BPZoomControl *z=bp_zoom_controls;
    float level=0;
    int actions[]={ACT_FIRE,ACT_CROUCH};
    H->frame=100;
    drive.nact=1;
    for(v.personality=1;v.personality<=100;v.personality++)
        if(trial(v,0,0,0).want)break;
    bp_zoom_plan(0,&body,&v,0,30,BP_VOLUME);
    CHECK(z->choice.want);
    bp_zoom_commit(0,actions,2);bp_zoom_input(0,&level);bp_zoom_input(0,&level);
    CHECK(writes==1 && reads==2 && level==1 && z->accepted);
    CHECK(actions[0]==ACT_FIRE && actions[1]==ACT_CROUCH && drive.nact && !g_inject[0].n);
    BPCCycle c={.body=&body,.target=&enemy,.gun=v.gun,.start=100,.shot=101};
    c.shared=1;bp_zoom_credit(0,&c,1,1);c.shared=0;
    c.shot=103;bp_zoom_credit(0,&c,1,1);c.shot=101;
    c.target=&other;bp_zoom_credit(0,&c,1,1);c.target=&enemy;
    CHECK(!bp_zoom_arms[1].examples);
    bp_zoom_credit(0,&c,1,1);
    CHECK(bp_zoom_arms[1].examples==1 && trial(v,0,0,0).p>mid);
    H->frame++;level=0;bp_zoom_input(0,&level);
    CHECK(!level && reads==2); /* no lingering button */
    for(int k=0;k<12;k++){
        H->frame++;
        drive.manual=k==0;busy=k==1;inVehicle=k==2;g_inject[0].n=k==3;
        drive.reloadUntil=k==4?H->frame+1:0;bp_active=k!=5;
        actions[0]=k==6?ACT_SPRINT:k==7?ACT_JUMP:k==8?ACT_RELOAD:ACT_FIRE;
        bp_zoom_plan(0,&body,&v,k==9?-1:k==10?2:0,k==11?0:25,BP_VOLUME);
        bp_zoom_commit(0,actions,2);bp_zoom_input(0,&level);
    }
    CHECK(!level && writes==1 && reads==2);
    H->frame++;level=1;
    bp_zoom_plan(0,&body,&v,0,25,BP_VOLUME);
    bp_zoom_commit(0,actions,2);bp_zoom_input(0,&level);
    CHECK(!z->accepted && level==1 && writes==1); /* another controller */
    H->frame++;reject=1;level=0;
    bp_zoom_plan(0,&body,&v,0,25,BP_VOLUME);
    z->choice.want=1;
    bp_zoom_commit(0,actions,2);bp_zoom_input(0,&level);
    CHECK(!z->accepted && writes==2 && !level);
    H->frame++;z->choice.want=0;
    bp_zoom_plan(0,&body,&v,0,25,BP_VOLUME);
    bp_zoom_commit(0,actions,2);bp_zoom_input(0,&level);
    CHECK(z->accepted && writes==2 && !level);
    bp_zoom_credit(0,&c,1,1);
    CHECK(!bp_zoom_arms[0].examples); /* previous interrupted cycle */
    bp_zoom_reset();
    CHECK(!z->choice.body && !bp_zoom_arms[1].examples);
    puts("zoom: probability, held intent, input arbitration, feedback and reset passed");
    return 0;
}
