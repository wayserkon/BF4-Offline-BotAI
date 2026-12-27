#ifndef BP_PATH_SEARCH
#define BP_PATH_SEARCH
#include "path_graph.h"
#include "passage_weights.h"
enum {BPN_LIMIT=12288,BPN_BUCKETS=32768,BPN_LENGTH=512,BPN_BLOCKS=64};
typedef struct {
    int id,parent,at; float cost,f;
} BPNEntry;
typedef struct {
    BPNEntry v[BPN_LIMIT];
    int seen[BPN_BUCKETS],heap[BPN_LIMIT],used,n;
} BPNWork;
/* Walking under a waypoint is not evidence that the whole floor is
   blocked. Remember only the failed direction of travel, per soldier. */
typedef struct {float p[3];int sign;} BPNTransition;
typedef struct {
    BPNTransition pending,failed;
    unsigned since,last,at;
    const void *life;
} BPNWatch;
static inline int bpn_watch(BPNWatch *s,const void *life,unsigned f,const float *p,const float *w){
    if(s->life!=life)*s=(BPNWatch){.life=life};
    if(s->failed.sign && f-s->at<900)return 0;
    int sign=w && w[1]>p[1]?1:-1;
    if(!w || fabsf(w[1]-p[1])<1.25f || hypotf(w[0]-p[0],w[2]-p[2])>2.6f){
        s->pending.sign=0;return 0;
    }
    float *base=s->pending.p;
    if(s->pending.sign!=sign || f-s->last>32 || fabsf(p[1]-base[1])>.55f ||
       hypotf(p[0]-base[0],p[2]-base[2])>3.5f){
        s->pending.sign=sign;memcpy(base,p,3*sizeof(float));s->since=f;
    }
    s->last=f;
    if(f-s->since<90)return 0;
    s->failed=s->pending;s->pending.sign=0;s->at=f;
    return 1;
}
static inline BPNTransition bpn_recent(const BPNWatch *s,const void *life,unsigned f){
    return s->life==life && f-s->at<900?s->failed:(BPNTransition){0};
}
static inline float bpn_transition_cost(const BPNTransition *bad,float y,const float *p){
    if(!bad->sign || (p[1]-y)*bad->sign<.16f || fabsf(y-bad->p[1])>1.2f)return 0;
    float dx=p[0]-bad->p[0],dz=p[2]-bad->p[2];
    return fmaxf(0,25-dx*dx-dz*dz);
}
typedef struct {
    int start,end,count;
    float blocks[BPN_BLOCKS][4];
    int nodes[BPN_LENGTH];
    uint64_t first;
    int expanded,allowLeg,leg,swam;
    int jams;
    float jam[8][4];
    BPNTransition failed;
} BPNPath;
static inline float bpn_jam_cost(const BPNPath *a,const float *p){
    float extra=0;
    for(int k=0;k<a->jams;k++){
        const float *c=a->jam[k];
        float x=fabsf(c[0]-p[0]),z=fabsf(c[2]-p[2]);
        if(x+z<7 && fabsf(c[1]-p[1])<1.65f)
            extra=fmaxf(extra,(7-x-z)*c[3]);
    }
    return extra;
}
static inline void bpn_quality(const BPNMap *m,int id,float *out){
    float x[12];
    memset(out,0,3*sizeof(float));
    if(!bpn_features(m,id,x))return;
    for(int k=0;k<3;k++){
        for(int j=0;j<12;j++)out[k]+=x[j]*bpn_w[3*j+k];
        out[k]=fminf(1,fmaxf(0,out[k]));
    }
}
static inline int bpn_block(const float *p,const float b[][4],int n){
    for(int i=0;i<n;i++){
        float x=p[0]-b[i][0],z=p[2]-b[i][2],r=b[i][3];
        if(fabsf(x)<r && fabsf(z)<r && fabsf(p[1]-b[i][1])<4 && x*x+z*z<r*r)return 1;
    }
    return 0;
}
static inline void bpn_put(BPNWork *w,int pos,int index){
    w->heap[pos]=index;w->v[index].at=pos;
}
static void bpn_push(BPNWork *w,int node,int prev,float cost,float heuristic){
    unsigned b=(node*2654435761u)>>17;
    while(w->seen[b] && w->v[w->seen[b]-1].id!=node)b=(b+1)&(BPN_BUCKETS-1);
    int i=w->seen[b]-1,at;
    if(i>=0){
        if(w->v[i].at<0 || w->v[i].cost<=cost)return;
        at=w->v[i].at;
    }else{
        if(w->used==BPN_LIMIT)return;
        i=w->used++;at=w->n++;w->seen[b]=i+1;
    }
    float f=cost+heuristic;
    w->v[i]=(BPNEntry){node,prev,at,cost,f};
    while(at>0){
        int p=(at-1)/2,v=w->heap[p];
        if(w->v[v].f<=f)break;
        bpn_put(w,at,v);at=p;
    }
    bpn_put(w,at,i);
}
static int bpn_pop(BPNWork *w){
    int k=w->heap[0],tail=w->heap[--w->n],pos=0;
    while(2*pos+1<w->n){
        int child=2*pos+1;
        if(child+1<w->n && w->v[w->heap[child+1]].f<w->v[w->heap[child]].f)child++;
        if(w->v[w->heap[child]].f>=w->v[tail].f)break;
        bpn_put(w,pos,w->heap[child]);pos=child;
    }
    if(w->n)bpn_put(w,pos,tail);
    w->v[k].at=-1;
    return k;
}
/* Cull impossible first-leg shortcuts before scheduling physics rays.
   Follow actual layer transitions, including a stair above a second floor. */
