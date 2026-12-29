#pragma once
#include "field.h"
#include "screen_risk.h"

/* Keep in sync with Learning/screen_risk.py. Use live team observations
   only. The outcome is contact within 3.5 s, not the value of a throw. */
typedef struct {int close,ahead,fighting,injured,rear;} BFFrontRisk;
/* A throw may become aligned slightly before or after the stock half
   second. Only the aiming error can be retried. All other gates still
   cancel the action. Rescue throws keep their original timing. */
static inline int bf_toss_ready(unsigned age,float yaw,float pitch){
    if(!isfinite(yaw+pitch) || age>42)return -1;
    if(age>=18 && fabsf(yaw)<=.26f && fabsf(pitch)<=.23f)return 1;
    return age>=42?-1:0;
}
static inline void bf_risk_add(BFFrontRisk *s,float x,float y,float z,float dx,float dz,int lock,int hurt){
    float dist=hypotf(x,z);
    if(!(dist<=27 && fabsf(y)<=2.3f))return;
    s->close+=dist<16;
    if(x*dx+z*dz>.38f*dist){
        s->ahead++;s->fighting+=!!lock;s->injured+=!!hurt;
    }else s->rear+=!!lock;
}
static inline float bf_front_risk(BFFrontRisk s,float length,float hp,int sprint){
    if(!s.close || !(hp>=50 && length>=10 && isfinite(length+hp)))return 0;
    float x[]={1,bf_unit(length*.01f),bf_unit(hp*.01f),!!sprint,bf_unit(s.close*.2f),
               bf_unit(s.ahead*.2f),bf_unit(s.fighting*.5f),bf_unit(s.injured*.5f),bf_unit(s.rear*.5f)};
    _Static_assert(sizeof x==sizeof bf_risk_w,"screen risk feature count");
    float w=0;
    for(int j=0;j<9;j++)w+=x[j]*bf_risk_w[j];
    return 1.f/(1.f+expf(-w));
}

/* Put the curtain on the exposed side of the runner. A stale contact,
   another floor or a point behind the thrower cannot win this ranking. */
static inline float bf_guard_aim(const float *p,const float *ally,const float *contact,
                                 float dx,float dz,unsigned age,float *aim){
    if(age>130 || !(fabsf(ally[1]-p[1])<2.2f && fabsf(contact[1]-ally[1])<3))return 0;
    float u=contact[0]-ally[0],v=contact[2]-ally[2],len=hypotf(u,v);
    if(!(len>=11 && len<=55))return 0;
    float k=fminf(.6f,8.5f/len);
    float x=ally[0]+k*u-p[0],z=ally[2]+k*v-p[2],r=hypotf(x,z);
    float facing=(x*dx+z*dz)/fmaxf(1,r);
    if(!(r>=11.4f && r<=23 && facing>.68f))return 0;
    aim[0]=p[0]+x;aim[1]=ally[1];aim[2]=p[2]+z;
    return facing+.35f*(1-age/130.f)-.014f*fabsf(15-r);
}

/* Extend very short route nodes up to the actual bend, never extrapolate
   through the corner. The host rechecks the final snapped throw arc. */
static inline int bf_walk_leg(const float *p,const float *path,int n,float *leg){
    float dx=0,dz=0,last=0;
    for(int j=0;j<n && j<8;j++){
        const float *q=path+3*j;
        float x=q[0]-p[0],z=q[2]-p[2],r=hypotf(x,z);
        if(!(isfinite(r) && fabsf(q[1]-p[1])<2.2f))break;
        if(r<1 && !last)continue;
        if(r<=last || (last && x*dx+z*dz<.78f*r))break;
        if(!last){dx=x/r;dz=z/r;}
        memcpy(leg,q,12);last=r;
        if(r>=14)break;
    }
    return last>=11;
}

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
