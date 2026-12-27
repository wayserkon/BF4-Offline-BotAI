#ifndef BP_RESPONSE_H
#define BP_RESPONSE_H
#include <math.h>
static inline int bp_stand_ground(float hp,float range,int ready,int engaged){
    return ready && hp>=36 && (range<=15.f || (engaged && range<=28.f && hp>=55));
}
typedef enum {BP_NEUTRAL,BP_OWN,BP_HOSTILE,BP_TAKING,BP_LOSING,BP_CONTEST} BPPointState;
static inline BPPointState bp_point_state(int team,int active,int full,int last,int contact){
    if(full==team)return contact?BP_CONTEST:BP_OWN;
    if(full==3-team)return BP_HOSTILE;
    /* A partial flag may still show our team in the first ownership field. */
    if(last==team)return BP_LOSING;
    if(active==team)return contact?BP_CONTEST:BP_TAKING;
    if(active==3-team || contact)return BP_CONTEST;
    return BP_NEUTRAL;
}
static inline int bp_flank_slots(BPPointState state,int friends,int close){
    int need=state==BP_LOSING?5:state==BP_TAKING||state==BP_CONTEST?4:3;
    if(close<need || friends<=need)return 0;
    return friends>=need+4?2:1;
}
typedef enum {BP_STAY,BP_WATCH,BP_PUSH,BP_FLANK,BP_AVOID,BP_NO_MARK} BPMapOrder;
static inline BPMapOrder bp_map_order(float d,float hp,int busy,int front,int escort,int armor,
        int launcher,int crowded,int close_to_flag,unsigned style){
    if(busy||!isfinite(d+hp)||hp<=0||d<2||d>75)return BP_STAY;
    if(armor && !launcher && d<32)return BP_AVOID;
    if(escort||hp<46||!front||crowded||armor)
        return d<28 || close_to_flag || (armor && launcher)?BP_WATCH:BP_STAY;
    if(d<9)return BP_WATCH;
    if((!close_to_flag && d>46) || style%5==0)return BP_STAY;
    return style%2?BP_PUSH:BP_FLANK;
}
typedef struct {float side,depth; unsigned chance;int miss;} BPToss;
static inline BPToss bp_toss(float dist,float motion,float swing,unsigned roll,unsigned axis){
    float range=fminf(1,fmaxf(0,(dist-10.f)/16.f));
    unsigned p=(unsigned)fminf(70,9+22*motion+20*swing+18*range);
    int bad=roll%100<p;
    float scale=(.65f+range*.75f)*(bad?1.f:.17f);
    float x=(axis&1?1:-1)*(.45f+(axis>>2)%110*.01f);
    float y=(axis&2?1:-1)*(.50f+(axis>>10)%150*.01f);
    return (BPToss){scale*x,scale*y,p,bad};
}
static inline int bp_attack_count(int squads,int objectives){
    return objectives>0?squads:0;
}
static inline float bp_partner_cost(float metres,int squad,int keeping){
    return metres-(squad?8.f:0)-(keeping?7.f:0);
}
/* Lower is better. Apply bonuses additively, even when a nearby squad
   member already has a negative cost. A human must actually be advancing. */
static inline float bp_escort_cost(float metres,int squad,int keeping,int moving,int rush,int human){
    return bp_partner_cost(metres,squad,keeping)-(moving?17.f:0)-(rush?9.f:0)-(human?10.f:0);
}
static inline float bp_step_radius(float speed,int pose,float dy,int blocked){
    if(!isfinite(speed+dy)||speed<.55f||speed>9.5f||fabsf(dy)>5.f)return 0;
    float r=pose==2?3.f:pose==1?7.f:speed>=4.6f?32.f:speed>=2.6f?22.f:12.f;
    return r*(blocked?.46f:1.f)*(fabsf(dy)>2.1f?.55f:1.f);
}
static inline int bp_run(float distance,float error,int escaping){
    return distance>(escaping?1.65f:2.9f) && error<(escaping?.59f:.72f);
}
static inline int bp_throw_ok(float d,float dy,int used,int clear,int ready){
    return ready && clear && used<2 && d>=10 && d<=26 && fabsf(dy)<3.5f;
}
static inline int bp_friendly_block(const float *me,const float *goal,const float *ally,float radius,int rocket){
    float span=0,dot=0,dd=0;
    for(int a=0;a<3;a++){
        float v=goal[a]-me[a], f=ally[a]-me[a], r=ally[a]-goal[a];
        span+=v*v;dot+=v*f;dd+=r*r;
    }
    if(!isfinite(span+dot+dd)||span<1 || dd<radius*radius)return 1;
    if(!rocket||dot<=0||dot>span)return 0;
    float d=0;
    for(int a=0;a<3;a++){
        float diff=ally[a]-me[a]-(goal[a]-me[a])*dot/span;
        d+=diff*diff;
    }
    return d<1.5f*1.5f;
}
/* The FF setting changes splash only. The ray used to check map geometry
   ignores characters, so retain a narrow launch/landing corridor as well. */
static inline int bp_blast_block(const float *me,const float *goal,const float *ally,int rocket,int off){
    float radius=off==1?0.f:(rocket?5.5f:8.f);
    if(bp_friendly_block(me,goal,ally,radius,rocket))return 1;
    if(rocket)return 0;
    float x=goal[0]-me[0],z=goal[2]-me[2],r2=x*x+z*z;
    if(!(r2>1.f))return 1;
    float dx=ally[0]-me[0],dz=ally[2]-me[2],t=(dx*x+dz*z)/r2;
    if(t<=0 || t>1)return 0;
    dx-=t*x;dz-=t*z;
    if(dx*dx+dz*dz>.55f*.55f)return 0;
    /* Estimate the short lob from its two endpoints. This is a clearance
       test, not a prediction of the engine's exact ballistic trajectory. */
    float h=me[1]+t*(goal[1]+.15f-me[1])+4*t*(1-t)*fminf(1.4f,.065f*sqrtf(r2));
    return fabsf(ally[1]-h)<1.05f;
}
static inline unsigned bp_group_chance(int extra,int off){
    if(extra<=0)return 17;
    if(off!=1)return 46;
    return extra==1?65:78;
}
static inline int bp_escape_jump(int available,float dist,unsigned age,unsigned roll){
    return available && dist>=3.4f && age>=5 && age<=38 && roll%100<57;
}
static inline unsigned bp_glance_limit(int protected_lane,unsigned since_hit,unsigned draw){
    if(since_hit<90)return 6+draw%6;
    return protected_lane?34+draw%15:12+draw%10;
}
static inline int bp_travel_jump(float remaining,float turn,unsigned since_hit,unsigned roll){
    return remaining>8 && fabsf(turn)<.21f && roll%100<(since_hit<120?48u:12u);
}
#endif
