#pragma once
#include "field.h"

/* Positions are intended landings after a confirmed inventory decrement.
   Neither the smoke volume nor a safe corridor is guaranteed by the engine. */
typedef struct {float p[3];unsigned start,end;int team,kind;} BFArea;
typedef struct {
    const BFArea *cloud;
    float distance;
    unsigned pending;
    int inside,fire,flash;
} BFScreen;

/* Check only the next leg, not a line to the flag through a wall. A visible
   cloud is useful from either team. Only anticipate friendly throws. */
static inline BFScreen bf_screen_scan(const BFArea *areas,int n,unsigned f,int team,
                                      const float *p,const float *leg){
    BFScreen s={0};
    for(int k=0;k<n;k++){
        const BFArea *z=areas+k;
        if(f>=z->end || (f<z->start && z->start-f>118) ||
           fabsf(p[1]-z->p[1])>2.3f || (f<z->start && z->team!=team))continue;
        float x=z->p[0]-p[0],y=z->p[2]-p[2],rr=x*x+y*y;
        if(rr>23*23 || !bf_cloud(p,leg,z->p,5.7f))continue;
        if(z->kind==BF_FIRE){
            /* Leave the centre freely. Do not rush into burning ground. */
            if(rr>4*4 && rr<10*10 && (f>=z->start || z->start-f<=36))s.fire=1;
        }else if(z->kind==BF_FLASH && z->team==team){
            if(f>=z->start)s.flash=1;
            else if(z->start-f<49 && rr>7*7)s.pending=z->start-f;
        }else if(z->kind==BF_SMOKE){
            if(f<z->start){
                if(rr>7*7 && (!s.pending || z->start-f<s.pending))s.pending=z->start-f;
            }else if(!s.cloud || rr<s.distance*s.distance){
                s.cloud=z;s.distance=sqrtf(rr);s.inside=rr<5.7f*5.7f;
            }
        }
    }
    return s;
}

/* Keep one draw per cloud, not one per frame. A cautious model decision is
   more likely to survive on the approach than once caught inside the smoke. */
static inline int bf_screen_rush(const BFScreen *s,int i,int plan,float push,int committed){
    if(s->fire || !s->cloud || !isfinite(push))return 0;
    if(plan==2)return 1;
    float chance=(s->inside?.68f:.38f)+(committed?.12f:0)+(s->inside?.31f:.48f)*bf_unit(push);
    if(plan==0)chance-=s->inside?.12f:.24f;
    unsigned roll=bf_mix(1709u*(i+1)+s->cloud->start*337u+s->cloud->team*17u)%1000;
    return roll<1000*fminf(.98f,chance);
}

/* On open stretches remove some optional half-speed intervals. A nearby,
   recent threat retains the actor's cautious pace until cover is available. */
static inline int bf_open_rush(int plan,float push,float hp,float risk,float range,unsigned roll){
    if(!(push>.12f && hp>=55 && hp<=150 && risk<.76f && range>=10) || plan==2)return 0;
    float chance=bf_unit(push)*(plan==0?.83f:.96f)*(1-.62f*bf_unit(risk));
    return roll%1000<chance*1000;
}

/* Aim a following screen roughly one cloud diameter further forward. Do not
   throw into a different floor, past a sharp turn or back into the same cloud. */
static inline int bf_relay_aim(const float *p,const float *leg,const BFScreen *s,float *aim){
    float x=leg[0]-p[0],z=leg[2]-p[2],len=hypotf(x,z);
    if(s->fire || !(len>=11) || !(fabsf(leg[1]-p[1])<2.2f))return 0;
    float dist=13.5f;
    if(s->cloud){
        const float *c=s->cloud->p;
        float ahead=((c[0]-p[0])*x+(c[2]-p[2])*z)/len;
        if(ahead>7 || ahead< -4 || len<ahead+9.5f)return 0;
        dist=fmaxf(11.f,ahead+10.5f);
    }else if(s->pending)return 0;
    float k=fminf(1,dist/len);
    aim[0]=p[0]+x*k;aim[1]=p[1]+(leg[1]-p[1])*k;aim[2]=p[2]+z*k;
    return 1;
}

/* A preferred loadout is tried on a future deployment only, never during
   a life. Bound retries even when the requested grenade is unavailable. */
static inline int bf_screen_roll(int row,float siege,unsigned last,unsigned f,unsigned roll){
    if(!(siege>=.3f) || (last && f-last<3600))return 0;
    float share=row==0?.85f:row==2?.65f:row==5?.45f:0;
    if(roll%1000>=1000*bf_unit(siege)*share)return 0;
    return row==0?410:row==2?175:95;
}
