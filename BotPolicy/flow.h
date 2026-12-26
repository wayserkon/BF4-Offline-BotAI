#pragma once
#include "field.h"
/* A single draw per decision. Keep clear winners and urgent reactions
   deterministic. The random stream is independent of aim and server FPS. */
typedef struct {char *body;unsigned last,event,draw;float nerve;} BFTempo;
static inline float bf_momentum(BFTempo *m,char *body,unsigned f,int i,int side,float hp,int hit){
    if(body!=m->body || f<m->last)*m=(BFTempo){.body=body,.last=f};
    unsigned quiet=f-m->last;
    float bold=(bf_mix((i+1)*191u+side*311u)%101)*.01f-.5f;
    m->nerve*=fmaxf(0,1-quiet/480.f);
    if(hit && (!m->event || f-m->event>90)){m->nerve-=.46f;m->event=f;}
    if(!hit && hp>=70 && quiet>300)m->nerve+=.3f;
    m->last=f;m->nerve=fminf(.7f,fmaxf(-.8f,m->nerve));
    return fminf(1,fmaxf(-1,bold+m->nerve));
}
static inline int bf_choose(float *v,int count,unsigned allowed,int prior,float temp,unsigned seed){
    float top=-INFINITY;int best=0;
    for(int a=0;a<count;a++)if((allowed&(1u<<a)) && isfinite(v[a])){
        if(a==prior)v[a]+=.65f*temp;
        if(v[a]>top){top=v[a];best=a;}
    }
    if(!(temp>0))return best;
    float prob[4]={0},sum=0;
    for(int a=0;a<count;a++)if((allowed&(1u<<a)) && isfinite(v[a]) && top-v[a]<temp*2.4f){
        prob[a]=expf((v[a]-top)/temp);sum+=prob[a];
    }
    float x=(bf_mix(seed)>>8)*(1.f/16777216.f)*sum;
    for(int a=0;a<count;a++)if((x-=prob[a])<0)return a;
    return best;
}
static inline unsigned bf_next_choice(BFTempo *m,int i,unsigned f){
    return (i+1)*1709u+(++m->draw)*11213u+f*101u;
}
