#ifndef BP_GAP_H
#define BP_GAP_H
#include <math.h>
#include "gap_weights.h"
static inline float bp_gap_chance(float speed,float edge,float lip,float width,float rise,float turn){
    if(!isfinite(speed+edge+lip+width+rise+turn) || speed<3.8f || speed>7.5f ||
       edge<.3f || edge>1.2f || lip<=edge || lip>3.7f || width<.8f ||
       rise< -1.2f || rise>.38f || fabsf(turn)>.45f)return 0;
    float d=.25f*(1+sqrtf(1-rise/.54f))*speed*cosf(turn);
    float x[]={1,fminf(1,fmaxf(-2,(d-lip-.25f)/1.4f)),fminf(1,fmaxf(-2,(lip+width-d-.25f)/1.4f)),
               fabsf(turn),edge,rise,fmaxf(0,rise),fabsf(d-lip-width*.5f)/3};
    float v=0;for(int i=0;i<8;i++)v+=bpn_gap_w[i]*x[i];
    return 1/(1+expf(-v));
}
#endif
