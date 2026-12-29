/* The actual squad and objective handlers in a tiny, deterministic world.
   No game process. Player positions and spotting timers below are fixtures. */
#include <stdint.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "response.h"
#include "handling.h"
#include "duel.h"
#define MAX_BOTS 8
#define BP_TEAM_TEST 1
#define OFF_FLAG_OWNER 0
#define OFF_SOLDIER_POS 0
#define EXE(n) (n)
static struct {unsigned frame;int botCount;char *bots[MAX_BOTS];} host;
#define H (&host)
typedef struct {
    int manual,mode,aimOn,on; char *enemy;
    unsigned reloadUntil,seenAt,jumpUntil,swapAt;float tx,tz,fwd,strafe;
    int sprint,nact,act[5];char aimAt[20];
    unsigned sideUntil,vaultUntil;
    int pistol;float turn;char follow[24];
} BotDrive;
static BotDrive drive[MAX_BOTS];
#define DRIVE(i) (&drive[i])
typedef struct {unsigned lookAt,lookFor,nextListen;float bearing,elevation;} BPReact;
typedef struct {float pos[3];int team;char *body,*who;float speed,swing,motion,yaw,vx,vz;} BPWalker;
static BPReact bp_react[MAX_BOTS];
static BPWalker bp_walk[MAX_BOTS];
static int bp_active=1;
static char *bp_escort[MAX_BOTS];
static unsigned bp_escort_at[MAX_BOTS];
static int bp_walk_count, g_flagN=2,g_nav=1,g_navBuilding,g_twoLab;
static int g_giveOn[8],g_placeAt[8],g_boardUntil[8],g_reviving[8],g_rocketVeh[8],g_nadeAt[8],
    g_inCover[8],g_gliding[8],g_secFlag[8],g_hold[8],g_aimPtOn[8],g_pathN[8],g_pathAt[8];
static float g_driveTy[8],g_stopNear[8],actors[8][5],bases[2][3]={{20,0,20},{110,0,20}};
static int g_perchK[8];
static int active[2]={1,2},owner[2]={1,2},passable=1;
static char *g_flag[2]={(char *)&active[0],(char *)&active[1]},component[0x100];
static unsigned tests;
#define CHECK(expr) do{tests++;if(!(expr)){fprintf(stderr,"team test %d: %s\n",__LINE__,#expr);return 1;}}while(0)
#define player_team(p) ((p)==(char*)actors[6]?2:1)
#define player_soldier(p) (p)
#define player_vehicle(p) NULL
#define player_squad(p) 1
#define squad_objective(team,squad,defend) 1
#define vehicle_pos(veh,p) 0
#define bot_log(...) ((void)0)
#define BOT_CLASS(i) 1
#define soldier_health(s) 90.f
#define bp_since_hit(i) 400u
#define kit_gadget_action(p,key) ((p)==(char*)actors[5] && !strcmp(key,"defib"))
#define safe_read(p,out,n) (memcpy(out,p,n)!=NULL)
#define sane_pos(p) (isfinite(p[0]))
#define flag_pos(k,p) (memcpy(p,bases[k],12)!=NULL)
#define flag_ours(k,side) (owner[k]==side)
#define spot_component(ent) ((ent)==(char*)actors[6]?component:NULL)
static int use_floor;
static int test_snap(float x,float y,float z,float *p){
    if(!passable || (use_floor && fabsf(y)>3))return 0;
    p[0]=x;p[1]=use_floor?0:y;p[2]=z;return 1;
}
#define nav_snap(nav,x,y,z,p) test_snap(x,y,z,p)
#define nav_node_label(...) 1
static int rd32(const char *ptr){int v;memcpy(&v,ptr,4);return v;}
static uint64_t rd64(const char *ptr){uint64_t v;memcpy(&v,ptr,8);return v;}
static float bp_metres(const float *a,const float *b){
    return hypotf(hypotf(a[0]-b[0],a[2]-b[2]),a[1]-b[1]);
}
static int all_players(char **out,int max){
    (void)max;
    for(int j=0;j<7;j++)out[j]=(char*)actors[j];
    return 7;
}
static int bot_index(char *p){
    for(int i=0;i<H->botCount;i++)if(p==H->bots[i])return i;
    return -1;
}
#include "squad_host.inc"
#define OFF_SOLDIER_YAW 12
#define OFF_SOLDIER_PITCH 16
#define PITCH_UP 1.f
#define ACT_GRENADE 12
#define GetTickCount() (host.frame*16u)
static int g_prone[8],g_nadeLife[8],visible=1;
static float g_aimPt[8][3];
static BPState bp_bots[8];
static int can_see(const float *a,const float *b,float d){return visible;}
static int ff_off=0,launch_clear=1;
static int bp_ff_off(void){return ff_off;}
static int bf_line_open(const float *a,const float *b){return launch_clear && sane_pos(a) && sane_pos(b);}
#ifndef BP_SCREEN_HOST
#include "gear_host.inc"

