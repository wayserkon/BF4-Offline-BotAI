#pragma once
#include "field.h"
/* One bail decision per critical damage episode, not per frame. */
static inline int bp_bail(float hp,int threatened,unsigned draw){
    return hp>0 && hp<=.16f && draw%100u<(threatened?2u:7u);
}
static inline int bp_dismount(float speed,float distance,int covered,int shooting,int nearby){
    return speed>=0 && speed<6 && distance<65 && !shooting &&
           (covered>=2 || (covered && nearby && distance<39));
}
static inline int bp_can_claim(int side,int last,unsigned elapsed,int occupied,float hp,
                               float range,float height,float speed,int clear){
    return (side==1 || side==2) && last==3-side && elapsed>=30 && elapsed<=2700 &&
           !occupied && hp>=.32f && range<=6 && fabsf(height)<2.5f &&
           speed>=0 && speed<2 && clear;
}
