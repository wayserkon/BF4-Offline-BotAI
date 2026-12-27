#pragma once
#include <math.h>
static inline int bps_due(unsigned age,int nearby,int objective,int player){
    return age>=(player?210u:nearby>=2?330u:objective||nearby?480u:1050u);
}
static inline unsigned bps_interval(int nearby,int player,int objective,unsigned roll){
    return (player?510u:nearby>=2?720u:objective||nearby?960u:1560u)+roll%220;
}
/* Negative cosine = approach from beyond the objective relative to allies. */
static inline float bps_score(float distance,float dy,float cosine,int shield,int walls,
                              int crowd,int threat,float roll){
    if(!isfinite(distance+dy+cosine+roll) || distance<9 || distance>76 ||
       fabsf(dy)>14 || threat || walls>=4 || (!shield && !walls))return -1;
    float hidden=.32f*shield+.09f*fminf(2,walls);
    float approach=cosine<-.2f?.22f:cosine<.55f?.18f:.09f;
    float range=.30f*fmaxf(0,1-fabsf(distance-24)/50);
    float level=fabsf(dy)>2.4f?.095f:0;
    return hidden+approach+range+level-.045f*fminf(5,crowd)+.08f*roll;
}
