/* Exercise the shipping Win32 scheduler with no BF4 process or game objects. */
#include <windows.h>
#include <stdio.h>
#include "nav.h"
#define MAX_BOTS 128
#define BOT_PATH_MAX 128
static struct {unsigned frame;char *bots[MAX_BOTS];int botCount;} host,*H=&host;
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
static int nav_ray(const float *a,const float *b,float *hit,float *normal){return 0;}
#define bot_log(...) ((void)0)
#define perf_now_ms() ((double)GetTickCount())
#define BF_SPATIAL_LIVE 1
#include "path_pool.inc"
static void bpa_capture(int i,const float *p,BPAFront *s){*s=(BPAFront){0};}
static void bpa_commit(int i,const BPAFront *s){}
static struct {int mobile;float position[3];} bp_team[MAX_BOTS];
static int bp_active=1,wall_closed,floor_missing,low_ceiling;
static unsigned bf_mix(unsigned x){return x*31337u;}
static int sane_pos(const float *p){return isfinite(p[0]+p[1]+p[2]);}
static int corner_gate,fence;
static int bf_floor_link(const float *a,const float *b){
    if(fence==4 && a[0]>8 && b[0]>8 && fabsf(b[2]-a[2])>.5f)return 0;
    if(fence && b[0]>10 && a[0]<10){
        if(fence==5)return b[2]>31;
        if(fence==1 || fence==4)return b[2]>14;
        if(fence==2)return b[2]<6;
        return 0;
    }
    if(corner_gate && b[2]>10)return corner_gate==1 && a[2]>7;
    return !wall_closed;
}
static int bf_line_open(const float *a,const float *b){return !low_ceiling;}
static int ray_hit(const float *a,const float *b,float *hit,float *normal){
    hit[0]=a[0];hit[1]=0;hit[2]=a[2];normal[1]=1;
    return !floor_missing;
}
#include "openings.inc"
#include "egress_corner.inc"
#include "wall_pass.inc"
#define REQUIRE(x) do{if(!(x)){fprintf(stderr,"pool failure %d\n",__LINE__);return 1;}}while(0)
static DWORD owner;
static int metro_bend_tests(void){
    NavGrid grid={.level="XP0_Metro_ConquestLarge0",.w=156,.h=272,.cell=2,
                  .x0=-346.79254f,.z0=-677.64093f};
    /* Both the usual approaches and soldiers already pressed up against
       either obstruction must cross the observed gaps before rejoining. */
    float starts[][3]={{-164.7f,58.8f,-213.5f},{-164.8f,58.7f,-220.04f},
                       {-165.4f,58.7f,-219.1f},{-169.78f,59.3f,-226.28f}};
    float x,z;
    for(unsigned i=0;i<sizeof starts/sizeof *starts;i++){
        BPLState a={0};
        float *p=starts[i];
        for(unsigned f=1;f<600 && p[2]>-236.5f;f++){
            REQUIRE(bpl_metro_bends(&a,&grid,f,p,-184,-283,&x,&z));
            float scale=.065f/hypotf(x-p[0],z-p[2]);
            float prior=p[2];p[0]+=(x-p[0])*scale;p[2]+=(z-p[2])*scale;
            if(prior>-220 && p[2]<=-220)REQUIRE(p[0]<=-167.14f);
            if(prior>-226.5f && p[2]<=-226.5f)REQUIRE(p[0]<=-171.04f);
            if(p[2]<-228)p[1]=59.26f;
            if(prior>-234 && p[2]<=-234)REQUIRE(p[0]<=-174.05f);
        }
        REQUIRE(p[2]<=-236.5f && !bpl_metro_bends(&a,&grid,601,p,-184,-283,&x,&z));
    }
    BPLState stalled={0};
    float p[]={-164.7f,58.8f,-216};
    REQUIRE(!bpl_metro_bends(&stalled,&grid,1,p,-120,-160,&x,&z));
    REQUIRE(!bpl_metro_bends(&stalled,&grid,1,p,-168,-224,&x,&z));
    REQUIRE(!bpl_metro_bends(&stalled,&grid,1,(float[]){-140,58,-216},-184,-283,&x,&z));
    REQUIRE(!bpl_metro_bends(&stalled,&grid,1,(float[]){-164,64,-216},-184,-283,&x,&z));
    REQUIRE(!bpl_metro_bends(&stalled,&grid,1,(float[]){-173,58.26f,-234},-184,-283,&x,&z));
    REQUIRE(!bpl_metro_bends(&stalled,&grid,1,(float[]){-173,59.26f,-234},-160,-200,&x,&z));
    grid.z0+=1;
    REQUIRE(!bpl_metro_bends(&stalled,&grid,1,p,-184,-283,&x,&z));
    grid.z0-=1;
    REQUIRE(bpl_metro_bends(&stalled,&grid,1,p,-184,-283,&x,&z));
    REQUIRE(!bpl_metro_bends(&stalled,&grid,50,p,-184,-283,&x,&z));
    REQUIRE(!bpl_metro_bends(&stalled,&grid,185,p,-184,-283,&x,&z));
    REQUIRE(bpl_metro_bends(&stalled,&grid,215,p,-184,-283,&x,&z));
    float stairs[][3]={{-191.3f,63.2f,-542.66f},{-194.8f,64.4f,-543.1f},
                       {-205.1f,63.1f,-543.4f},{-199.9f,64.4f,-544.1f}};
    for(unsigned j=0;j<sizeof stairs/sizeof *stairs;j++){
        BPLState a={0};
        float *r=stairs[j];
        for(unsigned f=1;f<=260 && r[2]<-539.55f;f++){
            REQUIRE(bpl_metro_bends(&a,&grid,f,r,-196,-401,&x,&z));
            float scale=.06f/hypotf(x-r[0],z-r[2]);
            r[0]+=(x-r[0])*scale;r[2]+=(z-r[2])*scale;
            if(r[0]<-193 && r[0]>-203)r[1]=64.4f;
            if(r[2]>-542.42f)REQUIRE(r[0]>=-201.12f && r[0]<=-197.18f);
        }
        REQUIRE(r[2]>=-539.55f && !bpl_metro_bends(&a,&grid,270,r,-196,-401,&x,&z));
    }
    BPLState a={0};
    float tread[]={-192,63.85f,-543.3f};
    REQUIRE(!bpl_metro_bends(&a,&grid,1,tread,-192,-579,&x,&z));
    REQUIRE(!bpl_metro_bends(&a,&grid,1,tread,-188,-540,&x,&z));
    REQUIRE(!bpl_metro_bends(&a,&grid,1,(float[]){-192,60,-543},-196,-401,&x,&z));
    REQUIRE(!bpl_metro_bends(&a,&grid,1,(float[]){-192,64,-541},-196,-401,&x,&z));
    grid.w++;
    REQUIRE(!bpl_metro_bends(&a,&grid,1,tread,-196,-401,&x,&z));
    grid.w--;
    REQUIRE(bpl_metro_bends(&a,&grid,1,tread,-196,-401,&x,&z));
    REQUIRE(!bpl_metro_bends(&a,&grid,50,tread,-196,-401,&x,&z));
    REQUIRE(!bpl_metro_bends(&a,&grid,100,tread,-196,-401,&x,&z));
    float west[][3]={{-243,64.43f,-520.23f},{-245,64.43f,-528},{-247,64.43f,-522}};
    for(int j=0;j<3;j++){
        BPLState w={0};float *r=west[j];
        REQUIRE(!bpl_metro_bends(&w,&grid,1,r,-241,-558,&x,&z));
        for(unsigned f=1;f<250 && r[2]<-518.55f;f++){
            REQUIRE(bpl_metro_bends(&w,&grid,f,r,-197,-401,&x,&z));
            float scale=.07f/hypotf(x-r[0],z-r[2]);
            r[0]+=(x-r[0])*scale;r[2]+=(z-r[2])*scale;
            if(r[2]>-520.05f)REQUIRE(r[0]<-246.35f);
        }
        REQUIRE(r[2]>=-518.55f);
    }
    float island[][3]={{-198.17f,65.03f,-520.91f},{-199,65,-527.1f},{-202,65.68f,-523}};
    for(int j=0;j<3;j++){
        BPLState h={0};float *r=island[j];
        REQUIRE(!bpl_metro_bends(&h,&grid,1,r,-196,-530,&x,&z));
        for(unsigned f=1;f<230 && r[2]<-518.8f;f++){
            REQUIRE(bpl_metro_bends(&h,&grid,f,r,-196,-401,&x,&z));
            float scale=.07f/hypotf(x-r[0],z-r[2]);
            r[0]+=(x-r[0])*scale;r[2]+=(z-r[2])*scale;
            if(r[2]>-520.61f)REQUIRE(r[0]<-203.45f);
        }
        REQUIRE(r[2]>=-518.8f);
    }
    REQUIRE(!bpl_metro_bends(&a,&grid,999,(float[]){-199,60,-523},-196,-401,&x,&z));
    REQUIRE(!bpl_metro_bends(&a,&grid,999,(float[]){-196,65,-523},-196,-401,&x,&z));
    float westEnd[]={-199,65,-524},eastEnd[]={-196,64.45f,-522};
    REQUIRE(bpn_metro_face(westEnd,eastEnd,0) && !bpn_metro_face(eastEnd,westEnd,0));
    REQUIRE(!bpn_metro_face(westEnd,eastEnd,5));
    westEnd[2]=eastEnd[2]=-525.64f;
    REQUIRE(bpn_metro_face(westEnd,eastEnd,0));
    float fork[]={-177.05f,59.26f,-239.17f};
    BPLState dry={0};
    for(unsigned f=1;f<160 && fork[2]>-244.65f;f++){
        REQUIRE(bpl_metro_bends(&dry,&grid,f,fork,-184,-283,&x,&z));
        float scale=.07f/hypotf(x-fork[0],z-fork[2]);
        fork[0]+=(x-fork[0])*scale;fork[2]+=(z-fork[2])*scale;
        if(fork[2]>-241.1f)REQUIRE(fork[0]>-177.75f);
    }
    REQUIRE(fork[2]<=-244.65f);
    REQUIRE(!bpl_metro_bends(&dry,&grid,200,(float[]){-177,58.26f,-240},-184,-283,&x,&z));
    REQUIRE(!bpl_metro_bends(&dry,&grid,200,(float[]){-174,59.26f,-240},-184,-283,&x,&z));
    float spur[][3]={{-169.12f,64.44f,-514.92f},{-155,64.44f,-516.1f},
                     {-160.25f,64.43f,-530.2f}};
    for(unsigned j=0;j<sizeof spur/sizeof *spur;j++){
        BPLState h={0};float *r=spur[j];
        REQUIRE(!bpl_metro_bends(&h,&grid,1,r,-197,-529,&x,&z));
        for(unsigned f=1;f<=720 && r[0]<-146.9f;f++){
            REQUIRE(bpl_metro_bends(&h,&grid,f,r,-196,-401,&x,&z));
            REQUIRE(!bpn_metro_face(r,(float[]){x,r[1],z},0));
            float scale=.08f/hypotf(x-r[0],z-r[2]);
            r[0]+=(x-r[0])*scale;r[2]+=(z-r[2])*scale;
            if(r[2]<-518.7f && r[2]>-539.3f)REQUIRE(fabsf(r[0]+161.2f)<1.4f);
        }
        REQUIRE(r[0]>=-146.9f && r[2]<-539.3f);
        REQUIRE(!bpl_metro_bends(&h,&grid,725,r,-196,-401,&x,&z));
    }
    REQUIRE(!bpl_metro_bends(&dry,&grid,220,(float[]){-161,60,-524},-196,-401,&x,&z));
    REQUIRE(!bpl_metro_bends(&dry,&grid,220,(float[]){-147,64.43f,-516},-196,-401,&x,&z));
    float approaches[]={-202.3f,-199.5f,-195.3f,-192.5f,-187,-184.3f,-180};
    for(unsigned j=0;j<sizeof approaches/sizeof *approaches;j++){
        BPLState b={0};float v[]={approaches[j],64.62f,j%2?-438.9f:-434.4f};
        REQUIRE(!bpl_metro_bends(&b,&grid,1,v,-197,-529,&x,&z));
        for(unsigned f=1;f<220 && v[2]<-432.15f;f++){
            REQUIRE(bpl_metro_bends(&b,&grid,f,v,-196,-401,&x,&z));
            float stride=.075f/hypotf(x-v[0],z-v[2]);
            v[0]+=(x-v[0])*stride;v[2]+=(z-v[2])*stride;
            if(v[2]>=-434.1f)REQUIRE(b.bend>=40 && fabsf(v[0]-x)<.24f);
        }
        REQUIRE(v[2]>=-432.15f);
    }
    REQUIRE(!bpl_metro_bends(&dry,&grid,210,(float[]){-201,59,-435},-196,-401,&x,&z));
    REQUIRE(!bpl_metro_bends(&dry,&grid,210,(float[]){-205,64.62f,-435},-196,-401,&x,&z));
    return 0;
}
static int corner_tests(void){
    REQUIRE(!metro_bend_tests());
    const float p[]={4,0,5};
    float top[]={4,1.35f,3};
    REQUIRE(bpl_descent(top,p));
    low_ceiling=1;REQUIRE(!bpl_descent(top,p));low_ceiling=0;
    floor_missing=1;REQUIRE(!bpl_descent(top,p));floor_missing=0;
    REQUIRE(!bpl_descent((float[]){4,3,3},p));
    REQUIRE(!bpl_descent(top,(float[]){4,.5f,5}));
    BPWProgress progress={0};
    char body[2];
    for(unsigned f=1;f<=156;f++)REQUIRE(!bpw_stalled(&progress,body,p,f));
    REQUIRE(bpw_stalled(&progress,body,p,157));
    REQUIRE(!bpw_stalled(&progress,body,(float[]){4,1.1f,5},158));
    REQUIRE(!bpw_stalled(&progress,body+1,p,159));
    for(unsigned f=160;f<500;f++)
        REQUIRE(!bpw_stalled(&progress,body+1,(float[]){4,0,5-.03f*(f-160)},f));
    REQUIRE(!bpw_stalled(&progress,body+1,p,520));
    BPLState initial={.n=2,.point={4,0,11},.path={{4,0,11},{4,0,14}}};
    BPLState a=initial;
    floor_missing=1;
    REQUIRE(!bpl_bridge(0,&a,p,1) && a.n==2);
    floor_missing=0;
    corner_gate=2; /* Last stretch blocked beyond the local probes. */
    REQUIRE(!bpl_bridge(0,&a,p,2) && !memcmp(a.path,initial.path,sizeof a.path));
    corner_gate=1;
    REQUIRE(bpl_bridge(0,&a,p,3) && a.n==4);
    REQUIRE(a.path[0][2]<7 && a.path[1][2]>7);
    REQUIRE(!memcmp(a.path+2,initial.path,2*sizeof a.path[0]));
    a=initial;corner_gate=0;
    REQUIRE(!bpl_bridge(1,&a,p,3)); /* shared frame budget */
    REQUIRE(bpl_bridge(1,&a,p,4) && a.n==3 && a.path[1][2]==11);
    a.n=2*(BPL_STEPS+1)-1;
    REQUIRE(!bpl_bridge(0,&a,p,5));
    /* A wall at x=10 with an opening only on one side. Prefer the
       wrong side initially and require a validated far landing. */
    float edge[]={9.7f,0,10};
    for(fence=1;fence<=2;fence++){
        BPWPath path={0};
        REQUIRE(bpw_find(&path,edge,1,0,.3f,fence==1?1:-1));
        REQUIRE(path.n==4 && path.path[3][0]>11);
        REQUIRE(fence==1?path.path[3][2]>14:path.path[3][2]<6);
        for(int k=0;k<3;k++)REQUIRE(path.path[k][0]<9.5f);
    }
    BPWPath closed={0};
    REQUIRE(!bpw_find(&closed,edge,1,0,.3f,1) && !closed.n);
    fence=0;floor_missing=1;
    REQUIRE(!bpw_find(&closed,edge,1,0,.3f,-1) && !closed.n);
    floor_missing=0;
    BPWSearch search;
    fence=4;
    REQUIRE(!bpw_find(&closed,edge,1,0,.3f,1));
    bpw_begin(&search,edge,1,0,.3f,1);
    REQUIRE(bpw_search(&search,&closed,1)==0 && search.head==1 && !closed.n);
    int status=0;
    while(!status)status=bpw_search(&search,&closed,4);
    REQUIRE(status==1 && closed.n<=BPW_MAX && closed.path[0][0]<edge[0]);
    REQUIRE(closed.path[closed.n-1][0]>11 && closed.path[closed.n-1][2]>14);
    for(int k=0;k<closed.n;k++)
        REQUIRE(bf_floor_link(k?closed.path[k-1]:edge,closed.path[k]));
    fence=3;closed.n=0;
    bpw_begin(&search,edge,1,0,.3f,1);
    REQUIRE(bpw_search(&search,&closed,BPW_CELLS+40)==-1 && !closed.n);
    fence=5;
    bpw_begin(&search,edge,1,0,.3f,1);
    REQUIRE(!bpw_search(&search,&closed,16));
    REQUIRE(bpw_search(&search,&closed,40)==1);
    REQUIRE(closed.n<BPW_MAX && closed.path[closed.n-1][2]>31);
    for(int k=0;k<closed.n;k++)REQUIRE(bf_floor_link(k?closed.path[k-1]:edge,closed.path[k]));
    fence=0;
    /* Missing platform. Only a reachable, dry surface at the soldier's
       actual height may terminate the local search. */
    BPNCell cells[6*12*12]={0};
    BPNMap map={12,12,12*12*6,0,0,1,1,cells};
    int slot=(5*12+4)*6;
    cells[slot]=(BPNCell){.y=1,.links=1};
    cells[slot+1]=(BPNCell){.y=0,.links=BPN_WATER|1};
    REQUIRE(!bpw_mapped(&map,p));
    cells[slot+2]=(BPNCell){.y=0,.links=1};
    REQUIRE(bpw_mapped(&map,p));
    REQUIRE(!bpw_mapped(&map,(float[]){-2,0,5}));
    REQUIRE(bpw_no_path("XP0_Metro_ConquestLarge0",0));
    REQUIRE(!bpw_no_path("XP0_Metro_ConquestLarge0",1));
    REQUIRE(!bpw_no_path("MP_Prison_ConquestLarge0",0));
    REQUIRE(!bpw_yield_side(120,132,10,2));
    REQUIRE(!bpw_yield_side(150,162,10,1));
    REQUIRE(!bpw_yield_side(150,180,10,2));
    REQUIRE(!bpw_yield_side(150,149,10,2));
    REQUIRE(bpw_yield_side(150,162,10,2));
    REQUIRE(!bpw_connected(&map,p,2));
    cells[slot+2].links|=8;
    REQUIRE(bpw_connected(&map,p,2));
    cells[(10*12+4)*6+5]=(BPNCell){.y=0,.links=1};
    bpw_begin(&search,p,1,0,0,1);
    search.rejoin=&map;search.live=0;closed.n=0;
    REQUIRE(bpw_search(&search,&closed,BPW_CELLS+1)==1 && closed.n==4);
    REQUIRE(bpw_mapped(&map,closed.path[closed.n-1]));
    bpw_begin(&search,p,1,0,0,1);
    REQUIRE(!search.rejoin && search.exits==1);
    search.rejoin=&map;search.live=0;search.exits=2;closed.n=0;
    REQUIRE(bpw_search(&search,&closed,BPW_CELLS+1)==-1 && !closed.n);
    cells[(10*12+4)*6+5].links|=8;
    bpw_begin(&search,p,1,0,0,1);
    search.rejoin=&map;search.live=0;search.exits=2;
    REQUIRE(bpw_search(&search,&closed,BPW_CELLS+1)==1 && closed.n==4);
    bpw_begin(&search,p,1,0,0,1);
    search.rejoin=&map;search.live=0;closed.n=0;floor_missing=1;
    REQUIRE(bpw_search(&search,&closed,BPW_CELLS+1)==-1 && !closed.n);
    floor_missing=0;
    return 0;
}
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
/* Exercise the shipping string puller as well as the worker's raw path.
   A wing must remain on its own side at both cuts, even with a clear ray. */
