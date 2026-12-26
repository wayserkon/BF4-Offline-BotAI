#ifndef BP_CONTACT_H
#define BP_CONTACT_H
#include "contact_weights.h"
#include <math.h>
enum { BP_SHOOT, BP_CLOSE_IN, BP_STEP_COVER, BP_EVADE };
static inline void bp_open_values(const float in[13],int *share,float v[5]){
    float x[62]={1};
    for(int k=0;k<13;k++)x[k+1]=in[k];
    for(int j=0;j<48;j++){
        float u=bp_fc_b[0][j];
        for(int k=0;k<13;k++)u+=bp_fc_w[j][k]*in[k];
        x[14+j]=tanhf(u);
    }
    for(int a=0;a<5;a++)for(int j=0;j<62;j++)v[a]+=bp_fc_out[a][j]*x[j];
    *share=v[4]>0;
}
static inline int bp_open_policy(const float in[13],unsigned allowed,int *share){
    float v[5]={0};bp_open_values(in,share,v);
    int best=BP_SHOOT;
    for(int a=1;a<4;a++)if((allowed&(1u<<a)) && v[a]>v[best]+.008f)best=a;
    return best;
}
#endif
