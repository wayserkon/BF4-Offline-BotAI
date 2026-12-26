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
