#ifndef BP_PATH_GRAPH
#define BP_PATH_GRAPH
#include <math.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include "nav.h"

/* Compact, immutable graph owned by the path jobs. Links encode the actual
   destination layer, never assume two neighbours share a layer index. */
typedef struct {float y; uint32_t links;} BPNCell;
enum {BPN_WATER=1u<<27};
typedef struct {int w,h,n;float x,z,step;unsigned serial;BPNCell *v;} BPNMap;
static const int bpn_x[8]={1,1,0,-1,-1,-1,0,1},bpn_z[8]={0,1,1,1,0,-1,-1,-1};
static int bpn_init(BPNMap *a,const NavGrid *g){
    if(!g || g->w<2 || g->h<2 || (uint64_t)g->w*g->h>1500000 ||
       !(g->cell>=.4f && g->cell<=5) || !isfinite(g->x0+g->z0))return 0;
    int n=g->w*g->h*6;
    *a=(BPNMap){g->w,g->h,n,g->x0,g->z0,g->cell,g->serial,calloc(n,sizeof(BPNCell))};
    return a->v!=NULL;
}
static void bpn_copy_mode(BPNMap *a,const NavGrid *g,int i,int swim){
    if(!(g->flags[i]&NAV_WALKABLE) || (!swim && (g->flags[i]&NAV_WATER)) ||
       !isfinite(g->height[i]))return;
    BPNCell *v=a->v+i;v->y=g->height[i];
    int x=i/6%a->w,z=i/6/a->w;
    for(int d=0;d<8;d++)if(g->edges[i]&(1<<d)){
        if((unsigned)(x+bpn_x[d])>=a->w || (unsigned)(z+bpn_z[d])>=a->h)continue;
        int j=nav_step_node(g,i,d);
        if((unsigned)j>=a->n || !(g->flags[j]&NAV_WALKABLE) || !isfinite(g->height[j]) ||
           j/6!=i/6+bpn_x[d]+a->w*bpn_z[d])continue;
        int wet=(g->flags[j]|g->flags[i])&NAV_WATER;
        if((wet && !swim) || fabsf(g->height[j]-v->y)>(wet?5.f:2.6f))continue;
        v->links|=(1u+j%6)<<(3*d);
    }
    /* Keep diagonal-only corners out of both tactical reach and A*. */
    for(int d=1;d<8;d+=2)if(!(v->links&(7u<<(3*(d-1)))) &&
                           !(v->links&(7u<<(3*((d+1)&7)))))
        v->links&=~(7u<<(3*d));
    if(v->links && (g->flags[i]&NAV_WATER))v->links|=BPN_WATER;
}
static inline void bpn_copy(BPNMap *a,const NavGrid *g,int i){
    bpn_copy_mode(a,g,i,0);
}
static inline int bpn_step(const BPNMap *a,int i,int d){
    int h=(a->v[i].links>>(3*d))&7;
    return h?(i/6+bpn_x[d]+a->w*bpn_z[d])*6+h-1:-1;
}
/* Local tactical positions and passage training stay on dry ground. */
static inline int bpn_next(const BPNMap *a,int i,int d){
    int v=bpn_step(a,i,d);
    return v<0 || ((a->v[i].links|a->v[v].links)&BPN_WATER)?-1:v;
}
static inline void bpn_pos(const BPNMap *a,int i,float *p){
    p[0]=a->x+(i/6%a->w)*a->step;p[1]=a->v[i].y;p[2]=a->z+(i/6/a->w)*a->step;
}
/* Metro A, upper concourse. Repeated chest rays hit Z=-514.64 while
   the nav5 grid connects the two rows across that face. Keep the east
   exit around X=-148, reverse travel and every other floor intact. */
