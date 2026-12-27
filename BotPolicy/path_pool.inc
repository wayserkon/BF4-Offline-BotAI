/* The main thread is the only producer and consumer. A slot belongs to
   one worker between publish (1) and finish (2). Neither the engine nor
   the mutable live NavGrid is accessible through worker inputs. */
#include "path_search.h"
#include "egress.h"
#include "approach.h"
#ifdef BF_SPATIAL_LIVE
static void bpa_capture(int,const float *,BPAFront *);
static void bpa_commit(int,const BPAFront *);
static void bpo_blast(const float *);
static void bpo_links(int);
static int bpo_validate(int,int);
#endif
int bp_nav_smooth(const NavGrid *,NavRayFn,float,float,float,const int *,int,float *,int,unsigned long long);
static char *player_vehicle(char *);
typedef struct {
    float p[3],flags[2][3],friendPos[3],dangerPos[3],hp,owner[2],crowd;
    int root,reported;
    unsigned seed;
    float ally[MAX_BOTS][3],report[MAX_BOTS][3];
    int allies,reports;
    float meeting[3];
    int regroup;
    int node[12];float score[12];
} BPNScene;
typedef struct {
    volatile LONG state;
    unsigned serial,at;
    int tactical,result;
    BPAFront front;
    union {BPNPath path;BPNScene scene;BPLQuery exit;};
} BPNTask;
typedef struct {
    BPNTask task;
    char *life;
    int side,flag[2],sq;
    float dest[3],origin[3];
} BPNSlot;
enum {BPN_THREADS=4,BPN_QUEUE=3*MAX_BOTS};
static BPNMap bpn_map;
/* Main-thread history. Copy only recent repeated stalls into path requests.
   A single blocked entrance is still usable when no alternative exists. */
typedef struct {float p[3];unsigned at;int slot,hits;} BPNJam;
static BPNJam bpn_jams[32];
static BPNWatch bpn_watchers[MAX_BOTS];
static void bpn_note_jam(int i,const float *p){
    int k=0;unsigned f=H->frame;
    for(int j=0;j<32;j++){
        BPNJam *q=bpn_jams+j;
        if(q->at && f-q->at<1350 && fabsf(q->p[1]-p[1])<1.5f && bpl_range(q->p,p)<4.5f){
            if(q->slot!=i || f-q->at>350){q->hits++;q->slot=i;q->at=f;}
            return;
        }
        if(q->at<bpn_jams[k].at)k=j;
    }
    bpn_jams[k]=(BPNJam){.at=f,.slot=i,.hits=1};
    memcpy(bpn_jams[k].p,p,12);
}
static void bpn_costs(BPNPath *a,const float *p){
    a->jams=0;
    for(int j=0;j<32 && a->jams<8;j++){
        BPNJam *q=bpn_jams+j;unsigned age=H->frame-q->at;
        if(q->hits<2 || age>=1350 || bpl_range(p,q->p)>50)continue;
        float *c=a->jam[a->jams++];
        memcpy(c,q->p,12);
        c[3]=fminf(1.45f,.32f*q->hits)*(1-age/1350.f);
    }
}
static BPNSlot bpn_paths[MAX_BOTS],bpn_tactics[MAX_BOTS],bpn_exits[MAX_BOTS];
static HANDLE bpn_signal,bpn_threads[BPN_THREADS];
static BPNTask *bpn_queue[BPN_QUEUE];
static CRITICAL_SECTION bpn_lock;
static unsigned bpn_read,bpn_write;
static volatile LONG bpn_busy,bpn_quit;
static int bpn_count,bpn_booted,bpn_cursor;
static unsigned bpn_ok,bpn_reject,bpn_timeout,bpn_orders,bpn_skip,bpn_tasks,bpn_y;
static unsigned bpn_miss[4];
static unsigned bpn_water,bpn_leg;
static int bpn_dirty[96],bpn_changed,bpn_sweep;
static int bpn_assess(const BPNMap *,BPNScene *);
static DWORD WINAPI bpn_thread(void *arg){
    BPNWork *w=(BPNWork *)arg;
    for(;;){
        if(WaitForSingleObject(bpn_signal,INFINITE)!=WAIT_OBJECT_0 || InterlockedCompareExchange(&bpn_quit,0,0))break;
        EnterCriticalSection(&bpn_lock);
        BPNTask *t=bpn_queue[bpn_read++%BPN_QUEUE];
        LeaveCriticalSection(&bpn_lock);
        t->result=t->tactical==2?bpl_find(&bpn_map,&t->exit,w):
            t->tactical?bpn_assess(&bpn_map,&t->scene):bpa_plan(&bpn_map,&t->path,&t->front,w);
        InterlockedExchange(&t->state,2);
        InterlockedDecrement(&bpn_busy);
    }
    free(w);
    return 0;
}
static void bpn_stop(void){
    if(!bpn_signal)return;
    InterlockedExchange(&bpn_quit,1);
    ReleaseSemaphore(bpn_signal,bpn_count,NULL);
    for(int j=0;j<bpn_count;j++){
        WaitForSingleObject(bpn_threads[j],INFINITE);
        CloseHandle(bpn_threads[j]);
    }
    CloseHandle(bpn_signal);DeleteCriticalSection(&bpn_lock);
    bpn_signal=NULL;bpn_count=0;
    free(bpn_map.v);bpn_map=(BPNMap){0};
}
static void bpn_start(void){
    bpn_booted=1;
    SYSTEM_INFO si;GetSystemInfo(&si);
    int wanted=si.dwNumberOfProcessors>=12?4:si.dwNumberOfProcessors>=6?3:si.dwNumberOfProcessors>=4?2:1;
    char opt[16];DWORD n=GetEnvironmentVariableA("BF4_AI_WORKERS",opt,sizeof opt);
    if(n==1 && opt[0]>='0' && opt[0]<='4')wanted=opt[0]-'0';
    if(!wanted)return;
    bpn_signal=CreateSemaphoreA(NULL,0,BPN_QUEUE+BPN_THREADS,NULL);
    if(!bpn_signal)return;
    InitializeCriticalSection(&bpn_lock);
    while(bpn_count<wanted){
        BPNWork *w=malloc(sizeof *w);
        if(!w)break;
        HANDLE h=CreateThread(NULL,0,bpn_thread,w,0,NULL);
        if(!h){free(w);break;}
        bpn_threads[bpn_count++]=h;
    }
    bot_log("jobs: workers=%d",bpn_count);
}
static int bpn_ready(void){
    return bpn_count && g_nav && !g_navBuilding && bpn_map.v &&
        bpn_map.serial==g_nav->serial && bpn_cursor==bpn_map.n;
}
static void bpn_refresh(int i){
    bpn_map.v[i]=(BPNCell){0};
    bpn_copy_mode(&bpn_map,g_nav,i,1);
    if(!bpn_map.v[i].links)return;
    unsigned tag=0;
    if(g_surveyFor==g_nav->serial && g_roadMask && g_roadMask[i]<=2)tag=g_roadMask[i];
    if(g_treeFor==g_nav->serial && g_treeCursor<0 && g_treeDist && g_treeDist[i]<=12)tag|=4;
    bpn_map.v[i].links|=tag<<24;
#ifdef BF_SPATIAL_LIVE
    if(bpn_cursor==bpn_map.n)bpo_links(i);
#endif
    bpn_filter_face(&bpn_map,g_nav,i);
}
/* The host pulls later segments against its original graph. Guard both
   infantry rays (knee and chest) in addition to the worker's first mask. */
