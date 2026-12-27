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

/* Use the learned continuation of the raid, not simply the team's ticket
   deficit. Far from the flag, keep the radio for a quieter screened corner.
   A radio already spent this life may be replaced only after real resupply
   and substantial progress. The location cache does not prove destruction. */
static inline int bps_relay_ready(float desire,int stock,unsigned age,float moved,float gain){
    return desire>0 && desire<=1 && stock>0 && age>=1200 && moved>=36 && gain>=24;
}
/* A useful stop on a long route is defined by ground gained past the
   bottleneck. A fixed radius around the far flag excludes the whole exit. */
static inline float bps_raid_reach(float distance,float gain){
    if(!isfinite(distance+gain) || distance<9)return 0;
    if(distance<=76)return 1-.008f*fabsf(distance-29);
    float proximity=distance<=132?.20f-.002f*(distance-76):0;
    float progress=fminf(1,fmaxf(0,(gain-32)/45));
    return fmaxf(proximity,.24f*progress);
}
static inline float bps_raid_chance(float desire,float distance,float dy,float cosine,
                                    int shield,int walls,int crowd,int threat,int front,float gain){
    if(!(desire>0 && desire<=1) || !isfinite(distance+dy+cosine) || distance<9 ||
       fabsf(dy)>14 || threat || front || walls>=4 || crowd>2 ||
       (!shield && walls<2))return 0;
    int relay=distance>76;
    if(relay && (!shield || !walls || crowd>1))return 0;
    float hidden=.24f*shield+.12f*fminf(walls,2);
    float quality=.28f+hidden+.14f*(cosine<.55f)+.08f*(fabsf(dy)>2.4f)-.09f*crowd;
    float reach=bps_raid_reach(distance,gain);
    return fminf(.97f,(.24f+.86f*desire)*quality*reach);
}
/* A teammate joining a breakout can be deep behind the line without
   having a personal raid order. Require both location and intent. */
static inline float bps_rear(float foothold,float squad,float raid){
    if(!(foothold>0 && foothold<=1))return 0;
    return foothold*fmaxf(squad>0 && squad<=1?squad:0,raid>0 && raid<=1?raid:0);
}
static inline float bps_rear_chance(float rear,float base,float distance,float dy,
                                    int shield,int walls,int crowd,int threat,int front){
    if(!(rear>0 && rear<=1))return base;
    if(!isfinite(distance+dy) || distance<9 || distance>180 || fabsf(dy)>14 ||
       !shield || walls<1 || walls>=4 || crowd>2 || threat || front)return 0;
    /* Make a genuinely screened approach attractive even for a fresh
       arrival with no recorded progress on the original raid. */
    float range=distance<=76?1.f:fmaxf(.42f,1-(distance-76)*.006f);
    float conceal=(walls>=2?.95f:.81f)-.11f*crowd;
    return fminf(.97f,base+(1-base)*rear*range*conceal);
}
static inline int bps_overlap(int squad,int other,float dy,float range,int rear){
    return fabsf(dy)<2.4f && range<(squad==other?(rear?44.f:29.f):11.f);
}
