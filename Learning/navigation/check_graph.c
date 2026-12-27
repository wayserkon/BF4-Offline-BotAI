/* Compare exported raw node ids against the actual dry worker graph.
   Compile alongside nav.c only. No server, host or engine callbacks. */
#include <stdio.h>
#include "path_graph.h"

int main(int argc,char **argv){
    if(argc!=3)return 1;
    NavGrid *g=nav_load(argv[1]);
    BPNMap m={0};
    if(!g || !bpn_init(&m,g))return 2;
    for(int i=0;i<m.n;i++)bpn_copy(&m,g,i);
    FILE *file=fopen(argv[2],"rb");
    if(!file)return 3;
    int rows=0,edges=0,wrong=0;
    int data[9];
    for(int i=0;i<m.n;i++){
        if((g->flags[i]&(NAV_WALKABLE|NAV_WATER))!=NAV_WALKABLE || !isfinite(g->height[i]))continue;
        if(fread(data,sizeof(int),9,file)!=9 || data[0]!=i)return 4;
        rows++;
        for(int d=0;d<8;d++){
            int next=bpn_next(&m,i,d);
            if(next>=0)edges++;
            if(data[d+1]!=next && ++wrong<=4)
                fprintf(stderr,"node=%d dir=%d native=%d python=%d\n",i,d,next,data[d+1]);
        }
    }
    if(fgetc(file)!=EOF)return 5;
    fclose(file);
    printf("%s | %d nodes | %d edges | %d mismatches\n",g->level,rows,edges,wrong);
    free(m.v);nav_free(g);
    return wrong?6:0;
}