static int metro_wing(BPNWork *work,const float *from,const float *to,int sign){
    BPNPath path={.start=nav_nearest_node(g_nav,from[0],from[1],from[2]),
                  .end=nav_nearest_node(g_nav,to[0],to[1],to[2])};
    BPAFront front={.enabled=1,.wing=bpn_wing(from,to,sign)};
    int n=bpa_plan(&bpn_map,&path,&front,work);
    REQUIRE(n>4 && front.wingUsed==sign && path.nodes[n-1]==path.end);
    float route[3*BOT_PATH_MAX];
    int count=bp_nav_smooth(g_nav,bpn_path_ray(),from[0],from[1],from[2],path.nodes,n,
                            route,BOT_PATH_MAX,path.first);
    int passed=0;
    const float *a=from;
    for(int j=0;j<count;j++){
        float *b=route+3*j;
        float u=bpn_forward(&front.wing,a),v=bpn_forward(&front.wing,b);
        for(int cut=0;cut<2;cut++){
            float at=(cut?.70f:.38f)*front.wing.length;
            if(u>=at || v<at)continue;
            float side=bpn_lateral(&front.wing,a);
            side+=(bpn_lateral(&front.wing,b)-side)*(at-u)/(v-u);
            REQUIRE(side>7);
            passed|=1<<cut;
        }
        a=b;
    }
    REQUIRE(passed==3 && fabsf(a[1]-to[1])<1.5f);
    return 0;
}
static int metro_paths(void){
    if(!bpn_metro_grid(g_nav))return 0;
    static BPNWork work;
    NavGrid other=*g_nav;
    other.level[0]='A';
    REQUIRE(!bpn_metro_grid(&other));
    other=*g_nav;other.x0+=2;
    REQUIRE(!bpn_metro_grid(&other));
    const float home[]={-197.79f,64.69f,-528.64f},goal[]={-196.3f,64.62f,-400.93f};
    const float otherEnd[]={-184.62f,59.26f,-283.32f};
    for(int sign=-1;sign<=1;sign+=2){
        REQUIRE(!metro_wing(&work,home,goal,sign) && !metro_wing(&work,goal,home,sign));
        REQUIRE(!metro_wing(&work,otherEnd,goal,sign) && !metro_wing(&work,goal,otherEnd,sign));
    }
    const float from[][3]={{-165,64.45f,-514.90f},{-157,64.45f,-515.10f},
        {-168,64.45f,-515.40f},{-161,64.45f,-519.50f},{-140,64.4f,-524.4f},
        {-161,64.4f,-531.6f},{-161,64.4f,-540.4f},{-169.1f,64.4f,-515.4f},{-154.6f,64.4f,-515.2f}};
    float p[]={-165,64.45f,-516},q[]={-165,64.45f,-505};
    REQUIRE(bpn_metro_face(p,q,0) && !bpn_metro_face(q,p,0));
    REQUIRE(!nav_segment_clear(bpn_path_ray(),p,q) && nav_segment_clear(bpn_path_ray(),q,p));
    const float blocked[][4]={{-232,64.29f,-504.07f,-242},{-199,65.03f,-520.9f,-195}};
    for(int k=0;k<2;k++){
        const float *b=blocked[k];
        float u[]={b[0],b[1],b[2]-2},v[]={b[0],b[1],b[2]+3};
        REQUIRE(bpn_metro_face(u,v,0) && !bpn_metro_face(v,u,0));
        REQUIRE(!nav_segment_clear(bpn_path_ray(),u,v));
        u[1]=v[1]=60;
        REQUIRE(!bpn_metro_face(u,v,0) && nav_segment_clear(bpn_path_ray(),u,v));
        u[1]=v[1]=b[1];u[0]=v[0]=b[3];
        REQUIRE(!bpn_metro_face(u,v,0) && nav_segment_clear(bpn_path_ray(),u,v));
        BPNPath walk={.start=nav_nearest_node(g_nav,b[0],b[1],b[2]-6),
                      .end=nav_nearest_node(g_nav,b[0],b[1],b[2]+8)};
        int n=bpn_route(&bpn_map,&walk,&work);
        REQUIRE(n>2 && !walk.swam && !walk.leg);
        for(int j=1;j<n;j++){
            bpn_pos(&bpn_map,walk.nodes[j-1],u);bpn_pos(&bpn_map,walk.nodes[j],v);
            REQUIRE(!bpn_metro_face(u,v,0));
        }
    }
    for(int sign=-1;sign<=1;sign+=2){
        float side[]={p[0]+14*sign,p[1],p[2]};
        REQUIRE(!nav_segment_clear(bpn_path_ray(),p,side) && nav_segment_clear(bpn_path_ray(),side,p));
        side[2]=-540;
        REQUIRE(nav_segment_clear(bpn_path_ray(),p,side));
    }
    p[1]=q[1]=59;
    REQUIRE(nav_segment_clear(bpn_path_ray(),p,q));
    for(int i=0;i<(int)(sizeof from/sizeof from[0]);i++){
        const float *a=from[i];
        BPNPath path={.start=nav_nearest_node(g_nav,a[0],a[1],a[2]),
                      .end=nav_nearest_node(g_nav,goal[0],goal[1],goal[2])};
        BPAFront front={.enabled=1,.role=BP_SPLIT,.siege=1,.wing=bpn_wing(home,goal,1)};
        int n=bpa_plan(&bpn_map,&path,&front,&work);
        REQUIRE(n>4 && path.nodes[n-1]==path.end);
        if(i==4 || i==6)REQUIRE(front.wingUsed==1);
        float route[3*BOT_PATH_MAX];
        int count=bp_nav_smooth(g_nav,bpn_path_ray(),a[0],a[1],a[2],path.nodes,n,route,BOT_PATH_MAX,path.first);
        REQUIRE(count>0);
        int passed=0;
        for(int j=0;j<count;j++){
            float *b=route+3*j;
            REQUIRE(!bpn_metro_face(a,b,0));
            if(a[2]<-514.64f && b[2]>=-514.64f){
                passed=1;
                float x=a[0]+(b[0]-a[0])*(-514.64f-a[2])/(b[2]-a[2]);
                if(front.wingUsed)REQUIRE(x>-150 && x<-145);
                printf("Metro approach %d wing %d crosses X %.2f\n",i,front.wingUsed,x);
            }
            a=b;
        }
        REQUIRE(passed);
    }
    return 0;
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
    REQUIRE(!metro_paths());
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
    REQUIRE(!corner_tests());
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
    BPNPath recent={0};
    bpn_note_jam(0,pos);bpn_costs(&recent,pos);
    REQUIRE(!recent.jams);
    bpn_note_jam(1,pos);bpn_costs(&recent,pos);
    REQUIRE(recent.jams==1 && bpn_jam_cost(&recent,pos)>0);
    REQUIRE(!bpn_jam_cost(&recent,(float[]){0,4,0}));
    host.frame+=1400;bpn_costs(&recent,pos);
    REQUIRE(!recent.jams);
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
    /* A formerly blocked connection is usable only after two clean checks.
       Re-closure while a worker's path is in flight must reject it. */
    host.botCount=1;bpo_epoch=bpn_map.serial;
    BPOEdge *edge=bpo_edges;
    *edge=(BPOEdge){.a=60,.b=66,.d=0,.next=host.frame,.until=host.frame+1500};
    wall_closed=1;bpo_tick();REQUIRE(!edge->hits && !edge->open);
    wall_closed=0;floor_missing=1;host.frame=edge->next;
    bpo_tick();REQUIRE(!edge->hits);
    floor_missing=0;low_ceiling=1;host.frame=edge->next;
    bpo_tick();REQUIRE(!edge->hits);
    low_ceiling=0;host.frame=edge->next;
    bpo_tick();REQUIRE(edge->hits==1 && !edge->open && !bpn_changed);
    host.frame=edge->next;bpo_tick();REQUIRE(edge->open && bpn_changed==2);
    bpn_pump();REQUIRE(bpn_step(&bpn_map,60,0)==66 && nav_step_node(g_nav,60,0)!=66);
    REQUIRE(bpn_plan(0,pos,22,0,0)==-1 && drain());
    REQUIRE(bpn_plan(0,pos,22,0,0)==1);
    REQUIRE(bpn_plan(0,pos,22,0,0)==-1 && drain());
    wall_closed=1;
    REQUIRE(bpn_plan(0,pos,22,0,0)==0 && !edge->open);
    bpn_pump();REQUIRE(bpn_step(&bpn_map,60,0)<0);
    wall_closed=0;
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
            BPNTask *exit=&bpn_exits[j].task;
            exit->exit=(BPLQuery){.root=0,.goal={22,0,0}};
            bpn_post(a,0);bpn_post(b,1);bpn_post(exit,2);
        }
        REQUIRE(drain() && !bad);
        for(int j=0;j<MAX_BOTS;j++){
            BPNTask *a=&bpn_paths[j].task,*b=&bpn_tactics[j].task;
            REQUIRE(a->state==2 && a->result==2+j%23 && b->state==2 && b->result>=14);
            BPNTask *exit=&bpn_exits[j].task;
            REQUIRE(exit->state==2 && exit->result>1 && exit->exit.path[0]==0);
            InterlockedExchange(&exit->state,0);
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