static inline int bpn_metro_grid(const NavGrid *g){
    return g && g->w==156 && g->h==272 && g->cell==2 &&
        fabsf(g->x0+346.79254f)<.01f && fabsf(g->z0+677.64093f)<.01f &&
        !strncmp(g->level,"XP0_Metro_ConquestLarge0",sizeof g->level);
}
static inline int bpn_metro_cross(const float *p,const float *q,float lift,float z,
                                  float lo,float hi,float floor,float top){
    if(!(p[2]<z && q[2]>=z))return 0;
    float t=(z-p[2])/(q[2]-p[2]);
    float x=p[0]+(q[0]-p[0])*t,y=p[1]+(q[1]-p[1])*t-lift;
    return x>=lo && x<=hi && y>=floor && y<=top;
}
static inline int bpn_metro_face(const float *p,const float *q,float lift){
    /* The raised approach ends in an L. A diagonal route to the lower
       east side can evade the end face but still cut across the rail. */
    if(p[0]<-197.8f && q[0]>=-197.8f){
        float t=(-197.8f-p[0])/(q[0]-p[0]);
        float z=p[2]+(q[2]-p[2])*t,y=p[1]+(q[1]-p[1])*t-lift;
        if(z>=-526.18f && z<=-520.55f && y>=64.33f && y<=65.96f)return 1;
    }
    /* Keep the walking planner and its line-of-sight simplifier on the
       same side of low barriers. West and centre crossings outside these
       intervals are confirmed by continuous upper-floor tracks. Vaults
       still use the host's clearance probes, never these walking edges. */
    if(bpn_metro_cross(p,q,lift,-514.64f,-173.5f,-149.5f,63.95f,65.1f) ||
       bpn_metro_cross(p,q,lift,-503.81f,-240.35f,-222.75f,63.9f,64.95f) ||
       bpn_metro_cross(p,q,lift,-520.61f,-203.45f,-196.95f,64.15f,65.25f))return 1;
    /* Rays from the dead end also hit two short side faces. Leave the
       approach behind the soldier open for an ordinary path back out. */
    float side;
    if(p[0]>-169.48f && q[0]<=-169.48f)side=-169.48f;
    else if(p[0]<-154.19f && q[0]>=-154.19f)side=-154.19f;
    else return 0;
    float t=(side-p[0])/(q[0]-p[0]);
    float depth=p[2]+(q[2]-p[2])*t,y=p[1]+(q[1]-p[1])*t-lift;
    return depth>=-518.7f && depth<=-514.55f && y>=63.95f && y<=65.1f;
}
/* Apply only to the worker copy, including refreshes after live edits.
   Never change the host cache or publish a replacement edge. */
static inline void bpn_filter_face(BPNMap *a,const NavGrid *g,int i){
    if(a->w!=156 || (unsigned)(i/6/156-75)>13 || !bpn_metro_grid(g))return;
    float p[3];bpn_pos(a,i,p);
    for(int d=0;d<8;d++){
        int j=bpn_step(a,i,d);
        if(j<0)continue;
        float q[]={p[0]+2*bpn_x[d],g->height[j],p[2]+2*bpn_z[d]};
        if(bpn_metro_face(p,q,0))a->v[i].links&=~(7u<<(3*d));
    }
}
static inline int bpn_degree(uint32_t links){
    return __builtin_popcount((links | (links>>1) | (links>>2))&0x249249);
}
static int bpn_features(const BPNMap *a,int i,float *x){
    int degree=0,back=0,pairs=0,other=0;float rise=0,drop=0,wide=0,narrow=1;
    for(int j=i/6*6;j<i/6*6+6;j++)if(i!=j && a->v[j].links)other++;
    for(int d=0;d<8;d++){
        int j=bpn_next(a,i,d);
        if(j<0)continue;
        float q=bpn_degree(a->v[j].links)/8.f;
        wide+=q;narrow=fminf(narrow,q);
        back+=bpn_next(a,j,(d+4)%8)==i;
        pairs+=bpn_next(a,i,(d+4)%8)>=0;
        float h=a->v[j].y-a->v[i].y;
        rise=fmaxf(rise,h);drop=fmaxf(drop,-h);
        degree++;
    }
    if(!degree)return 0;
    x[0]=1;x[1]=degree/8.f;x[2]=wide/degree;x[3]=narrow;x[4]=back/8.f;
    x[5]=pairs/8.f;x[6]=fminf(1,rise);x[7]=fminf(1,drop);x[8]=other>0;
    x[9]=x[1]*x[2];x[10]=x[2]*x[8];x[11]=x[6]*x[7];
    return 1;
}
enum {BPN_LOCAL=768};
typedef struct {
    int n,id[BPN_LOCAL];
    unsigned char depth[BPN_LOCAL];
} BPNReach;
static int bpn_reach(const BPNMap *a,int root,BPNReach *r){
    int seen[2048]={0};
    if((unsigned)root>=a->n || !a->v[root].links)return 0;
    r->n=1;r->id[0]=root;r->depth[0]=0;
    seen[(root*2654435761u)>>21]=root+1;
    for(int k=0;k<r->n && r->n<BPN_LOCAL;k++){
        if(r->depth[k]>=13)continue;
        for(int d=0;d<8 && r->n<BPN_LOCAL;d++){
            int j=bpn_next(a,r->id[k],d);
            if(j<0 || bpn_next(a,j,(d+4)%8)!=r->id[k])continue;
            unsigned b=(j*2654435761u)>>21;
            while(seen[b] && seen[b]!=j+1)b=(b+1)&2047;
            if(!seen[b]){
                seen[b]=j+1;r->id[r->n]=j;r->depth[r->n++]=r->depth[k]+1;
            }
        }
    }
    return r->n;
}
#endif
