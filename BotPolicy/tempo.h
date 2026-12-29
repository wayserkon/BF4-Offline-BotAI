#ifndef BP_TEMPO_H
#define BP_TEMPO_H
#include <stdint.h>
#include <math.h>

/* Called only for squadmates that passed all normal spawn checks.
   Keep a recent rescue connected to its position, even if the medic
   was in another squad or has moved off. Never override a spawn timer. */
static inline float bp_return_cost(float objective,float distance,float height,int helper,unsigned since){
    if(since>900 || !isfinite(distance+height+objective) || distance>26.f || fabsf(height)>3.f)
        return objective;
    /* Preserve the immediate return after a paddle release. An ordinary
       redeploy much later should be able to join a legal advance as well.
       Fade the local advantage without inventing an objective. */
    float bonus=26.f-distance+(helper?9.f:0.f);
    if(since<300)return -1.f-bonus;
    if(!(objective>=0 && objective<1e6f))return objective;
    return fmaxf(0,objective-bonus*((900-since)/600.f));
}

/* Weighted reservoir over the already legal squadmates. Only a living
   squadmate behind the observed front or on a deep approach qualifies. Do not give a
   random advantage to missing objective data or a stale model result. */
typedef struct {float sum,drive,cost;int slot;} BPRaidPool;
static inline void bp_raid_offer(BPRaidPool *r,int slot,float drive,float cost,unsigned roll){
    if(slot<0 || !(drive>0 && drive<=1) || !(cost>=0 && cost<1e6f))return;
    float weight=drive*drive/(1+cost/80.f);
    r->sum+=weight;
    if((roll&65535u)*r->sum<65536.f*weight){
        r->slot=slot;r->drive=drive;r->cost=cost;
    }
}
static inline float bp_raid_chance(const BPRaidPool *r,int nearest,float best){
    /* A recent rescue has negative cost and always keeps priority. */
    if(!(r->sum>0) || nearest<0 || !(best>=0 && best<1e6f))return 0;
    if(nearest==r->slot)return 1;
    float extra=fmaxf(0,r->cost-best-40.f);
    return .90f*r->drive/(1+extra/160.f);
}
static inline int bp_raid_pick(const BPRaidPool *r,int nearest,float best,unsigned roll){
    return (roll&65535u)<65536.f*bp_raid_chance(r,nearest,best)?r->slot:nearest;
}

/* Only the engine can grant deployment. A failed request must not hold up
   other eligible soldiers, and an old slot must not block its replacement. */
typedef struct {
    uintptr_t player;
    unsigned failed_at;
    int failures,deployed;
    unsigned deferred,last_body;
} BPRetry;
/* Track time off the field, including time waiting for a revive. Never use
   this estimate in place of the engine's timer or the normal retry checks. */
static inline void bp_presence(BPRetry *r,uintptr_t player,unsigned frame,int alive){
    if(!player || player!=r->player || alive || frame<r->last_body ||
       frame<r->failed_at || frame<r->deferred)
        *r=(BPRetry){.player=player,.last_body=frame,.deployed=alive};
}
static inline unsigned bp_queue_age(const BPRetry *r,unsigned frame,unsigned count){
    unsigned age=frame-r->last_body;
    unsigned wait=r->failures?frame-r->failed_at:age;
    /* A retry keeps some priority from the previous life, bounded by one
       roster rotation. A repeatedly rejected player cannot monopolize it. */
    unsigned bonus=age<count*20u?age:count*20u;
    return wait+(r->deployed?bonus:0);
}
/* Learn a rough opening time from real respawns. A successful request tells
   us an upper bound, not an exact cooldown. Ignore the initial wave. Keep
   the window short so a new map or a different server setting can take over. */
typedef struct {unsigned elapsed[16],next,n,frame,earliest;} BPDeployWindow;
static inline void bp_window_tick(BPDeployWindow *w,unsigned frame){
    if(frame<w->frame || frame-w->frame>1800)*w=(BPDeployWindow){0};
    w->frame=frame;
}
static inline void bp_window_success(BPDeployWindow *w,const BPRetry *r,unsigned frame){
    if(!r->deployed || !r->last_body || frame<=r->last_body)return;
    w->elapsed[w->next]=frame-r->last_body;
    w->next=(w->next+1)%16;
    if(w->n<16)w->n++;
    w->earliest=w->elapsed[0];
    for(unsigned k=1;k<w->n;k++)
        if(w->elapsed[k]<w->earliest)w->earliest=w->elapsed[k];
}
static inline unsigned bp_queue_priority(const BPRetry *r,const BPDeployWindow *w,
                                         unsigned frame,unsigned count){
    unsigned score=bp_queue_age(r,frame,count);
    if(!r->deployed || w->n<5 || w->earliest>1800)return score;
    unsigned age=frame-r->last_body;
    /* A bounded bonus if no request reached the current estimate yet.
       The estimate can move as old samples expire. Never suppress an attempt. */
    if(age>=w->earliest && (!r->failures || r->failed_at-r->last_body<w->earliest)){
        unsigned boost=count*10u;
        return score+(boost<360?boost:360);
    }
    return score;
}
static inline int bp_eligible(BPRetry *r,uintptr_t player,unsigned frame,float timer){
    if(player!=r->player)bp_presence(r,player,frame,0);
    if(!player || !isfinite(timer) || timer>0)return 0;
    unsigned wait=r->failures<=1?30u:r->failures==2?60u:120u;
    return !r->failures || frame-r->failed_at>=wait;
}
static inline void bp_result(BPRetry *r,unsigned frame,int ok){
    r->failed_at=frame;
    if(ok){r->deployed=1;r->last_body=frame;}
    r->failures=ok?0:r->failures<3?r->failures+1:3;
}
/* Space out the first wave at HQ. Never delay a respawn or an available
   squad deployment, and never restart the two-second bound on a new wave. */
static inline int bp_stagger(BPRetry *r,unsigned frame,unsigned last_hq,int mate){
    if(r->deployed || mate>=0 || !last_hq || frame-last_hq>=135)return 0;
    if(!r->deferred)r->deferred=frame;
    return frame-r->deferred<120;
}
static inline int bp_queue_slot(unsigned cursor,int offset,int count){
    return count>0?(int)((cursor+(unsigned)offset)%(unsigned)count):-1;
}
static inline int bp_drive_limit(float length){
    return length<90?6200:length<240?9200:12500;
}
static inline int bp_drive_replan(unsigned elapsed,int nodes,float shift,float end_dist){
    if(!nodes)return elapsed>180 || (shift>5 && elapsed>=30);
    return elapsed>600 || (elapsed>=30 && (shift>5 || end_dist<14));
}
/* One squad captures the nearest objective. The remaining front squads
   concentrate on the central objective and the next lane, without
   sending a lone squad on a long trip to the farthest neutral flag. */
static inline int bp_lane(int order,int available,int owned,int centre){
    if(available<=0)return -1;
    if(!order || available==1)return 0;
    if(owned==0 && centre>0 && centre<available){
        if(order<=2)return centre;
        return order%2==1?(centre==1 && available>=3?2:1):0;
    }
    if(available>=3 && order==3)return 2;
    return order%2;
}
#endif