static int bpn_metro_ray(const float *p,const float *q,float *hit,float *normal){
    if(!hit && !normal && (bpn_metro_face(p,q,.6f) || bpn_metro_face(p,q,1.4f)))return 1;
    return nav_ray(p,q,hit,normal);
}
static inline NavRayFn bpn_path_ray(void){
    return bpn_metro_grid(g_nav)?bpn_metro_ray:nav_ray;
}
static void bpn_pump(void){
    if(!g_nav || g_navBuilding || !g_brain || g_nav->serial!=bpn_post_serial)return;
    if(!bpn_booted)bpn_start();
    if(!bpn_count)return;
    if(bpn_map.serial!=g_nav->serial || !bpn_map.v){
        if(InterlockedCompareExchange(&bpn_busy,0,0))return;
        free(bpn_map.v);bpn_map=(BPNMap){0};
        memset(bpn_paths,0,sizeof bpn_paths);memset(bpn_tactics,0,sizeof bpn_tactics);
        memset(bpn_exits,0,sizeof bpn_exits);
        memset(bpn_jams,0,sizeof bpn_jams);
        memset(bpn_watchers,0,sizeof bpn_watchers);
        bpn_cursor=bpn_changed=bpn_sweep=0;
        if(!bpn_init(&bpn_map,g_nav)){bpn_stop();return;}
    }
    if(bpn_cursor<bpn_map.n){
        double start=perf_now_ms();
        do{
            int end=bpn_cursor+1536;
            if(end>bpn_map.n)end=bpn_map.n;
            while(bpn_cursor<end)bpn_refresh(bpn_cursor++);
        }while(bpn_cursor<bpn_map.n && perf_now_ms()-start<.30);
        if(bpn_cursor==bpn_map.n)bot_log("jobs: ready %s nodes=%d",g_navName,bpn_cursor);
    }else if(!InterlockedCompareExchange(&bpn_busy,0,0)){
        /* Only the server thread can publish a job. This is a quiescent
           point for the graph. Recheck rejected links first, then slowly
           pick up reopened doors and expired temporary blocks. */
        while(bpn_changed)bpn_refresh(bpn_dirty[--bpn_changed]);
        int stop=bpn_sweep+256;
        if(stop>bpn_map.n)stop=bpn_map.n;
        while(bpn_sweep<stop)bpn_refresh(bpn_sweep++);
        if(bpn_sweep==bpn_map.n)bpn_sweep=0;
    }
    if(H->frame%600==0 && (bpg_trial || g_perf))
        bot_log("jobs: submitted=%u routes=%u fallback=%u late=%u tactics=%u stale=%u levels=%u",
            bpn_tasks,bpn_ok,bpn_reject,bpn_timeout,bpn_orders,bpn_skip,bpn_y);
    if(H->frame%600==0 && bpg_trial)
        bot_log("planner: limit=%u exhausted=%u changed=%u broken=%u swim=%u legs=%u",
            bpn_miss[0],bpn_miss[1],bpn_miss[2],bpn_miss[3],bpn_water,bpn_leg);
}
static void bpn_post(BPNTask *t,int tactical){
    t->at=H->frame;t->serial=bpn_map.serial;t->tactical=tactical;
    InterlockedExchange(&t->state,1);InterlockedIncrement(&bpn_busy);
    EnterCriticalSection(&bpn_lock);
    bpn_queue[bpn_write++%BPN_QUEUE]=t;
    LeaveCriticalSection(&bpn_lock);
    ReleaseSemaphore(bpn_signal,1,NULL);bpn_tasks++;
}
static int bpn_fresh(const BPNSlot *s,char *so,const float *p,unsigned ttl){
    return s->life==so && s->task.serial==g_nav->serial && H->frame-s->task.at<=ttl &&
        hypotf(p[0]-s->origin[0],p[2]-s->origin[2])<3.0f && fabsf(p[1]-s->origin[1])<1.5f;
}
/* Revalidate dynamic changes and run engine string pulling on the game thread. */
static int bpn_plan(int i,const float *p,float x,float y,float z){
    if(!bpn_ready() || DRIVE(i)->mode!=3 || DRIVE(i)->manual || DRIVE(i)->enemy ||
       H->frame<g_roadUntil[i] || nav_path_mask() || !isfinite(x+z) ||
       hypotf(x-p[0],z-p[2])<6)return 0;
    BPNSlot *s=bpn_paths+i;
    BPNTask *t=&s->task;BPNPath *a=&t->path;
    LONG state=InterlockedCompareExchange(&t->state,0,0);
    if(state==1){
        if(H->frame-t->at<=3)return -1;
        bpn_timeout++;return 0;
    }
    char *so=player_soldier(H->bots[i]);
    if(!so || player_vehicle(H->bots[i]))return 0;
    if(state==2){
        InterlockedExchange(&t->state,0);
        int n=t->result;
        int cause=n>1?2:a->expanded>=BPN_LIMIT?0:1;
        if(n>1 && bpn_fresh(s,so,p,8) && hypotf(x-s->dest[0],z-s->dest[2])<1.4f &&
           isfinite(y)==isfinite(s->dest[1]) && (!isfinite(y) || fabsf(y-s->dest[1])<1.2f) &&
           nav_nearest_node(g_nav,x,y,z)==a->end && t->at>=g_replanAt){
            int ok=1;
            cause=3;
            for(int k=1;k<n && ok;k++){
                int u=a->nodes[k-1],v=a->nodes[k];
                int step=v/6-u/6;ok=0;
                for(int d=0;d<8;d++)if(step==bpn_x[d]+bpn_z[d]*g_nav->w && nav_step_node(g_nav,u,d)==v){
                    ok=1;break;
                }
#ifdef BF_SPATIAL_LIVE
                if(!ok)ok=bpo_validate(u,v);
#endif
                if(!ok && bpn_changed<=94){
                    bpn_dirty[bpn_changed++]=u;bpn_dirty[bpn_changed++]=v;
                }
            }
            if(ok){
                int count=bp_nav_smooth(g_nav,bpn_path_ray(),p[0],p[1],p[2],a->nodes,n,g_path[i],BOT_PATH_MAX,a->first);
                if(count>0){
#ifdef BF_SPATIAL_LIVE
                    bpa_commit(i,&t->front);
#endif
                    bpn_ok++;bpn_water+=a->swam;bpn_leg+=a->leg;return count;
                }
            }
        }
        bpn_miss[cause]++;
        if(bpg_trial && bpn_miss[cause]%10==1)
            bot_log("planner: reject=%d nodes=%d age=%u origin=%.1f,%.1f,%.1f target=%.1f,%.1f,%.1f",
                cause,a->expanded,H->frame-t->at,p[0],p[1],p[2],x,y,z);
        bpn_reject++;return 0;
    }
    a->start=nav_nearest_node(g_nav,p[0],p[1],p[2]);a->end=nav_nearest_node(g_nav,x,y,z);
    if(a->start<0 || a->end<0 || a->start==a->end || !bpn_map.v[a->start].links || !bpn_map.v[a->end].links)return 0;
    a->count=nav_get_blockers(&a->blocks[0][0],BPN_BLOCKS);
    bpn_costs(a,p);
    a->failed=bpn_recent(bpn_watchers+i,so,H->frame);
#ifdef BF_SPATIAL_LIVE
    bpa_capture(i,p,&t->front);
#endif
    a->allowLeg=1;
    s->life=so;memcpy(s->origin,p,12);s->dest[0]=x;s->dest[1]=y;s->dest[2]=z;
    bpn_post(t,0);
    return -1;
}
