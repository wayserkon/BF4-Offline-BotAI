#pragma once
/* Built on the navigation thread when a boat mask is finalized. Store
   indices, never pointers into the cell arrays. Preserve native scan order.
   If the map exceeds the bound or the identity changes use the full scan. */
#ifndef BP_SHORE_LIMIT
#define BP_SHORE_LIMIT 32768
#endif
typedef struct {
    int nodes[BP_SHORE_LIMIT],count,size;
    const NavGrid *grid;
    const unsigned char *mask;
    unsigned serial;
} BPShore;
static BPShore bp_shore;
static void bp_shore_build(const NavGrid *g,const unsigned char *mask,int n){
    BPShore *s=&bp_shore;
    s->grid=NULL;s->count=0;
    if(!g || !mask || n<=0)return;
    for(int k=0;k<n;k++){
        if(mask[k]!=3)continue;
        /* The original query can only return water with a dry neighbor.
           A dense mask on a large sea map otherwise dominates every tick. */
        for(int dir=0;dir<8;dir++){
            int v=step_node(g,k,dir);
            if(v<0 || v>=n || (g->flags[v]&NAV_WATER))continue;
            if(s->count>=BP_SHORE_LIMIT)return;
            s->nodes[s->count++]=k;
            break;
        }
    }
    s->size=n;s->serial=g->serial;s->mask=mask;s->grid=g;
}
static int bp_shore_ready(const NavGrid *g,const unsigned char *mask,int n){
    return g && bp_shore.grid==g && bp_shore.serial==g->serial &&
           bp_shore.mask==mask && bp_shore.size==n;
}
