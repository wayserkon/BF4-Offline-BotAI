#ifndef BP_MEDIC_H
#define BP_MEDIC_H
#include <math.h>
#include <stdint.h>
/* A brief observed reload is evidence of reduced pressure. Never read a
   hidden opponent's reload deadline. A shot or changed life resets it. */
typedef struct {uintptr_t observer,foe;unsigned until;} BPGap;
static inline int bp_gap(BPGap *g,uintptr_t self,uintptr_t foe,unsigned f,
                         int visible,int reload,int fire){
    if(!self || !foe || !visible || fire || self!=g->observer || foe!=g->foe)
        *g=(BPGap){0};
    if(visible && self && foe && reload && !fire)*g=(BPGap){self,foe,f+42};
    return visible && f<g->until;
}
enum {BP_CLEAR=1,BP_SCREEN=2,BP_RELOAD_GAP=4,BP_EXPOSED=8,BP_PLAYER=16,BP_RISK=32};
static inline unsigned bp_rescue_style(unsigned lane,int human,unsigned at,int slot){
    if(!lane)return 0;
    if(human)return lane|BP_PLAYER;
    if(!(lane&BP_EXPOSED))return lane;
    /* One draw per casualty, shared across all nearby helpers and scans. */
    uint32_t x=at*2654435761u+(unsigned)slot*2246822519u;
    x^=x>>16;
    return x%100<16?lane|BP_RISK:0;
}
static inline unsigned bp_charge_time(unsigned style,unsigned left,unsigned hitAge){
    unsigned target=(style&BP_EXPOSED || hitAge<36)?6:
                    (style&BP_RELOAD_GAP)?14:(style&BP_PLAYER)?22:40;
    return left<target?left:target;
}
static inline int bp_rescue_budget(float d,unsigned left,int straight){
    if(!isfinite(d) || d<0 || d>24)return 0;
    unsigned travel=(unsigned)(fmaxf(0,d-1)*(straight?12:17));
    return left>=40+travel+(straight?6:30);
}
static inline float bp_rescue_cost(float d,int straight,int sameSquad,int escort){
    return (d+(straight?0.f:4.f))*(sameSquad?.82f:1.f)*(escort?.66f:1.f);
}
static inline int bp_final_approach(float d,float height){
    return isfinite(d) && isfinite(height) && d>1.f && d<=3.25f && fabsf(height)<.85f;
}
static inline int bp_in_reach(float d,float height){
    return d>=0 && isfinite(height) && fabsf(height)<.85f && d*d+height*height<=1.21f;
}
static inline int bp_rescue_side(float d,float height,unsigned idle,unsigned left){
    return d>1 && d<=5.5f && fabsf(height)<.75f && idle>=42 && idle<105 &&
           left>=180+(unsigned)(12*d);
}
typedef struct { uintptr_t player,body; unsigned at; } BPRetired;
static inline int bp_forced_exit(const BPRetired *r,uintptr_t player,uintptr_t body,unsigned now){
    return player && body && r->player==player && r->body==body && now-r->at<=30;
}
/* Reassign if the current medic is making no progress. A change of
   casualty, life, or assignment resets this clock. */
typedef struct { float best; unsigned since; } BPRescueProgress;
static inline int bp_rescue_stalled(BPRescueProgress *r,float distance,unsigned now){
    if(!isfinite(distance) || distance<0)return 1;
    if(distance<r->best-.35f){
        r->best=distance;r->since=now;return 0;
    }
    return now-r->since>150;
}
#endif
