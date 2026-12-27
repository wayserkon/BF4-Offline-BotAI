#include <stdio.h>
#include <io.h>
#include <fcntl.h>
#define BPT_SAMPLER
#include "terrain.h"
int main(int argc,char **argv){
    if(argc!=2)return 1;
    NavGrid *g=nav_load(argv[1]);BPNMap m;
    if(!bpn_init(&m,g))return 2;
    for(int i=0;i<m.n;i++)bpn_copy(&m,g,i);
    nav_free(g);_setmode(_fileno(stdout),_O_BINARY);
    unsigned seed=12893;int count=0;
    for(int n=0;n<1500000 && count<6000;n++){
        seed=1664525u*seed+1013904223u;
        int i=seed%m.n;
        float row[BPT_INPUT+BPT_OUT];
        if(!m.v[i].links || !bpt_features(&m,i,row))continue;
        if(row[1]==1 && !row[8] && row[17]+row[18]<.4f && (seed>>16)%8)continue;
        BPNReach r;bpn_reach(&m,i,&r);
        float y=m.v[i].y;int above=0,below=0,under=0,drops=0;
        for(int j=0;j<r.n;j++){
            int v=r.id[j];float dy=m.v[v].y-y;
            above+=dy>=2.6f;below+=dy<=-2.6f;
            for(int h=v/6*6;h<v/6*6+6;h++){
                float head=m.v[h].y-m.v[v].y;
                if(m.v[h].links && head>=2.4f && head<=12){under++;break;}
            }
            if(r.depth[j]>6)continue;
            for(int d=0;d<8;d++){
                int k=bpn_next(&m,v,d);
                if(k<0 || bpn_degree(m.v[k].links)<3)continue;
                float drop=m.v[v].y-m.v[k].y;
                if(drop>.85f && drop<=2.1f){drops++;break;}
            }
        }
        float *out=row+BPT_INPUT;
        out[0]=fminf(1,r.n/470.f);out[1]=fminf(1,above/40.f);out[2]=fminf(1,below/40.f);
        out[3]=fminf(1,under/95.f);out[4]=fminf(1,drops/7.f);
        if(fwrite(row,sizeof row,1,stdout)!=1)return 3;
        count++;
    }
    free(m.v);return count>=1000?0:4;
}
