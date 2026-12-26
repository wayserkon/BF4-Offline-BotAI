#include <stdio.h>
#include <io.h>
#include <fcntl.h>
#include "path_graph.h"
int main(int argc,char **argv){
    if(argc!=2)return 1;
    NavGrid *g=nav_load(argv[1]);BPNMap a;
    if(!bpn_init(&a,g))return 2;
    for(int i=0;i<a.n;i++)bpn_copy(&a,g,i);
    nav_free(g);
    _setmode(_fileno(stdout),_O_BINARY);
    unsigned seed=212027;int count=0;
    for(int n=0;n<800000 && count<4608;n++){
        seed=1664525u*seed+1013904223u;
        int i=seed%a.n;
        float v[15];
        if(!a.v[i].links || !bpn_features(&a,i,v))continue;
        if(v[1]==1 && !v[8] && v[6]+v[7]<.38f && n%7)continue;
        BPNReach r;
        bpn_reach(&a,i,&r);
        int up=0,down=0;
        for(int k=0;k<r.n;k++){
            float diff=a.v[r.id[k]].y-a.v[i].y;
            up+=diff>2.6f;down+=diff< -2.6f;
        }
        v[12]=fminf(1,r.n/460.f);v[13]=fminf(1,up/45.f);v[14]=fminf(1,down/45.f);
        if(fwrite(v,sizeof v,1,stdout)!=1)return 3;
        count++;
    }
    free(a.v);
    return count>1000?0:4;
}
