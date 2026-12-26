#ifndef BP_DUEL_H
#define BP_DUEL_H
#include <math.h>
#include "duel_weights.h"
enum {BP_CONTEST_LANE,BP_HOLD_ANGLE,BP_BREAK_CONTACT};
static inline int bp_aggressive(unsigned i){return (i*17u+3u)%7u==0;}
static inline int bp_duel_values(float hp,int friends,int threats,float range,
                                 int protected_lane,int retreat,int medic,int bold,int burst,float *values){
    float x[50]={1,fminf(1,hp*.01f),fminf(1,friends*.25f),fminf(1,threats*.25f),
                 1-fminf(1,range/55.f),!!protected_lane,!!retreat,!!medic,!!bold,!!burst};
    for(int j=0;j<40;j++){
        float a=bp_duel_b[0][j];
        for(int k=0;k<9;k++)a+=bp_duel_w[j][k]*x[k+1];
        x[10+j]=tanhf(a);
    }
    int best=BP_CONTEST_LANE;float value=-1e10f;
    for(int a=0;a<3;a++){
        if((a==BP_HOLD_ANGLE && !protected_lane) || (a==BP_BREAK_CONTACT && !retreat))continue;
        float y=0;
        for(int k=0;k<50;k++)y+=bp_duel_out[a][k]*x[k];
        if(values)values[a]=y;
        if(y>value){value=y;best=a;}
    }
    return best;
}
static inline int bp_duel_choice(float hp,int friends,int threats,float range,
                                 int protected_lane,int retreat,int medic,int bold,int burst){
    return bp_duel_values(hp,friends,threats,range,protected_lane,retreat,medic,bold,burst,0);
}
#endif
