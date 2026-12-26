#ifndef BP_MEDIC_H
#define BP_MEDIC_H
#include <math.h>
#include <stdint.h>
/* Make an unsafe observation sticky before dispatch. A failed observation
   while moving cancels the assignment immediately. */
typedef struct { uintptr_t casualty; unsigned down_at, clear_since, checked; } BPSafety;
static inline int bp_medic_ready(BPSafety *m, uintptr_t casualty, unsigned down_at,
                                 unsigned now, int safe) {
    if (!safe || !casualty) { *m=(BPSafety){0}; return 0; }
    if (m->casualty!=casualty || m->down_at!=down_at || now-m->checked>20) {
        *m=(BPSafety){casualty,down_at,now,now};
        return 0;
    }
    m->checked=now;
    return now-m->clear_since>=30;
}
static inline int bp_medic_can_go(float dist, float height, unsigned remaining,
                                 int engaged, unsigned since_hit) {
    return isfinite(dist) && isfinite(height) && dist>=0 && dist<=24 && fabsf(height)<=2.5f
        && !engaged && since_hit>=180 && remaining>=150+(unsigned)(dist*12);
}
static inline int bp_medic_danger(float nearest, int observes_medic, int observes_body, int observes_route) {
    return !isfinite(nearest) || nearest<=1.5f ||
        (nearest<=60 && (observes_medic || observes_body || observes_route));
}
/* Drawing and charging take 60 frames each. */
static inline int bp_medic_time_left(unsigned step,unsigned now,unsigned due,unsigned left){
    if(!step)return left>=120;
    unsigned pending=due>now?due-now:0;
    if(step==1)return left>=pending+60;
    return step!=2 || left>=pending;
}
/* Reserve travel and the full draw/charge animation. The arrival estimate
   is conservative on turns. A same-squad preference never overrides danger. */
static inline int bp_rescue_budget(float d,unsigned left,int straight){
    if(!isfinite(d) || d<0 || d>24)return 0;
    unsigned travel=(unsigned)(fmaxf(0,d-1)*(straight?12:17));
    return left>=120+travel+(straight?12:40);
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
