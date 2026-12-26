#ifndef BF_PACE_H
#define BF_PACE_H
#include <math.h>
#include <string.h>
#include "pace_weights.h"

typedef struct {float frame[4][8];unsigned count;} BFHistory;
static inline void bf_append(BFHistory *h,const float *x){
    if(!h->count){
        for(int j=0;j<3;j++)memcpy(h->frame[j],x,8*sizeof(float));
    }else memmove(h->frame,h->frame+1,3*sizeof(h->frame[0]));
    memcpy(h->frame[3],x,8*sizeof(float));
    if(h->count<4)h->count++;
}
static inline int bf_features(const BFHistory *h,float *x){
    if(!h->count)return 0;
    memcpy(x,h->frame[3],8*sizeof(float));
    x[8]=x[9]=x[10]=x[11]=0;
    for(int j=0;j<4;j++){
        const float *v=h->frame[j];
        for(int k=0;k<8;k++)if(!(v[k]>=0 && v[k]<=1))return 0;
        if(j){
            float u=(v[0]-h->frame[j-1][0])*(32.f/2.35f)+v[1];
            x[8]+=fmaxf(-1,fminf(1,u))/3;
        }
        x[9]+=v[3]*.25f;x[10]+=v[6]*.25f;x[11]+=v[5]*.25f;
    }
    return 1;
}
static inline int bf_scores(const float *x,float *y){
    const float *w=bf_pace_weights;
    memcpy(y,w+384,3*sizeof(float));
    for(int k=0;k<12;k++)if(!(x[k]>=(k==8?-1:0) && x[k]<=1))return -1;
    for(int j=0;j<24;j++){
        float a=w[288+j];
        for(int k=0;k<12;k++)a+=x[k]*w[24*k+j];
        if(a>0)for(int t=0;t<3;t++)y[t]+=a*w[312+3*j+t];
    }
    int best=y[1]>y[0];
    return y[2]>y[best]?2:best;
}
static inline int bf_q(const float *x){
    float y[3];return bf_scores(x,y);
}
#endif
