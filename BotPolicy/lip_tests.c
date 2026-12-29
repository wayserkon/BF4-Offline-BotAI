/* Replay the lower Metro step through the real steering adapter. Only
   positions and the successful landing are observations. The engine's
   clearance checks are simulated here, including rejected landings. */
#include <stdio.h>
#include <math.h>
#include <string.h>

enum {MAX_BOTS=1, BOT_PATH_MAX=8, VA_FRAMES=40};
typedef struct {
    int mode,manual,enemy,nact;
    float tx,tz,px,pz;
    unsigned vaultUntil,backUntil,sideUntil,jumpUntil,jumpStart,progAt;
} BotDrive;
typedef struct {int n,published;unsigned after;struct {int n;} trail;} BPLState;
typedef struct {unsigned serial;const char *level;} Grid;
typedef int RayHit;
static Grid grid={7,"XP0_Metro_ConquestLarge0"},*g_nav=&grid;
static struct {unsigned frame;char *bots[1];} host;
#define H (&host)
static struct {char *body;int mobile;} bp_team[1];
static struct {struct {int n;} plan;} bpw_walk[1];
static struct {unsigned until;} bf_exit[1];
static BPLState bpl_state[1];
static int bp_active=1,g_navBuilding,g_pathK[1],g_pathN[1],g_pathAt[1],g_hold[1],
    g_reviving[1],g_giveOn[1],g_placeAt[1],g_boardUntil[1],g_repVeh[1],g_rocketVeh[1],
    g_gliding[1],g_inCover[1],g_aimPtOn[1],g_prone[1],g_rayMask=13,g_rayFlags=4;
static float g_path[1][3*BOT_PATH_MAX],g_vaTop[1],g_vaP1[1][3];
static unsigned g_hitAt[1],g_vaAt[1];
static RayHit g_lastHit=6;
static int wall,water,checks,probes,rays;
static float height,angle;
static int bpn_metro_grid(const Grid *g){return g==&grid;}
static int player_vehicle(char *pl){return pl==NULL;}
static int bpr_guided(int i,char *so,const float *p){return i || !so || !p;}
static int sane_pos(const float *p){return isfinite(p[0]+p[1]+p[2]);}
static float bpl_range(const float *a,const float *b){return hypotf(a[0]-b[0],a[2]-b[2]);}
static int nav_is_water(Grid *g,float x,float y,float z){return !g || !isfinite(x+y+z) || water;}
static int vault_plan(int i,const float *p,float yaw){
    probes++;g_lastHit=17;angle=yaw;
    g_vaTop[i]=p[1]+1.35f;
    g_vaP1[i][0]=p[0]+.81f;
    g_vaP1[i][1]=p[1]+height;
    g_vaP1[i][2]=p[2]-.41f;
    return 1;
}
static int ray_hit(float *a,float *b,float *hit,float *normal){
    if(!a || !b || !hit || !normal || g_rayMask!=0xffff || g_rayFlags!=0x14)return -1;
    g_lastHit=31;
    return ++rays==wall;
}
#include "lip.inc"
#define CHECK(v) do {checks++;if(!(v)){fprintf(stderr,"Step check %d failed\n",__LINE__);return 1;}}while(0)

int main(void){
    char body=0;
    bp_team[0].body=host.bots[0]=&body;bp_team[0].mobile=1;
    for(int j=0;j<12;j++){
        BotDrive drive={.mode=3,.tx=-184.8f,.tz=-255.6f,.manual=j==7,.enemy=j==8};
        float p[]={-178.36f,58.26f,-240.84f},x=0,z=0;
        wall=j==1?1:j==2?2:0;water=j==3;probes=rays=0;
        height=j==4?0:j==5?2.5f:1.05f;
        g_reviving[0]=j==6;bpw_walk[0].plan.n=j==9;
        g_pathN[0]=j==11;
        memcpy(g_path[0],(float[]){-178.79f,61.6f,-241.64f},3*sizeof(float));
        bp_lips[0]=(BPLip){0};
        bpl_state[0]=(BPLState){.n=3,.published=21};bf_exit[0].until=9999;
        for(int k=0;k<3;k++){
            host.frame=100+j*100+k*10;
            if(j==10 && k==2)grid.serial++;
            int ok=bp_lip_try(0,&body,&drive,p,&x,&z);
            CHECK(ok==((j==0 || j==11) && k==2));
            CHECK(g_rayMask==13 && g_rayFlags==4 && g_lastHit==6);
        }
        if(j==0 || j==11){
            CHECK(probes==1 && rays==2 && sinf(angle)>.85f && cosf(angle)<-.4f);
            CHECK(drive.vaultUntil==host.frame+VA_FRAMES && g_vaAt[0]==host.frame);
            CHECK(x==g_vaP1[0][0] && z==g_vaP1[0][2]);
            CHECK(!bpl_state[0].n && !bpl_state[0].published && !bf_exit[0].until);
        }else{
            CHECK(!drive.vaultUntil && !x && !z && bpl_state[0].n==3 && bf_exit[0].until==9999);
            CHECK(probes==(j<=5));
        }
    }
    printf("Lower step adapter: %d passed\n",checks);
    return 0;
}
