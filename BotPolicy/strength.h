#pragma once
#include "command.h"
#define BP_FORCE_DIM 40
#include "strength_weights.h"
typedef struct {
    int count,kit[4],wounded,known,dry,fighting,ride;
    float hp,ammo;
    int rockets,empty,boxes,medkits,grenades,launchers;
} BPForce;
static inline void bp_count_unit(BPForce *s,int role,float hp,float ammo,int firing,int riding){
    s->count++;s->hp+=bf_unit(hp/100);s->wounded+=hp<45;
    if(role>=0 && role<4)s->kit[role]++;
    if(ammo>=0){s->ammo+=bf_unit(ammo);s->known++;s->dry+=ammo<.35f;}
    s->fighting+=!!firing;s->ride+=!!riding;
}
static inline void bp_force_features(const BPForce *s,float *x){
    float n=fmaxf(1,s->count);
    for(int k=0;k<4;k++)x[k]=s->kit[k]/n;
    x[4]=s->hp/n;x[5]=s->wounded/n;
    x[6]=s->known?s->ammo/s->known:.65f;x[7]=s->dry/n;x[8]=s->known/n;
    x[9]=s->fighting/n;x[10]=s->ride/n;
}
/* Fixed-size input, no extra IPC or inference process. */
static inline float bp_force_estimate(const float *x){
    float y=bp_strength_w[BP_FORCE_DIM];
    for(int k=0;k<BP_FORCE_DIM;k++)y+=x[k]*bp_strength_w[k];
    return bf_unit(y);
}
