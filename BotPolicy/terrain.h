#pragma once
#include "path_graph.h"
/* Local two-step signature. No map coordinates, enemy or actor identities. */
enum {BPT_INPUT=20,BPT_OUT=5};
static int bpt_features(const BPNMap *m,int i,float *x){
    if(!bpn_features(m,i,x))return 0;
    for(int k=12;k<BPT_INPUT;k++)x[k]=0;
    for(int j=i/6*6;j<i/6*6+6;j++){
        if(!m->v[j].links)continue;
        float h=m->v[j].y-m->v[i].y;
        if(h>=2.4f && h<=12)x[12]=1;
        if(h<=-2.4f && h>=-12)x[13]=1;
    }
    for(int d=0;d<8;d++){
        int j=bpn_next(m,i,d);
        if(j<0)continue;
        int k=bpn_next(m,j,d);
        if(k<0){x[14]+=.125f;continue;}
        float rise=m->v[k].y-m->v[i].y;
        x[15]+=bpn_degree(m->v[k].links)/64.f;
        x[16]+=bpn_next(m,k,(d+4)&7)==j?.125f:0;
        x[17]=fmaxf(x[17],fminf(1,rise/2));
        x[18]=fmaxf(x[18],fminf(1,-rise/2));
        x[19]+=bpn_next(m,k,(d+2)&7)>=0 && bpn_next(m,k,(d+6)&7)>=0?.125f:0;
    }
    return 1;
}
#ifndef BPT_SAMPLER
#include "terrain_weights.h"
static void bpt_predict(const BPNMap *m,int i,float *y){
    float x[BPT_INPUT];memset(y,0,BPT_OUT*sizeof(float));
    if(!bpt_features(m,i,x))return;
    for(int k=0;k<32;k++){
        float v=0;
        for(int j=0;j<BPT_INPUT;j++)v+=x[j]*bpt_a[j*32+k];
        v=tanhf(v);
        for(int j=0;j<BPT_OUT;j++)y[j]+=v*bpt_b[k*BPT_OUT+j];
    }
    for(int j=0;j<BPT_OUT;j++)y[j]=fmaxf(0,fminf(1,y[j]));
}
#endif