int main(void){
    {
        BPMarch m={0};
        float runner[]={0,0,0},medic[]={0,0,0},flag[]={0,0,-150};
        for(unsigned k=0;k<=8;k++){
            runner[2]=-5.f-k;
            bp_march_sample(&m,runner,15*(k+1));
        }
        CHECK(bp_march_leader(&m,runner,medic,flag,0));
        medic[2]=-7;
        CHECK(!bp_march_leader(&m,runner,medic,flag,0));
        CHECK(bp_march_leader(&m,runner,medic,flag,1));
        medic[2]=-21;
        CHECK(!bp_march_leader(&m,runner,medic,flag,1));
        medic[2]=0;
        for(unsigned k=9;k<=17;k++){
            runner[0]=(k&1)?1:-1;
            bp_march_sample(&m,runner,15*(k+1));
        }
        CHECK(!bp_march_leader(&m,runner,medic,flag,1));
        bp_march_sample(&m,runner,345);
        CHECK(m.n==1 && !bp_march_leader(&m,runner,medic,flag,1));
    }
    host.frame=1200;host.botCount=6;bp_walk_count=6;
    for(int i=0;i<7;i++){
        actors[i][0]=i==6?39:19+i;actors[i][2]=20;host.bots[i]=(char*)actors[i];
        bp_walk[i].team=1;memcpy(bp_walk[i].pos,actors[i],12);
        drive[i].mode=3;drive[i].tx=110;drive[i].tz=20;
    }
    float goal[3]={0};
    bp_team_update();
    CHECK(bp_team[5].medic && bp_team[5].partner>0 && bp_team[5].partner<=5);
    CHECK(bp_team_move(5,actors[5]) && drive[5].tx<20);
    {
        BPTeam *medic=bp_team+5,*runner=bp_team+medic->partner-1;
        float old=drive[5].tx;
        CHECK(medic->escortBody==runner->body);
        runner->position[0]+=3;
        host.frame+=15;
        CHECK(bp_team_move(5,actors[5]) && drive[5].tx==old);
        host.frame+=45;
        CHECK(bp_team_move(5,actors[5]) && fabsf(drive[5].tx-old-3)<.01f);
        runner->position[0]-=3;
        runner->position[1]+=1.5f;
        CHECK(bp_team_move(5,actors[5]) && drive[5].tx==old);
        runner->position[1]-=1.5f;
        host.frame=1200;
    }
    CHECK(bp_flags[0].state[1]==BP_OWN && bp_flags[0].close[1]==6);
    bp_walk[6]=(BPWalker){.team=1,.who=(char*)actors[7],.body=(char*)actors[7],.pos={35,0,24}};
    bp_walk_count=7;
    bp_team_update();
    CHECK(!bp_team[5].human && bp_team[5].partner>0);
    bp_walk[6].yaw=1.5707963f;bp_walk[6].vx=5;
    bp_team_update();
    CHECK(bp_team[5].human==(char*)actors[7] && !bp_team[5].partner);
    CHECK(bp_escort[5]==(char*)actors[7] && bp_team_move(5,actors[5]));
    CHECK(fabsf(drive[5].tx-30)<.1f && drive[5].tz<24);
    bp_walk[6].vx=0;bp_team_update();
    CHECK(!bp_team[5].human && bp_team[5].partner>0);
    bp_walk[6].vx=-5;bp_walk[6].yaw=-1.5707963f;
    bp_team_update();
    CHECK(!bp_team[5].human && bp_team[5].partner>0);
    bp_walk[6].vx=5;bp_walk[6].yaw=1.5707963f;bp_walk[6].pos[0]=67;
    bp_walk[4].body=host.bots[4];bp_walk[4].who=host.bots[4];bp_walk[4].speed=5;
    bp_team_update();
    CHECK(!bp_team[5].human && bp_team[5].partner==5);
    bp_walk[6].pos[0]=25;bp_team_update();
    CHECK(bp_team[5].human==(char*)actors[7] && bp_team[5].partner==0);
    bp_walk[6].pos[1]=12;bp_team_update();
    CHECK(!bp_team[5].human);
    bp_walk_count=6;
    bp_team_update();
    CHECK(!bp_team[5].human && bp_team[5].partner>0);
    host.frame=1206;
    float ttl=7;uintptr_t friendly=(uintptr_t)host.bots[2],vtable=EXE(0x01d8e920);
    memcpy(component,&vtable,8);memcpy(component+0x78,&ttl,4);
    bp_mark_sample();
    CHECK(bp_read_map(0,actors[0],goal)==BP_NO_MARK);
    memcpy(component+0x88,&friendly,8);host.frame+=30;bp_mark_sample();
    CHECK(bp_read_map(0,actors[0],goal)==BP_STAY);
    CHECK(bp_read_map(2,actors[2],goal)==BP_PUSH);
    CHECK(!drive[0].enemy && !drive[0].aimOn);
    memset(component+0x88,0,8);host.frame+=30;bp_mark_sample();
    CHECK(bp_read_map(0,actors[0],goal)==BP_NO_MARK);
    bp_spot_confirmed(host.bots[1],host.bots[6],host.bots[6],component);
    CHECK(bp_read_map(0,actors[0],goal)!=BP_NO_MARK);
    bp_flag_update();CHECK(bp_flags[0].state[1]==BP_CONTEST);
    actors[6][0]=101;host.frame+=30;bp_mark_sample();
    CHECK(bp_marks[6].pos[0]==39);
    ttl=0;memcpy(component+0x78,&ttl,4);host.frame+=30;bp_mark_sample();
    CHECK(bp_read_map(0,actors[0],goal)==BP_NO_MARK);
    host.frame+=151;bp_flag_update();
    CHECK(!bp_flags[0].alert[1].directed);
    active[0]=2;owner[0]=0;
    bp_flag_update();CHECK(bp_flags[0].state[1]==BP_LOSING);
    CHECK(bp_point_order(1,actors[1],goal)&&!bp_rotate[1].phase);
    active[0]=1;owner[0]=1;bp_flag_update();
    CHECK(bp_point_order(1,actors[1],goal)&&bp_rotate[1].phase==1);
    float first[3];memcpy(first,goal,12);
    CHECK(bp_point_order(1,first,goal)&&bp_rotate[1].phase==2 && goal[0]>first[0]);
    bp_walk_count=1;bp_flag_update();CHECK(!bp_rotate[1].phase);
    bp_walk_count=6;bp_flag_update();passable=0;
    CHECK(!bp_point_order(2,actors[2],goal) && !bp_rotate[2].phase);
    passable=1;bp_walk_count=0;active[0]=2;owner[0]=0;
    for(int i=0;i<5;i++)bp_team[i].position[0]=110;
    bp_team[3].position[0]=57;
    bp_flag_update();CHECK(bp_reinforce[3]==1);
    g_reviving[3]=1;bp_flag_update();CHECK(bp_reinforce[3]==0);
    g_reviving[3]=0;bp_report(2,bases[0]);CHECK(bp_team[2].reported==host.frame);
    host.frame+=180;active[0]=owner[0]=1;bp_team_update();
    CHECK(!bp_recall[3] && !bp_reinforce[3] && bp_flags[0].state[1]==BP_OWN);
    CHECK(bp_guarded(0,1) && !bp_guarded(0,2));
    /* A marker moving away, a stationary marker and an unobserved enemy
       outside the circle must not call anyone back. */
    bp_mark_count=1;
    bp_marks[0]=(BPMarker){.owner=host.bots[6],.team=1,.recorded=host.frame,
        .until=host.frame+400,.pos={55,0,20}};
    bp_flag_update();CHECK(!bp_flags[0].sent[1]);
    host.frame+=30;bp_marks[0].recorded=host.frame;bp_marks[0].pos[0]=59;
    bp_flag_update();CHECK(!bp_flags[0].sent[1]);
    host.frame+=30;bp_marks[0].recorded=host.frame;bp_marks[0].pos[0]=59;
    bp_flag_update();CHECK(!bp_flags[0].sent[1]);
    host.frame+=30;bp_marks[0].recorded=host.frame;bp_marks[0].pos[0]=56;
    g_reviving[3]=1;drive[2].manual=1;drive[1].enemy=host.bots[6];
    bp_flag_update();
    CHECK(bp_flags[0].sent[1]==bp_flags[0].alert[1].budget && bp_recall[0] && bp_recall[4]);
    CHECK(!bp_recall[1] && !bp_recall[2] && !bp_recall[3] && !bp_recall[5]);
    CHECK(!bp_flags[0].alert[2].directed);
    passable=0;bp_flag_update();CHECK(!bp_respond(4) && !bp_flags[0].sent[1]);
    passable=1;bp_flag_update();CHECK(!bp_flags[0].sent[1]);
    host.frame+=120;bp_flag_update();g_hold[4]=g_aimPtOn[4]=drive[4].aimOn=1;
    CHECK(bp_respond(4) && drive[4].tx>45 && drive[4].tx<56);
    CHECK(!drive[4].enemy && !drive[4].aimOn && !g_hold[4] && !g_aimPtOn[4]);
    CHECK(bp_respond(0) && fabsf(drive[0].tz-drive[4].tz)>6);
    drive[1].enemy=NULL;drive[2].manual=g_reviving[3]=0;
    host.frame+=151;bp_flag_update();CHECK(!bp_recall[0] && !bp_recall[4]);
    bp_mark_count=0;active[0]=1;owner[0]=0;bp_flag_update();
    CHECK(bp_flags[0].state[1]==BP_LOSING && bp_flags[0].sent[1]==bp_flags[0].alert[1].budget);
    bp_active=0;bp_flag_update();
    CHECK(!bp_flags[0].alert[1].model && bp_flags[0].sent[1]==1);
    bp_active=1;bp_flag_update();
    CHECK(bp_flags[0].alert[1].model && bp_flags[0].sent[1]>1);
    owner[0]=1;bp_flag_update();CHECK(!bp_flags[0].sent[1]);
    active[1]=owner[1]=1;bp_flag_update();
    CHECK(bp_sweep(0,0,actors[0]) && drive[0].tx>95 && !g_hold[0]);
    CHECK(bp_sweep(0,1,bases[1]) && drive[0].tx<35 && !g_hold[0]);
    use_floor=1;bp_walk_count=6;bases[0][1]=8;bp_flag_update();
    CHECK(bp_flags[0].pos[1]==0 && bp_flags[0].close[1]==6);
    bases[0][1]=40;bp_flag_update();CHECK(bp_flags[0].pos[1]==40 && !bp_flags[0].close[1]);
    bases[0][1]=0;use_floor=0;
    int few=bp_dispatch_count(0,1,0,14,30,0,1,.5f,0);
    CHECK(few>0 && bp_dispatch_count(0,1,5,14,30,0,1,.5f,0)==0);
    CHECK(bp_dispatch_count(0,1,0,14,30,0,1,.5f,7)<few);
    CHECK(bp_dispatch_count(1,3,0,14,30,0,1,.5f,0)>few);
    CHECK(bp_dispatch_count(1,3,0,1,30,0,1,.5f,0)<=1);
    CHECK(bp_dispatch_count(1,3,0,0,30,0,1,.5f,0)==0);
    CHECK(bp_dispatch_count(1,3,0,14,NAN,0,1,.5f,0)==0);
    /* Both approaches are visible, but two observers of one target must
       not create extra attackers. Never assign one soldier to both flags. */
    for(int j=0;j<5;j++)bp_team[j].position[0]=j<2?40:92;
    host.frame+=150;
    bp_mark_count=3;
    bp_marks[0]=(BPMarker){.owner=host.bots[6],.team=1,.recorded=host.frame,
        .until=host.frame+120,.pos={33,0,20}};
    bp_marks[1]=bp_marks[0];
    bp_marks[2]=(BPMarker){.owner=(char*)actors[7],.team=1,.recorded=host.frame,
        .until=host.frame+120,.pos={100,0,20}};
    bp_walk_count=0;bp_flag_update();
    CHECK(bp_flags[0].alert[1].contacts==1 && bp_flags[1].alert[1].contacts==1);
    int totals[3]={0};
    for(int j=0;j<6;j++)totals[bp_recall[j]]++;
    CHECK(totals[1]==bp_flags[0].sent[1] && totals[2]==bp_flags[1].sent[1]);
    CHECK(totals[1] && totals[2] && totals[1]+totals[2]<=5);
    host.frame+=180;bp_flag_update();
    CHECK(!bp_flags[0].sent[1] && !bp_flags[1].sent[1]);
    BPTrack approach={0};
    float q[]={68,0,20};bp_track(&approach,host.bots[6],1,host.frame,q);
    q[0]=64;host.frame+=30;bp_track(&approach,(char*)actors[7],1,host.frame,q);
    CHECK(!bp_closing(&approach,bases[0],44));
    printf("Map, squad and objective scenarios: %u passed\n",tests);
    tests=0;
    const float goal_pos[3]={0,0,19};
    memset(actors[0],0,sizeof actors[0]);
    bp_walk_count=1;bp_walk[0].who=host.bots[0];bp_walk[0].motion=1;bp_walk[0].swing=1;
    host.frame=3000;
    CHECK(bp_start_throw(0,actors[0],goal_pos,1));
    CHECK(!bp_start_throw(1,actors[1],goal_pos,1));
    memcpy(actors[1],bp_throw_pos[0],12);
    host.frame+=30;bp_finish_throw(0,host.bots[0],actors[0]);
    CHECK(!drive[0].nact && !drive[0].manual && !g_nadeLife[0]);
    actors[1][0]=35;host.frame+=300;
    CHECK(bp_start_throw(0,actors[0],goal_pos,1));
    visible=0;host.frame+=30;bp_finish_throw(0,host.bots[0],actors[0]);
    CHECK(!drive[0].nact && !drive[0].manual && !g_nadeLife[0]);
    visible=1;host.frame+=300;
    BPView v={.personality=1,.target=(uintptr_t)host.bots[0]};
    while(bp_draw(&v,host.frame+49)%100u>=40)host.frame++;
    CHECK(bp_start_throw(0,actors[0],goal_pos,1));
    CHECK(bp_tosses[0].miss && fabsf(g_aimPt[0][0])>.2f && fabsf(g_aimPt[0][2]-19)>.2f);
    host.frame+=30;bp_finish_throw(0,host.bots[0],actors[0]);
    CHECK(drive[0].nact && drive[0].act[0]==ACT_GRENADE && g_nadeLife[0]==1);
    host.frame+=56;bp_finish_throw(0,host.bots[0],actors[0]);
    CHECK(!drive[0].nact && !drive[0].manual && !bp_start_throw(0,actors[0],goal_pos,1));
    actors[1][0]=0;actors[1][2]=8;
    CHECK(!bp_clear_allies(0,actors[0],goal_pos,1));
    for(int j=1;j<6;j++){
        actors[j][0]=40;actors[j][1]=0;actors[j][2]=19;
    }
    const float eye[]={0,1.5f,0},aim[]={0,1.5f,19};
    actors[1][0]=4;
    CHECK(!bp_rocket_clear(0,eye,aim,0,0) && !bf_throw_clear(0,eye,goal_pos));
    ff_off=-1;
    CHECK(!bp_rocket_clear(0,eye,aim,0,0) && !bf_throw_clear(0,eye,goal_pos));
    ff_off=1;
    CHECK(bp_rocket_clear(0,eye,aim,0,0) && bf_throw_clear(0,eye,goal_pos));
    CHECK(!bp_rocket_clear(0,eye,aim,NAN,0));
    CHECK(!bp_rocket_clear(0,eye,(float[]){0,1.5f,8},0,0));
    launch_clear=0;
    CHECK(!bp_rocket_clear(0,eye,aim,0,0));
    launch_clear=1;
    actors[1][0]=0;actors[1][2]=1;
    CHECK(!bp_rocket_clear(0,eye,aim,0,0) && !bf_throw_clear(0,eye,goal_pos));
    actors[1][1]=4;
    CHECK(bp_rocket_clear(0,eye,aim,0,0) && bf_throw_clear(0,eye,goal_pos));
    actors[1][1]=0;actors[1][0]=1.7f;actors[1][2]=16;
    CHECK(bp_rocket_clear(0,eye,aim,0,0) && !bp_rocket_clear(0,eye,aim,.03f,0));
    CHECK(bp_group_chance(0,1)==17 && bp_group_chance(1,0)==46 && bp_group_chance(2,-1)==46);
    CHECK(bp_group_chance(2,1)>bp_group_chance(1,1) && bp_group_chance(1,1)>46);
    actors[1][0]=4;actors[1][2]=19;
    host.frame+=700;
    CHECK(bp_start_throw(0,actors[0],goal_pos,1));
    ff_off=0;host.frame+=30;bp_finish_throw(0,host.bots[0],actors[0]);
    CHECK(!drive[0].nact && !g_nadeAt[0] && g_nadeLife[0]==1);
    /* After a miss, someone outside the intended splash zone can be inside
       the sampled one. Re-evaluate both even when the FF switch is stable. */
    actors[1][0]=40;host.frame+=700;
    while(bp_draw(&v,host.frame+49)%100u>=40)host.frame++;
    CHECK(bp_start_throw(0,actors[0],goal_pos,1));
    actors[1][0]=bp_throw_pos[0][0]+copysignf(7.85f,bp_throw_pos[0][0]);actors[1][2]=bp_throw_pos[0][2];
    CHECK(bf_throw_clear(0,eye,goal_pos) && !bf_throw_clear(0,eye,bp_throw_pos[0]));
    host.frame+=30;bp_finish_throw(0,host.bots[0],actors[0]);
    CHECK(!drive[0].nact && !g_nadeAt[0] && g_nadeLife[0]==1);
    ff_off=1;host.frame+=700;
    CHECK(bp_start_throw(0,actors[0],goal_pos,1));
    launch_clear=0;host.frame+=30;bp_finish_throw(0,host.bots[0],actors[0]);
    CHECK(!drive[0].nact && !g_nadeAt[0] && g_nadeLife[0]==1);
    launch_clear=1;actors[1][0]=4;actors[1][2]=19;host.frame+=700;
    CHECK(bp_start_throw(0,actors[0],goal_pos,1));
    host.frame+=30;bp_finish_throw(0,host.bots[0],actors[0]);
    CHECK(drive[0].nact && drive[0].act[0]==ACT_GRENADE && g_nadeLife[0]==2);
    host.frame+=56;bp_finish_throw(0,host.bots[0],actors[0]);
    host.frame+=700;g_nadeLife[0]=0;
    actors[1][0]=40;memcpy(actors[6],goal_pos,12);
    while((host.frame/30*37)%100!=55)host.frame++;
    drive[0].enemy=host.bots[6];drive[0].seenAt=host.frame;
    bp_walk_count=2;bp_walk[1]=(BPWalker){.team=2,.pos={1,3,19}};
    CHECK(!bp_group_throw(0,host.bots[0],actors[0]));
    bp_walk[1].pos[1]=0;ff_off=0;
    CHECK(!bp_group_throw(0,host.bots[0],actors[0]));
    ff_off=1;
    CHECK(bp_group_throw(0,host.bots[0],actors[0]));
    /* A teammate crosses the actual throw line, outside the planned one. */
    float *pt=bp_throw_pos[0],r=hypotf(pt[0],pt[2]);
    actors[0][3]=atan2f(pt[0],pt[2])+(pt[0]>=0?.18f:-.18f);
    actors[1][0]=sinf(actors[0][3])*r*.9f;actors[1][2]=cosf(actors[0][3])*r*.9f;
    CHECK(bf_throw_clear(0,eye,goal_pos) && bf_throw_clear(0,eye,pt));
    host.frame+=30;bp_finish_throw(0,host.bots[0],actors[0]);
    CHECK(!drive[0].nact && !g_nadeAt[0] && !g_nadeLife[0]);
    printf("Equipment and throw scenarios: %u passed\n",tests);
    return 0;
}
#endif
