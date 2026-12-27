#ifndef BP_LAYER_H
#define BP_LAYER_H
#include "nav.h"
#include <math.h>
/* A swimming soldier may only have a pistol available. The grid can have
   holes under piers and the reported origin is above its water layer.
   Prefer a walkable deck at the soldier's feet over water underneath. */
static inline int bp_water_weapon(const NavGrid *g,const float *p){
    if(!g || !isfinite(p[0]+p[1]+p[2]))return 0;
    int c=nav_cell_index(g,p[0],p[2]);
    if(c<0)return 0;
    int x=c%g->w,z=c/g->w;
    for(int k=c*NAV_LAYERS;k<(c+1)*NAV_LAYERS;k++)
        if((g->flags[k]&(NAV_WALKABLE|NAV_WATER))==NAV_WALKABLE &&
           fabsf(g->height[k]-p[1])<1.05f)return 0;
    for(int j=z-1;j<=z+1;j++)for(int i=x-1;i<=x+1;i++){
        if(i<0 || j<0 || i>=g->w || j>=g->h)continue;
        int start=(j*g->w+i)*NAV_LAYERS;
        for(int k=start;k<start+NAV_LAYERS;k++)if(g->flags[k]&NAV_WATER){
            float d=p[1]-g->height[k];
            if(d>-1.75f && d<5.25f)return 1;
        }
    }
    return 0;
}
/* The soldier origin while swimming can be more than three metres above
   the water surface in the cached navigation data. Only substitute a
   planner height at that exact cell after a normal snap failed. */
static inline int bp_swim_origin(const NavGrid *g,const float *p,float *out){
    if(!g || !isfinite(p[0]+p[1]+p[2]))return 0;
    int cell=nav_cell_index(g,p[0],p[2]);
    if(cell<0)return 0;
    for(int h=0;h<NAV_LAYERS;h++){
        int i=cell*NAV_LAYERS+h;
        float dy=p[1]-g->height[i];
        if(!(g->flags[i]&NAV_WATER) || !(g->flags[i]&NAV_WALKABLE) || !g->edges[i] ||
           !(dy>3 && dy<5.25f))continue;
        if(nav_nearest_node(g,p[0],p[1],p[2])>=0)return 0;
        out[0]=p[0];out[1]=g->height[i];out[2]=p[2];return 1;
    }
    return 0;
}
/* When no altitude was supplied, the upstream snap can land on a roof
   above the walkable floor. Inspect only a small neighbourhood around the
   objective, keeping its x/z as close as possible. No extra A* or rays. */
static inline int bp_floor_goal(const NavGrid *g,const int *labels,int start,
                                float *x,float *y,float *z){
    if(!g || !labels || start<=0 || !isnan(*y) || !isfinite(*x+*z) ||
       !(g->cell>0 && g->cell<=8) || g->w<=0 || g->h<=0)return 0;
    int cell=nav_cell_index(g,*x,*z);
    if(cell<0)return 0;
    int cx=cell%g->w,cz=cell/g->w,best=-1;
    float best2=36.01f;
    for(int dz=-3;dz<=3;dz++){
        if(cz+dz<0 || cz+dz>=g->h)continue;
        float oz=g->z0+(cz+dz)*g->cell-*z;
        for(int dx=-3;dx<=3;dx++){
            if(cx+dx<0 || cx+dx>=g->w)continue;
            float ox=g->x0+(cx+dx)*g->cell-*x;
            float d=ox*ox+oz*oz;
            if(d>=best2)continue;
            int base=((cz+dz)*g->w+cx+dx)*NAV_LAYERS;
            for(int h=0;h<NAV_LAYERS;h++){
                int node=base+h;
                if(labels[node]!=start || !(g->flags[node]&NAV_WALKABLE) ||
                   !g->edges[node] || (g->flags[node]&NAV_WATER) || !isfinite(g->height[node]))continue;
                best=node;best2=d;break;
            }
        }
    }
    if(best<0)return 0;
    float goal[3];
    nav_node_pos(g,best,goal);
    if(nav_node_label(g,labels,goal[0],goal[1],goal[2])!=start)return 0;
    *x=goal[0];*y=goal[1];*z=goal[2];
    return 1;
}
#endif
