#pragma once
#include <math.h>
/* The legal squad candidate remains the anchor. A live, squad-associated
   beacon near it adds confidence, never a new entry to the deploy menu. */
static inline void bpd_reinforce(float *drive,float *cost,float depth,int beacon){
    if(!(depth>0 && depth<=1 && *drive>=0 && *drive<=1 && *cost>=0 && *cost<1e6f))return;
    *drive+=(1-*drive)*depth*(beacon?.98f:.83f);
    *cost*=1-depth*(beacon?.54f:.32f);
}
/* P(usable infantry at 9s) is a proxy, not a guarantee of survival.
   Avoid transferring a whole squad into a nearby firefight. */
static inline float bpd_priority(float drive,float odds,float stall,float pressure,
                                 int friends,int busy,int beacon){
    if(!(drive>0 && drive<=1 && odds>=0 && odds<=1 &&
         stall>=0 && stall<=1 && pressure>=0 && pressure<=1))return 0;
    float urge=.17f+.24f*stall+.18f*pressure+.13f*beacon+.64f*odds;
    float crowd=.09f*fmaxf(0,friends-3)+.17f*busy;
    return fminf(1, (.36f+.64f*drive)*urge/(1+crowd));
}
/* Preserve the original boarding checks and the gain required to leave a
   safe bridgehead. A trip away from the objective never earns a bonus. */
static inline float bpd_transit(float from,float to,float gain,int same){
    if(!(from>=0 && from<=1 && to>=0 && to<=1 && isfinite(gain)))return 0;
    if(from>to)return -85.f*(from-to);
    if(gain<8)return 0;
    return (same?35.f:26.f)*(to-from);
}
static inline int bpd_local(const float *p,const float *q,float distance){
    return fabsf(p[1]-q[1])<=2.5f && hypotf(p[0]-q[0],p[2]-q[2])<=distance;
}

/* Local deployment decisions use the committed outputs of the siege and
   route policies. These weights are heuristics, not a new trained model.
   Use a separate mine ID: countergear's value 3 means a radio beacon. */
enum { BPD_SENSOR=1, BPD_CLAY=2, BPD_MINE=4, BPD_APS=5, BPD_TYPES=4 };
typedef struct {
    float range,drive,push,facing;
    int alert,ordered,contact,armor,road,lane,shield,walls,crowd,squad,urgent,radio;
    int nearby,underFire;
} BPDScene;
static inline float bpd_chance(int kind,const BPDScene *s){
    if(!isfinite(s->range+s->drive+s->push+s->facing) || s->range<0 ||
       s->drive<0 || s->drive>1 || s->push<0 || s->push>1 ||
       s->urgent || s->radio || s->walls>=4 || (s->crowd>=4 && kind!=BPD_APS))return 0;
    float objective=fmaxf(0,1-s->range/48);
    float value=.10f+.27f*objective+.13f*s->alert+.09f*s->ordered+
                .09f*s->squad+.10f*s->lane-.075f*s->crowd;
    /* Keep a breakout moving through open ground. Once the squad has
       reached a protected route near its objective, cover the approach. */
    value+=s->drive*(.18f*objective-.12f*(1-objective))-.15f*s->push*(1-objective);
    if(kind==BPD_SENSOR){
        if(!s->contact && s->range>39 && !(s->lane && s->squad))return 0;
        value+=.17f*s->contact+.12f*s->shield+.055f*fminf(s->walls,2);
    }else if(kind==BPD_CLAY){
        if(s->facing<.31f || (!s->contact && s->range>27 && !s->lane))return 0;
        if(!s->walls && !s->lane && !s->alert)return 0;
        value+=.14f*s->contact+.10f*fminf(s->walls,2)+.14f*(s->facing-.6f);
    }else if(kind==BPD_MINE){
        if(!s->road || (!s->armor && s->range>18))return 0;
        value+=s->armor?.36f:-.10f;
    }else if(kind==BPD_APS){
        if(s->facing<.2f || s->nearby<1 || (!s->armor && !s->underFire &&
           !(s->alert && (s->contact || s->nearby>=3))))return 0;
        value+=.23f*s->armor+.15f*s->underFire+.07f*fminf(4,s->nearby)+.075f*s->crowd;
    }else return 0;
    return fminf(.93f,fmaxf(0,value));
}
static inline int bpd_duplicate(int kind,const float *a,const float *b){
    float r=kind==BPD_SENSOR?26:kind==BPD_CLAY?11:15;
    return fabsf(a[1]-b[1])<2.45f && hypotf(a[0]-b[0],a[2]-b[2])<r;
}
static inline int bpd_road(const float *p,const float *node){
    return fabsf(node[1]-p[1])<1.05f && hypotf(p[0]-node[0],p[2]-node[2])<=3.f;
}
static inline int bpd_slot(int action,int rounds){
    return (action==13 || action==14) && rounds>0;
}
