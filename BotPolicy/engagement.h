#ifndef LOCAL_BOT_ENGAGEMENT_H
#define LOCAL_BOT_ENGAGEMENT_H

/* Pure C99, no engine access. One state per infantry bot. Distances are
   metres, times are monotonic uint32 milliseconds (including wrap). */
#include <stdint.h>
#include <math.h>
#include "balance.h"

typedef enum { BP_RIFLE, BP_CARBINE, BP_SUPPORT, BP_RECON, BP_PISTOL, BP_COUNT } BPKit;
#include "weapons.h"
typedef struct { float automatic, retaliate; } BPRanges;
static const BPRanges bp_range[BP_COUNT] = {
    {85,125}, {60,85}, {100,135}, {180,220}, {28,38}
};

typedef enum { BP_IGNORE, BP_WAIT, BP_TRACK, BP_PAUSE, BP_FIRE } BPAction;
typedef struct {
    uintptr_t target;
    uint32_t first, last, phase, delay, on, rest;
    BPKit kit;
    int started,style;
    uint32_t style_phase;
    uint32_t zonePhase;
    int head,aimHigh,zoneSet,stance;
    const BPGun *gun;
    float flick;
    uint32_t opening;
} BPState;

typedef struct {
    uint32_t now, personality;
    uintptr_t target;
    BPKit kit;
    float distance, facing;  /* cosine of horizontal bearing, +1 straight ahead */
    int recent_attacker, visible, aligned;
    const BPGun *gun;
} BPView;

static inline void bp_reset(BPState *s) { *s = (BPState){0}; }
/* Persistent differences in discipline, independent of current opponent. */
static inline unsigned bp_difficulty(unsigned person) {
    return ((person*37u) ^ (person*7u>>2))%10u;
}

/* A fixed draw per bot and opponent. Never roll every frame, which would
   make a low detection probability approach 100% during a long exposure. */
static inline uint32_t bp_draw(const BPView *v, uint32_t salt) {
    uint64_t id = (uint64_t)v->target;
    uint32_t x = (uint32_t)id ^ (uint32_t)(id >> 32) ^ salt ^ (v->personality * 2654435761u);
    x ^= x >> 16; x *= 2246822519u; x ^= x >> 13; x *= 3266489917u;
    return x ^ (x >> 16);
}

static inline float bp_limit(const BPView *v) {
    if ((unsigned)v->kit >= BP_COUNT) return 0;
    const BPRanges *r = &bp_range[v->kit];
    if (v->recent_attacker) return v->gun ? v->gun->back : r->retaliate;
    /* Near targets are always considered. Farther away the chance falls
       smoothly. Unnoticed targets can still be noticed if they approach. */
    float guaranteed = v->kit == BP_PISTOL ? 12.f : (v->kit == BP_RECON ? 55.f : 30.f);
    float reach = v->gun ? v->gun->active : r->automatic;
    if (guaranteed > reach*.55f) guaranteed=reach*.55f;
    float u = (float)(bp_draw(v, 73) % 10000u) * .0001f;
    return guaranteed + (reach - guaranteed) * sqrtf(u);
}

static inline int bp_candidate(const BPView *v) {
    if (!v->target || (unsigned)v->kit >= BP_COUNT || !isfinite(v->distance)
        || !(v->distance > 0) || !isfinite(v->facing)) return 0;
    /* Facing only gates awareness. Even a heard or retaliatory contact
       needs line of sight and a settled aim before firing. */
    if (!v->recent_attacker && v->distance > 3.f && v->facing < .5f) return 0;
    return v->distance <= bp_limit(v);
}

/* Sample once per acquisition, including reacquiring the same opponent. */
static inline int bp_contact(BPState *s,const BPView *v){
    if (s->target != v->target || s->kit != v->kit || s->gun!=v->gun || v->now - s->last > 250u) {
        bp_reset(s);
        s->target = v->target;
        s->kit = v->kit;
        s->gun = v->gun;
        s->first = v->now;
        uint32_t base = 160u + bp_draw(v,v->now+1931u)%115u;
        uint32_t extra = (uint32_t)fminf(285.f,v->distance*2.7f);
        s->delay = base + extra;
        if (v->recent_attacker) s->delay = s->delay * 3u / 4u;
        s->last=v->now;
        return 1;
    }
    s->last = v->now;
    return 0;
}
static inline BPAction bp_tick(BPState *s, const BPView *v) {
    if (!v->visible || !bp_candidate(v)) {
        bp_reset(s);
        return BP_IGNORE;
    }
    bp_contact(s,v);
    if (v->now - s->first < s->delay) return BP_WAIT;
    if (!v->aligned) return BP_TRACK;
    if (s->started && v->now - s->phase < s->on + s->rest)
        return v->now - s->phase < s->on ? BP_FIRE : BP_PAUSE;

    uint32_t jitter = bp_draw(v, 721u + v->now) % 61u;
    if(!s->started)s->opening=v->now;
    s->started = 1;
    s->phase = v->now;
    if (v->gun) {
        unsigned hold=v->gun->hold, pause=v->gun->rest;
        if(hold>90 && v->distance<=25){ hold=hold*3/2; pause=pause*3/4; }
        if(v->distance>65 && hold>90){ hold=hold/2; pause+=125; }
        s->on=hold+jitter/4; s->rest=pause+jitter;
    } else if (v->kit == BP_RECON) {
        s->on = 50; s->rest = 820 + jitter;
    } else if (v->distance <= 30) {
        s->on = (v->kit == BP_SUPPORT ? 560 : 300) + jitter;
        s->rest = 120 + jitter;
    } else if (v->distance <= 65) {
        s->on = (v->kit == BP_SUPPORT ? 260 : 130) + jitter;
        s->rest = 250 + jitter;
    } else {
        s->on = 65 + jitter / 2; s->rest = 430 + jitter;
    }
    return BP_FIRE;
}
#endif
