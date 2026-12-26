/* Exercise the shipping Win32 scheduler with no BF4 process or game objects. */
#include <windows.h>
#include <stdio.h>
#include "nav.h"
#define MAX_BOTS 128
#define BOT_PATH_MAX 128
static struct {unsigned frame;char *bots[MAX_BOTS];} host,*H=&host;
static struct {int mode,manual,enemy;} drive[MAX_BOTS];
#define DRIVE(i) (drive+(i))
static unsigned g_roadUntil[MAX_BOTS],g_replanAt,bpn_post_serial;
static int g_navBuilding,g_brain=1,g_perf,bpg_trial;
static float g_path[MAX_BOTS][3*BOT_PATH_MAX];
static NavGrid *g_nav;
static unsigned g_surveyFor,g_treeFor;
static unsigned char *g_roadMask,*g_treeDist;
static int g_treeCursor;
static char *player_soldier(char *bot){return bot;}
static char *player_vehicle(char *bot){return NULL;}
#define nav_ray NULL
#define bot_log(...) ((void)0)
#define perf_now_ms() ((double)GetTickCount())
#include "path_pool.inc"
#define REQUIRE(x) do{if(!(x)){fprintf(stderr,"pool failure %d\n",__LINE__);return 1;}}while(0)
static DWORD owner;
static volatile LONG bad,inside;
static HANDLE gate;
static int bpn_assess(const BPNMap *m,BPNScene *s){
    InterlockedIncrement(&inside);
    if(GetCurrentThreadId()==owner || WaitForSingleObject(gate,5000)!=WAIT_OBJECT_0)
        InterlockedIncrement(&bad);
    InterlockedDecrement(&inside);
    BPNReach r;
    return bpn_reach(m,s->root,&r);
}
static int drain(void){
    DWORD start=GetTickCount();
    while(InterlockedCompareExchange(&bpn_busy,0,0)){
        if(GetTickCount()-start>5000)return 0;
        Sleep(1);
    }
    return 1;
}
static int bench(const char *grid){
    /* Same source/target pairs in each run. Exclude disk I/O, graph setup,
       main-thread physics, and a warmup wave from the timed section. */
    REQUIRE(bpn_count);
    nav_free(g_nav);
    g_nav=nav_load(grid);
    REQUIRE(g_nav);
    bpn_post_serial=g_nav->serial;
    do{bpn_pump();}while(!bpn_ready());
    unsigned seed=715,checksum=0;
    int n=0;
    for(int attempt=0;attempt<200000 && n<64;attempt++){
        seed=1664525u*seed+1013904223u;
        int start=seed%bpn_map.n;
        BPNReach r;
        if(bpn_reach(&bpn_map,start,&r)<180)continue;
        bpn_paths[n].task.path=(BPNPath){.start=start,.end=r.id[r.n-1]};
        bpn_tactics[n].task.scene.root=start;
        n++;
    }
    REQUIRE(n==64);
    LARGE_INTEGER start,end,freq;
    QueryPerformanceFrequency(&freq);
    for(int wave=-1;wave<120;wave++){
        if(!wave)QueryPerformanceCounter(&start);
        for(int i=0;i<n;i++){
            bpn_post(&bpn_paths[i].task,0);
            bpn_post(&bpn_tactics[i].task,1);
        }
        DWORD then=GetTickCount();
        while(InterlockedCompareExchange(&bpn_busy,0,0)){
            REQUIRE(GetTickCount()-then<5000);
            SwitchToThread();
        }
        for(int i=0;i<n;i++){
            BPNTask *a=&bpn_paths[i].task,*b=&bpn_tactics[i].task;
            REQUIRE(a->result>1 && b->result>=180 && a->state==2 && b->state==2 && !bad);
            checksum=checksum*33u+a->result+257u*b->result;
            InterlockedExchange(&a->state,0);InterlockedExchange(&b->state,0);
        }
    }
    QueryPerformanceCounter(&end);
    printf("workers=%d jobs=%d checksum=%u time=%.2f ms\n",bpn_count,n*240,
           checksum,1000.*(end.QuadPart-start.QuadPart)/freq.QuadPart);
    return 0;
}
int main(int argc,char **argv){
    owner=GetCurrentThreadId();gate=CreateEventA(NULL,TRUE,TRUE,NULL);
    REQUIRE(gate);
    g_nav=nav_create("test",-.5f,-.5f,29.5f,29.5f,1);
    REQUIRE(g_nav);
    for(int x=0;x<24;x++){
        int u=x*6;
        g_nav->height[u]=0;g_nav->flags[u]=NAV_WALKABLE;
        g_nav->edges[u]=(x?16:0)|(x<23?1:0);
    }
    bpn_post_serial=g_nav->serial;
    host.frame=100;host.bots[0]="first";drive[0].mode=3;
    bpn_pump();
    char value[4]={0};
    if(GetEnvironmentVariableA("BF4_AI_WORKERS",value,sizeof value)==1)
        REQUIRE(bpn_count==atoi(value));
    if(argc==2){
        int rc=bench(argv[1]);
        bpn_stop();nav_free(g_nav);CloseHandle(gate);
        return rc;
    }
    if(!bpn_count){REQUIRE(!bpn_ready());nav_free(g_nav);CloseHandle(gate);return 0;}
    while(!bpn_ready())bpn_pump();
    float pos[3]={0};
    REQUIRE(bpn_plan(0,pos,22,0,0)==-1 && drain());
    host.bots[0]="respawned";
    REQUIRE(bpn_plan(0,pos,22,0,0)==0 && bpn_reject==1);
    REQUIRE(bpn_plan(0,pos,22,0,0)==-1 && drain());
    host.frame+=12;
    REQUIRE(bpn_plan(0,pos,22,0,0)==0 && bpn_reject==2);
    REQUIRE(bpn_plan(0,pos,22,0,0)==-1 && drain());
    REQUIRE(bpn_plan(0,pos,8,0,0)==0 && bpn_reject==3);
    REQUIRE(bpn_plan(0,pos,22,0,0)==-1 && drain());
    g_nav->edges[60]&=~1;
    REQUIRE(bpn_plan(0,pos,22,0,0)==0 && bpn_reject==4);
    REQUIRE(bpn_changed==2);
    bpn_pump();
    REQUIRE(!bpn_changed && bpn_step(&bpn_map,60,0)<0);
    g_nav->edges[60]|=1;
    bpn_sweep=0;bpn_pump();
    REQUIRE(bpn_step(&bpn_map,60,0)==66);
    REQUIRE(bpn_plan(0,pos,22,0,0)==-1 && drain());
    REQUIRE(bpn_plan(0,pos,22,0,0)==1 && g_path[0][0]==22);
    for(int k=0;k<32;k++){
        for(int j=0;j<MAX_BOTS;j++){
            BPNTask *a=&bpn_paths[j].task,*b=&bpn_tactics[j].task;
            a->path=(BPNPath){.start=0,.end=6*(j%23+1)};
            b->scene.root=a->path.end;
            bpn_post(a,0);bpn_post(b,1);
        }
        REQUIRE(drain() && !bad);
        for(int j=0;j<MAX_BOTS;j++){
            BPNTask *a=&bpn_paths[j].task,*b=&bpn_tactics[j].task;
            REQUIRE(a->state==2 && a->result==2+j%23 && b->state==2 && b->result>=14);
            InterlockedExchange(&a->state,0);InterlockedExchange(&b->state,0);
        }
    }
    ResetEvent(gate);
    for(int j=0;j<bpn_count;j++)bpn_post(&bpn_tactics[j].task,1);
    DWORD then=GetTickCount();
    while(InterlockedCompareExchange(&inside,0,0)!=bpn_count){
        REQUIRE(GetTickCount()-then<3000);
        Sleep(1);
    }
    REQUIRE(bpn_plan(0,pos,22,0,0)==-1);
    host.frame+=4;
    REQUIRE(bpn_plan(0,pos,22,0,0)==0 && bpn_timeout==1);
    bpn_post_serial=++g_nav->serial;
    bpn_pump();
    REQUIRE(!bpn_ready() && bpn_map.serial!=g_nav->serial);
    SetEvent(gate);REQUIRE(drain());
    while(!bpn_ready())bpn_pump();
    REQUIRE(bpn_tactics[0].task.state==0);
    for(int j=0;j<MAX_BOTS;j++)bpn_post(&bpn_tactics[j].task,1);
    bpn_stop();bpn_stop();
    REQUIRE(!bpn_map.v && !bpn_signal && !bpn_count && !bad);
    nav_free(g_nav);CloseHandle(gate);
    return 0;
}
