/* Test the staged navigation code, including its full-scan fallback.
   An optional local map is opened read-only. */
#include "nav.c"
#define REQUIRE(x) do {if(!(x)){fprintf(stderr,"shore line %d: %s\n",__LINE__,#x);return 1;}}while(0)
static int compare_queries(NavGrid *g,unsigned char *mask,int samples){
    int n=g->w*g->h*NAV_LAYERS;
    unsigned char *copy=malloc(n);
    REQUIRE(copy);
    memcpy(copy,mask,n);
    REQUIRE(bp_shore_ready(g,mask,n) && !bp_shore_ready(g,copy,n));
    REQUIRE(!bp_shore_ready(g,mask,n-1));
    g->serial++;REQUIRE(!bp_shore_ready(g,mask,n));g->serial--;
    LARGE_INTEGER freq,a,b,c;
    QueryPerformanceFrequency(&freq);
    double old=0,fast=0;
    for(int i=0;i<samples;i++){
        int max=1+(i%8);
        float sx=(float)(i*127%1401)-700,sz=(float)(i*43%1009)-500;
        float w[24],l[24],w2[24],l2[24];
        QueryPerformanceCounter(&a);
        int full=nav_landings(g,copy,sx,sz,-sx,-sz,2,w,l,max);
        QueryPerformanceCounter(&b);
        int indexed=nav_landings(g,mask,sx,sz,-sx,-sz,2,w2,l2,max);
        QueryPerformanceCounter(&c);
        old+=b.QuadPart-a.QuadPart;fast+=c.QuadPart-b.QuadPart;
        REQUIRE(full==indexed && !memcmp(w,w2,12*full) && !memcmp(l,l2,12*full));
    }
    printf("Landings %d/%d nodes, %d identical queries, %.2f vs %.2f us/query\n",bp_shore.count,n,samples,
           old*1e6/freq.QuadPart/samples,fast*1e6/freq.QuadPart/samples);
    free(copy);
    return 0;
}
int main(int argc,char **argv){
    NavGrid g={0};
    enum {N=49*NAV_LAYERS};
    float alt[N]={0};
    unsigned char flags[N]={0},edges[N]={0},mask[N]={0};
    g.w=g.h=7;g.cell=2;g.height=alt;g.flags=flags;g.edges=edges;
    for(int i=0;i<49;i++){
        int k=i*NAV_LAYERS;
        flags[k]=NAV_WALKABLE;
        if(i%7>0 && i%7<6 && i/7>0 && i/7<6){
            flags[k]|=NAV_WATER;edges[k]=255;mask[k]=3;
        }
    }
    bp_shore_build(&g,mask,N);
    REQUIRE(bp_shore.count==16);
    REQUIRE(!compare_queries(&g,mask,64));
    memset(mask,0,N);bp_shore_build(&g,mask,N);
    REQUIRE(!bp_shore.count && !compare_queries(&g,mask,8));
    for(int i=1;i<argc;i++){
        NavGrid *p=nav_load(argv[i]);int count=0;
        REQUIRE(p);
        unsigned char *m=nav_boat_mask(p,&count);
        REQUIRE(m && !compare_queries(p,m,64));
        nav_release(m);nav_free(p);
    }
    return 0;
}
