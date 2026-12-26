#pragma once
#include "crew.h"
static inline int bp_armed_boat(const char *name){
    return strstr(name,"RCB") || strstr(name,"DV15") || strstr(name,"PATROL");
}
static inline int bp_artillery(const char *name){
    return strstr(name,"HIMARS") || strstr(name,"M142");
}
static inline float bp_fit_driver(int engineer,int pilot,int home,int crew,int player,int fresh,float distance){
    return 150*engineer+75*pilot+60*home+18*crew+12*fresh-160*player-fminf(distance,500)*.12f;
}
static inline int bp_hold_seat(int armed,int intended,int seat,int exiting,int driver){
    return driver && !exiting && seat>0 && (armed || (intended && seat==1));
}
enum {BP_RETRY,BP_ANCHOR,BP_RELEASE};
static inline int bp_grounded(unsigned blocked,unsigned quiet,int fighting,int player,int safe){
    if(fighting || quiet<900)return BP_ANCHOR;
    if(player || !safe || blocked<2700)return BP_RETRY;
    return BP_RELEASE;
}
static inline int bp_stay_gunner(float hp,int can_hit,int armed,int pinned){
    if(hp<0 || hp>1)return 1;
    if(can_hit)return hp>.13f;
    return armed && !pinned && hp>.35f;
}
static inline float bp_axis(float x){return fmaxf(-1,fminf(1,x));}
typedef struct {float thrust,yaw,pitch,roll;} BPJet;
static inline BPJet bp_jet_axes(float yaw,float pitch,float roll,float agl,float speed){
    int climb=agl<60;
    float bank=climb?0:bp_axis(yaw)*.85f;
    float up=climb?.28f:fminf(.22f,fmaxf(-.14f,(115-agl)*.004f));
    return (BPJet){climb || speed<75?1.f:.75f,-bp_axis(yaw*.8f),
        -bp_axis((up-pitch)*3.f+fabsf(roll)*.2f),bp_axis((bank-roll)*2.f)};
}
