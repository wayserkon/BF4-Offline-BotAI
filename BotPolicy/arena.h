#pragma once
#include <math.h>
/* Same layout as Learning/arena.cu. Valid alternatives are decided locally. */
static int v2_choose(const float *w,const float *x,int mask,float dice,float *p){
    if(!(mask&127) || mask&~127 || !(dice>=0 && dice<1))return -1;
    float h[32],high=-1e10f,total=0;
    for(int k=0;k<20;k++)if(!(x[k]>=0 && x[k]<=1))return -1;
    for(int j=0;j<32;j++){
        float v=w[640+j];
        for(int k=0;k<20;k++)v+=w[k*32+j]*x[k];
        h[j]=tanhf(v);
    }
    for(int a=0;a<7;a++){
        float v=w[896+a];
        for(int j=0;j<32;j++)v+=w[672+j*7+a]*h[j];
        if(!isfinite(v))return -1;
        p[a]=(mask&(1<<a))?v:-1e10f;high=fmaxf(high,p[a]);
    }
    for(int a=0;a<7;a++){p[a]=expf(p[a]-high);total+=p[a];}
    int pick=-1,last=-1;
    for(int a=0;a<7;a++){
        p[a]/=total;
        if(p[a]>0)last=a;
        if(pick<0 && dice<p[a])pick=a;
        dice-=p[a];
    }
    return pick<0?last:pick;
}
