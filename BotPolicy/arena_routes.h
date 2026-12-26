#pragma once
#include <math.h>
#include <stddef.h>
#include "nav.h"

/* Short, two-way walking routes only. A floor directly overhead isn't a
   neighbour. Keep the actual node identity, not its X/Z cell or layer ID. */
static int v2_search(const NavGrid *g,int root,float dx,float dz,float *quality,float dest[2][3],
                     int *sample,float *cost,unsigned seed){
    enum { BUDGET=384, SLOTS=1024 };
    int queue[BUDGET],seen[SLOTS]={0},n=1;
    unsigned char depth[BUDGET]={0};
    quality[0]=quality[1]=0;
    if(root<0 || root>=g->w*g->h*NAV_LAYERS || (g->flags[root]&3)!=NAV_WALKABLE)return 0;
    float p[3];nav_node_pos(g,root,p);
    queue[0]=root;seen[(root*2654435761u)>>22]=root+1;
    for(int k=0;k<n;k++){
        int id=queue[k];float q[3];nav_node_pos(g,id,q);
        float f=(q[0]-p[0])*dx+(q[2]-p[2])*dz;
        float side=fabsf((q[0]-p[0])*dz-(q[2]-p[2])*dx),dh=q[1]-p[1];
        if(!sample && (f < -5 || side>14 || fabsf(dh)>10))continue;
        int onward=0;
        for(int d=0;d<8;d++){
            int j=nav_step_node(g,id,d);
            if(j<0 || (g->flags[j]&3)!=NAV_WALKABLE ||
               fabsf(g->height[id]-g->height[j])>2.61f ||
               nav_step_node(g,j,(d+4)&7)!=id)continue;
            float r[3];nav_node_pos(g,j,r);
            if((r[0]-q[0])*dx+(r[2]-q[2])*dz>.4f)onward++;
            if(depth[k]>=11 || n>=BUDGET)continue;
            unsigned u=(j*2654435761u)>>22;
            while(seen[u] && seen[u]!=j+1)u=(u+1)&(SLOTS-1);
            if(seen[u])continue;
            seen[u]=j+1;queue[n]=j;depth[n++]=depth[k]+1;
        }
        if(f<3 || f>18 || fabsf(dh)<2.6f || !onward)continue;
        int dir=dh<0;
        float score=.48f+.19f*fminf(1,f/10)+.06f*fminf(3,onward)
            +.12f*fminf(1,fabsf(dh)/4)-.024f*fmaxf(0,depth[k]-f*.5f)-.009f*side;
        if(score>quality[dir]){
            quality[dir]=score;
            for(int a=0;a<3;a++)dest[dir][a]=q[a];
        }
    }
    if(sample){
        /* Reservoir over connected nodes. No compass direction or tactical label. */
        for(int k=0;k<n;k++){
            seed=seed*1664525u+1013904223u;
            int slot=k<12?k:1+(int)((seed>>8)%k);
            if(slot<12){sample[slot]=queue[k];cost[slot]=depth[k]*g->cell;}
        }
    }
    return n;
}
static int v2_routes(const NavGrid *g,int root,float dx,float dz,float *quality,float dest[2][3]){
    return v2_search(g,root,dx,dz,quality,dest,NULL,NULL,0);
}
