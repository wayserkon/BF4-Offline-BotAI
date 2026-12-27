#ifndef BP_COUNTERGEAR_H
#define BP_COUNTERGEAR_H
#include <math.h>
#include <string.h>

/* 1 and 2 are the upstream placement kinds. Mines are never fire targets.
   Exact ControllableType and NameSid, R56 (Learning/research/topics.tsv). */
enum { BPCG_SENSOR=1, BPCG_CLAYMORE, BPCG_BEACON };
static inline int bpcg_type(const char *name){
    if(!name)return 0;
    if(!strcmp(name,"Gameplay/Gadgets/RadioBeacon/RadioBeacon_Projectile") ||
       !strcmp(name,"DBE1A4B1-EF7B-4F22-7737-848A88968D7F"))return BPCG_BEACON;
    if(!strcmp(name,"Gameplay/Gadgets/T-UGS/T-UGS_Vehicle") ||
       !strcmp(name,"18178664-DDBD-55C8-8D69-3E05030CA399"))return BPCG_SENSOR;
    return 0;
}

typedef struct {
    int team,kind;
    unsigned at;
    float p[3];
    unsigned lastSeen;
} BPCGDrop;

/* A placement has to match the next host scan (~20 seconds). An ongoing
   match remains usable while that same object is being reconfirmed. */
static inline int bpcg_fresh(const BPCGDrop *a,unsigned now){
    return a->at && now-(a->lastSeen?a->lastSeen:a->at)<=
           (a->kind==BPCG_CLAYMORE?120u:1800u);
}
static inline int bpcg_match(const BPCGDrop *a,int kind,const float *p,unsigned now){
    if((kind!=BPCG_SENSOR && kind!=BPCG_BEACON) || kind!=a->kind ||
       (a->team!=1 && a->team!=2) || !bpcg_fresh(a,now))return 0;
    float x=p[0]-a->p[0],y=p[1]-a->p[1],z=p[2]-a->p[2];
    return fabsf(y)<=1.25f && x*x+z*z<=2.55f*2.55f;
}

/* Require reciprocal uniqueness. A pair of overlapping placements, even
   from the same team, cannot identify one entity's ownership reliably. */
static inline int bpcg_owner(const BPCGDrop *drops,int n,int kind,const float *p,unsigned now){
    int result=-1;
    for(int k=0;k<n;k++){
        if(!bpcg_match(drops+k,kind,p,now))continue;
        if(result>=0)return -1;
        result=k;
    }
    return result;
}

static inline int bpcg_visible(int team,const BPCGDrop *a,const float *p,float range,float yawError){
    if((team!=1 && team!=2) || a->team!=3-team || !a->at || !isfinite(yawError))return 0;
    if(a->kind==BPCG_CLAYMORE)
        return range>=2 && range<=10 && fabsf(yawError)<.85f && fabsf(a->p[1]-p[1])<1.2f;
    return (a->kind==BPCG_BEACON || a->kind==BPCG_SENSOR) && range>=1.8f &&
           range<=(a->kind==BPCG_BEACON?26.f:18.f) && fabsf(yawError)<1.05f &&
           fabsf(a->p[1]-p[1])<3.25f;
}

static inline int bpcg_aligned(int kind,float range,float yawError,float pitchError){
    /* Keep the projected miss small on these much smaller targets. */
    return (kind==BPCG_SENSOR || kind==BPCG_BEACON) && range>=1.8f &&
           range*hypotf(yawError,pitchError)<(kind==BPCG_SENSOR?.12f:.17f);
}
#endif
