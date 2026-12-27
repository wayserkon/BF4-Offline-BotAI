#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include "bearing.h"
#define MAX_BOTS 1
#define TURN_SIGN -1
static struct {unsigned frame;} host,*H=&host;
typedef struct {
    int mode,manual,enemy,aimOn,nact,sprint;
    float fwd,strafe,turn;
    unsigned sideUntil,vaultUntil,jumpUntil,backUntil,reloadUntil;
    char aimAt[4];
} BotDrive;
typedef struct {void *body;int stage;unsigned dangerAt;} BPReact;
static BPScanMove bp_scan_move[1];
static int g_hold[1],g_aimPtOn[1],g_reviving[1],g_rocketVeh[1],g_giveOn[1],g_placeAt[1],
           g_nadeAt[1],g_boardUntil[1],g_passive[1],g_gliding[1],g_inCover[1];
static struct {int n;} g_inject[1];
static unsigned hitAge=300;
static unsigned bp_since_hit(int i){assert(i==0);return hitAge;}
static float bp_angle(float x){return remainderf(x,6.2831853f);}
static int wall,rays;
static int bp_open_bearing(int i,void *so,float angle,int kind,float *clear){
    assert(i==0 && so && kind==2);rays++;*clear=angle;return !wall;
}
#include "march.inc"
static void test_run(void){
    int life;
    BPReact react={.body=&life};
    BPTurn turn={0};
    const BotDrive base={.mode=3,.sprint=1,.fwd=1};
    BotDrive d=base;
    d.aimOn=g_aimPtOn[0]=1;
    g_hold[0]=1;bp_release_guard(0,&d);assert(d.aimOn);
    g_hold[0]=0;d.manual=1;bp_release_guard(0,&d);assert(d.aimOn);
    d.manual=0;d.enemy=1;bp_release_guard(0,&d);assert(d.aimOn);
    d.enemy=0;g_aimPtOn[0]=2;bp_release_guard(0,&d);assert(d.aimOn);
    g_aimPtOn[0]=1;bp_release_guard(0,&d);assert(!d.aimOn && !g_aimPtOn[0]);
    for(unsigned f=100;f<180;f++){
        host.frame=f;d=base;
        assert(bp_scan_arc(bp_scan_move,&turn,&life,f,-6.0831853f,0,81,1)==0);
        bp_scan_run(0,&d,&react);
        assert(!d.turn && d.sprint && fabsf(d.strafe+sinf(.2f))<.001f);
    }
    assert(!rays);
    /* Two sweeps with a simple yaw integrator. The view moves both
       ways while the movement vector continues along the route. */
    float yaw=-2,min=yaw,max=yaw;
    for(unsigned f=212;f<424;f++){
        host.frame=f;d=base;
        float e=bp_scan_arc(bp_scan_move,&turn,&life,f,-2,yaw,144,1);
        d.turn=TURN_SIGN*e*.34f;
        bp_scan_run(0,&d,&react);
        assert(d.sprint && d.fwd>.94f && fabsf(d.turn)<.4f);
        if(d.strafe)assert(fabsf(bp_angle(yaw+atan2f(-d.strafe,d.fwd)+2))<.001f);
        yaw+=TURN_SIGN*d.turn*5/60;
        min=fminf(min,yaw);max=fmaxf(max,yaw);
    }
    assert(rays>0 && rays<100 && min< -2.10f && max> -1.90f);
    host.frame=446;bp_scan_arc(bp_scan_move,&turn,&life,446,-2,-2,144,1);
    wall=1;d=base;bp_scan_run(0,&d,&react);assert(!d.turn && d.sprint);
    wall=0;d.enemy=1;bp_scan_run(0,&d,&react);assert(!d.turn && d.sprint);
    d=base;hitAge=20;bp_scan_run(0,&d,&react);assert(!d.turn);
    hitAge=300;bp_scan_run(0,&d,&react);assert(fabsf(d.turn)>.1f);
}
int main(void){
    test_run();
    assert(bp_strafe_input(1)==-1 && bp_strafe_input(-1)==1);
    for(int j=-360;j<=360;j+=5)for(int k=0;k<360;k+=7){
        float yaw=j*.017453293f,dx=sinf(k*.017453293f),dz=cosf(k*.017453293f);
        float forward=dx*sinf(yaw)+dz*cosf(yaw);
        float side=bp_strafe_input(dx*cosf(yaw)-dz*sinf(yaw));
        assert(fabsf(forward*sinf(yaw)-side*cosf(yaw)-dx)<.00001f);
        assert(fabsf(forward*cosf(yaw)+side*sinf(yaw)-dz)<.00001f);
    }
    BPTurn s={0};
    int a=1,b=2;
    float e=bp_arc(&s,&a,10,-6.02f,-.23f,1);
    assert(e>.48f && e<.51f);
    for(unsigned f=11; f<=100; f++)
        assert(fabsf(bp_arc(&s,&a,f,.2f,0,0)-.2f)<.001f);
    for(unsigned f=101; f<=106; f++)
        assert(fabsf(bp_arc(&s,&a,f,.2f,0,1)-.2f)<.001f);
    assert(bp_arc(&s,&a,107,.2f,0,1)<-6);
    assert(bp_arc(&s,&a,108,.2f,-.6f,1)<-5);
    assert(bp_arc(&s,&b,109,.2f,-.6f,1)>0);
    assert(bp_arc(&s,&b,110,-.02f,-6.27f,1)<0);
    assert(bp_arc(&s,&a,111,NAN,0,1)==0);
    for(int i=-314;i<=314;i++)for(int j=-628;j<=0;j++){
        float d=bp_arc(&s,&a,1,i*.01f,j*.01f,0);
        assert(fabsf(d)<=3.141593f);
        assert(fabsf(remainderf(d-(i-j)*.01f,6.2831853f))<.027f);
    }
    BPOrbit o={0};
    for(int j=0;j<50;j++)assert(!bp_orbit(&o,&a,j,0,0,j%2?-.01f:-6.28f));
    for(int j=50;j<80;j++)bp_orbit(&o,&a,j,0,0,-.2f*(j-50));
    assert(bp_orbit(&o,&a,80,0,0,-6));
    assert(!bp_orbit(&o,&a,81,2,0,-6));
    assert(!bp_orbit(&o,&b,82,0,0,-1));
    puts("Turn checks passed");
    return 0;
}