static int bpn_direct(const BPNMap *m,int u,int v){
    int x=u/6%m->w,z=u/6/m->w,gx=v/6%m->w,gz=v/6/m->w;
    int dx=abs(gx-x),dz=abs(gz-z),sx=x<gx?1:-1,sz=z<gz?1:-1,e=dx-dz;
    while(x!=gx || z!=gz){
        int twice=2*e,a=0,b=0;
        if(twice> -dz){e-=dz;a=sx;}
        if(twice<dx){e+=dx;b=sz;}
        int d=b>0?2-a:b<0?6+a:a>0?0:4;
        u=bpn_step(m,u,d);
        if(u<0 || (u!=v && (m->v[u].links&(1u<<26))))return 0;
        x+=a;z+=b;
    }
    return u==v;
}
/* A soft preference across a whole approach, measured from the shared
   home-to-front axis. Both ends may merge. Never remove a graph edge. */
typedef struct {
    float x,z,dx,dz,length,width;
    int sign,outside;
    float baseY,grade,spacing;
    int altitude;
} BPNWing;
static inline BPNWing bpn_wing(const float *home,const float *front,int sign){
    float x=front[0]-home[0],z=front[2]-home[2],d=hypotf(x,z);
    if(!sign || !isfinite(d) || d<28)return (BPNWing){0};
    return (BPNWing){home[0],home[2],x/d,z/d,d,fminf(26,.21f*d),sign,0,0,0,0,0};
}
static inline float bpn_lateral(const BPNWing *a,const float *p){
    return a->sign*((p[0]-a->x)*a->dz-(p[2]-a->z)*a->dx);
}
static inline float bpn_forward(const BPNWing *a,const float *p){
    return (p[0]-a->x)*a->dx+(p[2]-a->z)*a->dz;
}
/* A long order can cross more than one sector. Continue on the same
   flank past the first objective instead of falling back to the centre. */
static inline int bpn_next_leg(const BPNWing *first,const BPNWing *next,const float *p){
    if(!next->sign || (first->sign && first->sign!=next->sign))return 0;
    float along=bpn_forward(next,p);
    if(along< -23 || along>next->length-17 || fabsf(bpn_lateral(next,p))>50)return 0;
    if(first->sign && first->dx*next->dx+first->dz*next->dz<.35f)return 0;
    return !first->sign || bpn_forward(first,p)>=first->length-23;
}
static inline float bpn_wing_cost(const BPNWing *a,const float *p){
    float s=bpn_forward(a,p);
    if(s< -12 || s>a->length)return 0;
    /* Leaving a narrow side passage to rejoin the busy middle is costly.
       Once clear of it, the extra distance to the outer wall matters less.
       Fade only near the endpoints, so a stair beside the flag still counts. */
    float fade=fminf(1,fminf(s+12,a->length-s)/fminf(a->width,16));
    float side=bpn_lateral(a,p)/a->width;
    float elevation=0,space=0;
    if(a->altitude){
        float h=p[1]-(a->baseY+s*a->grade);
        elevation=.65f*fmaxf(0,fminf(1,.5f-a->altitude*h*.15f));
    }
    if(a->spacing)space=.35f*fminf(1,fabsf(bpn_lateral(a,p)-a->width-a->spacing)/7);
    /* For an outer descent, prefer stairs ahead over a shortcut that
       first turns behind the departure flag to change levels. */
    float back=a->outside && s<0?fminf(2,-s*.4f):0;
    return back+fade*(space+elevation+fminf(5,1.7f*fmaxf(0,1-side)+3*fmaxf(0,1-side/.38f)));
}
/* Preserve the original destination when returning an intermediate leg.
   A swim may end only at a connected dry exit, never in open water. */
