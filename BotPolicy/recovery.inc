/* Local escape before the normal stuck timeout. Use a short, level walkable
   segment. Never alter the saved order or the engine's trapped timer. */
#include "route_model.h"
static int bp_active;
static BFRouter bf_router;
static NavGrid *bf_grid;
static unsigned bf_last;
#include "shot_check.inc"
typedef struct {
    float obs[BF_DIM],start[3],tx,tz;
    char *life;
    unsigned due;
} BFResult;
static BFResult bf_pending[MAX_BOTS];
static void bf_review_route(int i,BotDrive *d){
    unsigned f=H->frame;
    NavGrid *grid=g_navBuilding?NULL:g_nav;
    if(grid!=bf_grid || f<bf_last){
        bf_router_reset(&bf_router);
        memset(bf_pending,0,sizeof bf_pending);
        bf_grid=grid;
    }
    bf_last=f;
    BFResult *m=bf_pending+i;
    if(!m->due)return;
    if(!bp_active || d->enemy || d->manual || d->mode!=3 || g_hold[i] || g_inCover[i] ||
       g_gliding[i] || g_giveOn[i] || g_boardUntil[i] || g_reviving[i] ||
       m->life!=player_soldier(H->bots[i]) || hypotf(m->tx-d->tx,m->tz-d->tz)>8 ||
       f>m->due+4){m->due=0;return;}
    if(f<m->due)return;
    m->due=0;
    float p[3];
    if(player_vehicle(H->bots[i]) || !safe_read(m->life+OFF_SOLDIER_POS,p,12) ||
       !sane_pos(p) || fabsf(p[1]-m->start[1])>4)return;
    float moved=hypotf(p[0]-m->start[0],p[2]-m->start[2]);
    float progress=hypotf(m->tx-m->start[0],m->tz-m->start[2])-hypotf(m->tx-p[0],m->tz-p[2]);
    if(moved<=24 && bf_learn(&bf_router,m->obs,bf_route_result(moved,progress)))
        bot_log("field: detour b=%d moved=%.2f forward=%.2f examples=%u",i,moved,progress,bf_router.examples);
}
typedef struct {
    char *body;
    float start[3],way[3];
    unsigned next,until,attempt;
    unsigned failed[3],cursor;
    float blocked[3][3];
} BFExit;
static BFExit bf_exit[MAX_BOTS];
static int bf_exiting(int i){return bf_exit[i].until>H->frame;}
static int bf_floor_link(const float *a,const float *b){
    if(fabsf(a[1]-b[1])>1.2f)return 0;
    float aa[]={a[0],a[1]+.53f,a[2]},bb[]={b[0],b[1]+.53f,b[2]};
    if(!bf_line_open(aa,bb))return 0;
    float len=hypotf(b[0]-a[0],b[2]-a[2]);
    if(len<1)return 0;
    for(int sign=-1;sign<=1;sign+=2){
        float dx=sign*.24f*(b[2]-a[2])/len,dz=sign*.24f*(a[0]-b[0])/len;
        float left[]={aa[0]+dx,aa[1]+.35f,aa[2]+dz},right[]={bb[0]+dx,bb[1]+.35f,bb[2]+dz};
        if(!bf_line_open(left,right))return 0;
    }
    aa[1]+=.81f;bb[1]+=.81f;
    if(!bf_line_open(aa,bb))return 0;
    float mid[]={(a[0]+b[0])*.5f,(a[1]+b[1])*.5f+.9f,(a[2]+b[2])*.5f};
    float down[]={mid[0],mid[1]-1.85f,mid[2]};
    return ray_hit(mid,down,NULL,NULL)>0;
}
static void bf_unstick(int i,char *so,BotDrive *d,const float *p,float *x,float *z){
    BFExit *u=bf_exit+i;unsigned f=H->frame;
    if(!g_nav||g_navBuilding||d->manual||d->mode!=3||d->enemy||g_hold[i]||g_boardUntil[i]||
       g_giveOn[i]||g_gliding[i]||g_inCover[i]||g_reviving[i]||g_aimPtOn[i]||
       hypotf(p[0]-d->tx,p[2]-d->tz)<4.3f||player_vehicle(H->bots[i])){
        u->body=NULL;u->until=0;return;
    }
    if(u->body!=so || u->until>f+118){
        *u=(BFExit){.body=so,.next=f+113+i%23};
        memcpy(u->start,p,12);return;
    }
    float moved=hypotf(p[0]-u->start[0],p[2]-u->start[2]);
    if(u->until){
        int reached=bp_metres(p,u->way)<.85f;
        if(reached || f>=u->until || (u->until-f<45 && moved<.25f)){
            if(!reached && moved<.8f){
                unsigned k=u->cursor++%3;
                memcpy(u->blocked[k],u->way,12);u->failed[k]=f;
            }
            bot_log("field: escape_end b=%d moved=%.2f reached=%d",i,moved,reached);
            u->until=0;u->next=f+65;g_pathN[i]=g_pathAt[i]=0;
            memcpy(u->start,p,12);
        }else{*x=u->way[0];*z=u->way[2];}
        return;
    }
    if(moved>1.65f && f-g_trapAt[i]<220){
        u->next=f+111+i%23;u->attempt=0;memcpy(u->start,p,12);return;
    }
    if(f<u->next || f-g_trapAt[i]<110 || H->frame<d->vaultUntil)return;
    static unsigned spent;
    if(f==spent)return;
    spent=f;u->next=f+52;
    float angle=atan2f(*x-p[0],*z-p[2]);
    int sign=(i+u->attempt++)%2?1:-1;
    typedef struct {float pos[3],obs[BF_DIM];double score;} Option;
    Option options[12];int n=0;
    for(int k=0;k<12;k++){
        float t=angle+sign*(k%2?1:-1)*(k<8?1.03f+.67f*(k/2):1.5f+1.23f*((k-8)/2)),q[3];
        float step=k<8?4.2f:2.1f;
        if(!nav_snap(g_nav,p[0]+step*sinf(t),p[1],p[2]+step*cosf(t),q))continue;
        float r=bp_metres(q,p);
        if(!(r>=1.55f && r<=5.85f) || fabsf(p[1]-q[1])>1.2f)continue;
        int node=nav_nearest_node(g_nav,q[0],q[1],q[2]);
        if(node<0 || !g_nav->edges[node] || (g_nav->flags[node]&NAV_WATER))continue;
        float dx=q[0]-p[0],dz=q[2]-p[2];
        float length=hypotf(dx,dz);
        if(length<1.55f)continue;
        int repeat=0;
        for(int h=0;h<3;h++)if(u->failed[h] && f-u->failed[h]<390){
            float ax=u->blocked[h][0]-p[0],az=u->blocked[h][2]-p[2];
            if(ax*dx+az*dz>.84f*length*hypotf(ax,az))repeat=1;
        }
        if(repeat)continue;
        float dest=atan2f(d->tx-p[0],d->tz-p[2]),a=atan2f(dx,dz);
        float open=__builtin_popcount((unsigned)g_nav->edges[node])/8.f;
        float obs[BF_DIM]={1,cosf(a-angle),sinf(a-angle),cosf(a-dest),open,
            fabsf(p[1]-q[1])/1.2f,r/6,fminf(1,u->attempt/3.f),open*cosf(a-dest)};
        double score=bp_active?bf_rank(&bf_router,obs):0;
        if(u->attempt>1 && bp_metres(q,u->way)<2.2f)score-=4;
        score+=.20f*open+.09f*length;
        int j=n++;
        while(j>0 && options[j-1].score<score){options[j]=options[j-1];j--;}
        memcpy(options[j].pos,q,12);memcpy(options[j].obs,obs,sizeof obs);options[j].score=score;
    }
    for(int j=0;j<n;j++){
        float *q=options[j].pos;
        if(!bf_floor_link(p,q))continue;
        if(bp_active){
            BFResult *m=bf_pending+i;
            memcpy(m->obs,options[j].obs,sizeof m->obs);memcpy(m->start,p,12);
            m->tx=d->tx;m->tz=d->tz;m->due=f+180;m->life=so;
        }
        memcpy(u->way,q,12);memcpy(u->start,p,12);u->until=f+94;
        *x=q[0];*z=q[2];d->sideUntil=d->backUntil=0;
        d->progAt=f;d->px=p[0];d->pz=p[2];
        bot_log("field: escape_start b=%d attempt=%u",i,u->attempt);
        return;
    }
}
