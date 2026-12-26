#include <stdio.h>
#include "path_search.h"
#include "gap.h"
#define REQUIRE(x) do{if(!(x)){fprintf(stderr,"path failure %d\n",__LINE__);return 1;}}while(0)
static BPNWork scratch;
static void link_pair(BPNMap *m,int a,int b,int d){
    m->v[a].links|=(1u+b%6)<<(d*3);
    m->v[b].links|=(1u+a%6)<<(((d+4)%8)*3);
}
static int trial(const char *path){
    NavGrid *g=nav_load(path);BPNMap m={0};
    REQUIRE(bpn_init(&m,g));
    for(int i=0;i<m.n;i++)bpn_copy(&m,g,i);
    unsigned seed=61;int n=0,levels=0;
    for(int t=0;t<60000 && n<240;t++){
        seed=seed*1664525u+1013904223u;
        int i=seed%m.n;
        BPNReach reach;
        if(bpn_reach(&m,i,&reach)<64)continue;
        int last=reach.id[reach.n-1];
        for(int j=reach.n-1;j>12 && n%2;j--)if(fabsf(m.v[reach.id[j]].y-m.v[i].y)>2.6f){
            last=reach.id[j];break;
        }
        BPNPath route={.start=i,.end=last};
        int len=bpn_route(&m,&route,&scratch);
        REQUIRE(len>1 && route.nodes[0]==i && route.nodes[len-1]==last);
        for(int k=1;k<len;k++){
            int ok=0;
            for(int d=0;d<8;d++)if(nav_step_node(g,route.nodes[k-1],d)==route.nodes[k])ok=1;
            REQUIRE(ok);
        }
        levels+=fabsf(m.v[last].y-m.v[i].y)>2.6f;n++;
    }
    printf("%s routes=%d levels=%d\n",g->level,n,levels);
    REQUIRE(n==240);
    nav_free(g);free(m.v);return 0;
}
int main(int argc,char **argv){
    BPNCell v[54]={0};
    BPNMap m={3,3,54,0,0,2,1,v};
    link_pair(&m,0,6,0);link_pair(&m,6,25,2);link_pair(&m,25,19,4);
    link_pair(&m,19,1,6);v[1].y=4;v[19].y=3;v[25].y=2;v[6].y=1;
    REQUIRE(bpn_next(&m,0,0)==6 && bpn_next(&m,6,2)==25);
    BPNPath path={.start=0,.end=1};
    REQUIRE(bpn_route(&m,&path,&scratch)==5);
    REQUIRE((path.first&3)==3 && !(path.first&16));
    REQUIRE(!bpn_direct(&m,0,1) && bpn_direct(&m,0,6));
    v[6].links|=BPN_WATER;
    REQUIRE(bpn_next(&m,0,0)<0 && bpn_step(&m,0,0)==6);
    REQUIRE(bpn_route(&m,&path,&scratch)==5 && path.swam && !path.leg);
    v[6].links&=~BPN_WATER;
    path.count=1;path.blocks[0][0]=2;path.blocks[0][3]=.5f;
    REQUIRE(!bpn_route(&m,&path,&scratch));
    path.count=0;path.end=7;REQUIRE(!bpn_route(&m,&path,&scratch));
    path.end=-1;REQUIRE(!bpn_route(&m,&path,&scratch));
    BPNCell cells[6*32*3]={0};
    BPNMap longMap={32,3,6*32*3,0,0,2,2,cells};
    for(int k=0;k<16;k++){
        int u=(32+k)*6;
        link_pair(&longMap,u,u+6,0);
        link_pair(&longMap,u,u+192,2);
        link_pair(&longMap,u,u-192,6);
    }
    path=(BPNPath){.start=192,.end=372};
    REQUIRE(!bpn_route(&longMap,&path,&scratch));
    path.allowLeg=1;
    int n=bpn_route(&longMap,&path,&scratch);
    REQUIRE(n>10 && path.leg && path.end==372 && path.nodes[n-1]==282);
    path.end=192+17*6;
    REQUIRE(!bpn_route(&longMap,&path,&scratch));
    REQUIRE(bp_gap_chance(6,.5f,1.7f,3,0,0)>.87f);
    REQUIRE(!bp_gap_chance(6,.5f,1.7f,.5f,0,0));
    REQUIRE(!bp_gap_chance(6,.5f,1.7f,3,-3,0));
    REQUIRE(!bp_gap_chance(NAN,.5f,1.7f,3,0,0));
    for(int k=1;k<argc;k++)if(trial(argv[k]))return 1;
    return 0;
}