static int bpn_search(const BPNMap *m,BPNPath *job,BPNWork *w,const BPNWing *wing){
    job->expanded=job->leg=job->swam=0;
    if((unsigned)job->jams>8)return 0;
    if((unsigned)job->start>=m->n || (unsigned)job->end>=m->n ||
       job->start==job->end || (unsigned)job->count>BPN_BLOCKS)return 0;
    float goal[3];bpn_pos(m,job->end,goal);
    float start[3];bpn_pos(m,job->start,start);
    float initial=hypotf(start[0]-goal[0],start[2]-goal[2]);
    float best=initial-18;
    int approach=-1;
    w->n=w->used=0;memset(w->seen,0,sizeof w->seen);
    bpn_push(w,job->start,-1,0,0);
    while(w->n || approach>=0){
        int k=w->n?bpn_pop(w):approach,id=w->v[k].id;
        job->expanded=w->used;
        if(id==job->end || (!w->n && k==approach)){
            job->leg=id!=job->end;
            int n=0;
            for(;k>=0;k=w->v[k].parent){
                if(n>=BPN_LENGTH)return 0;
                if(m->v[w->v[k].id].links&BPN_WATER)job->swam=1;
                job->nodes[n++]=w->v[k].id;
            }
            for(int j=0;j<n/2;j++){
                int tmp=job->nodes[j];job->nodes[j]=job->nodes[n-j-1];job->nodes[n-j-1]=tmp;
            }
            job->first=1;
            for(int k=1;k<n && k<64;k++)if(bpn_direct(m,job->start,job->nodes[k]))
                job->first|=UINT64_C(1)<<k;
            return n;
        }
        if(job->allowLeg && initial>=36 && !(m->v[id].links&BPN_WATER) &&
           bpn_degree(m->v[id].links)>=4){
            float here[3];bpn_pos(m,id,here);
            float left=hypotf(here[0]-goal[0],here[2]-goal[2])+
                       1.4f*fabsf(here[1]-goal[1])+.04f*w->v[k].cost;
            if(left<best){best=left;approach=k;}
        }
        for(int d=0;d<8;d++){
            int j=bpn_step(m,id,d);
            if(j<0 || !m->v[j].links)continue;
            float p[3];bpn_pos(m,j,p);
            if(bpn_block(p,job->blocks,job->count))continue;
            unsigned terrain=m->v[j].links>>24;
            float weight=(terrain&3)==1?.6f:(terrain&3)==2?.85f:1;
            if(terrain&4)weight*=6;
            if(m->v[j].links&BPN_WATER)weight=4;
            else if(bpn_degree(m->v[j].links)<8)weight*=1.5f;
            if(wing)weight+=bpn_wing_cost(wing,p);
            float cost=w->v[k].cost+m->step*(d&1?1.414214f:1)*weight+
                       2*fmaxf(0,p[1]-m->v[id].y)+bpn_jam_cost(job,p)+
                       bpn_transition_cost(&job->failed,m->v[id].y,p);
            float h=1.13f*hypotf(p[0]-goal[0],p[2]-goal[2])+.50f*fabsf(p[1]-goal[1]);
            bpn_push(w,j,k,cost,h);
        }
    }
    return 0;
}
static int bpn_route(const BPNMap *m,BPNPath *job,BPNWork *w){
    return bpn_search(m,job,w,NULL);
}
#endif
