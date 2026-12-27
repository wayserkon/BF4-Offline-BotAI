#ifndef BP_FIELD_H
#define BP_FIELD_H
#ifndef BF_PROXY
#define BF_PROXY (-1)
#endif
#include <math.h>
#include <stdint.h>
#include <string.h>
#include "timing_weights.h"

enum { BF_UNKNOWN,BF_FRAG,BF_SMOKE,BF_FIRE,BF_FLASH,BF_FLARE };
enum { BF_RUSH,BF_FLANK,BF_HOLD,BF_PIN,BF_TEAM };
enum { BF_EYE=1,BF_EAR,BF_RADAR,BF_CALL,BF_FALL };
static inline unsigned bf_mix(unsigned v){
    v^=v>>16;v*=0x7feb352du;v^=v>>15;v*=0x846ca68bu;return v^(v>>16);
}
static inline float bf_unit(float v){return fmaxf(0,fminf(v,1));}
static inline int bf_style(int i,int team){
    unsigned x=bf_mix((i+1)*5077u+team*191u)%100;
    return x<40?BF_RUSH:x<64?BF_FLANK:x<76?BF_HOLD:x<88?BF_PIN:BF_TEAM;
}
static inline int bf_item(const char *s){
    if(!s)return BF_UNKNOWN;
    const char *p=strrchr(s,'/');if(p)s=p+1;
    if(!strcmp(s,"U_M18"))return BF_SMOKE;
    if(!strcmp(s,"U_M34"))return BF_FIRE;
    if(!strcmp(s,"U_Flashbang"))return BF_FLASH;
    if(!strcmp(s,"U_Handflare"))return BF_FLARE;
    if(!strcmp(s,"U_M67")||!strcmp(s,"U_Grenade_RGO")||!strcmp(s,"U_V40"))return BF_FRAG;
    return BF_UNKNOWN;
}
/* Only called after both class gadgets have been verified. Retain the
   original fallback and roll limit when smoke is unavailable. */
static inline int bf_accept_kit(int row,int quickBox,int quickPack,int kind,unsigned tries){
    if(row==0 && tries<300)return kind==BF_SMOKE && (quickBox || quickPack || tries>=120);
    if(row==2)return quickBox || (tries>=150 && quickPack) || tries>=210;
    return quickBox || (tries>=90 && quickPack) || tries>=160;
}
static inline int bf_screen_time(float distance,unsigned age){
    return distance>=8 && distance<=21 && age+105+(unsigned)(distance*12)<360;
}
/* Facing zero points along +Z. Positive yaw turns left in this host. */
static inline int bf_clock(float x,float z,float yaw){
    if(!isfinite(x+z+yaw) || hypotf(x,z)<1.f)return -1;
    float a=x*sinf(yaw)+z*cosf(yaw),b=z*sinf(yaw)-x*cosf(yaw);
    return ((int)floorf(.5f+atan2f(b,a)*(6.f/3.14159265f))+12)%12;
}
static inline float bf_segment(float ax,float az,float bx,float bz,float px,float pz){
    float x=bx-ax,z=bz-az;
    return bf_unit(((px-ax)*x+(pz-az)*z)/fmaxf(.001f,x*x+z*z));
}
static inline int bf_cloud(const float *a,const float *b,const float *p,float radius){
    float t=bf_segment(a[0],a[2],b[0],b[2],p[0],p[2]);
    float x=a[0]+t*(b[0]-a[0])-p[0],y=a[1]+t*(b[1]-a[1])-p[1],z=a[2]+t*(b[2]-a[2])-p[2];
    return fabsf(y)<3.1f && x*x+z*z<radius*radius;
}
static inline int bf_lane_bounds(const float *a,const float *b,const float *p,float radius,float height){
    float t=bf_segment(a[0],a[2],b[0],b[2],p[0],p[2]);
    float x=a[0]+t*(b[0]-a[0])-p[0],y=a[1]+t*(b[1]-a[1])-p[1],z=a[2]+t*(b[2]-a[2])-p[2];
    return fabsf(y)<height && x*x+z*z<radius*radius;
}
static inline int bf_lane(const float *a,const float *b,const float *p){
    return bf_lane_bounds(a,b,p,1.4f,1.8f);
}
/* The terrain ray ignores characters. Keep a body-sized proxy around a
   teammate's centre and extra muzzle room even on an FF-off server. */
static inline int bf_shot_lane(const float *a,const float *b,const float *p,int ffOff){
    if(ffOff!=1)return bf_lane(a,b,p);
    float x=p[0]-a[0],z=p[2]-a[2];
    return bf_lane_bounds(a,b,p,x*x+z*z<4.f?.65f:.45f,1.2f);
}
#include "advice_policy.h"
typedef struct {
    float model[4],p[4],confidence,prior,chance,roll;
    unsigned allowed;
    int rule,action;
} BFTiming;
static inline unsigned bf_delay(int action,unsigned seed){
    return (action==2?11u:2u)+seed%5;
}
/* One draw over hold, immediate burst, delayed burst and suppression.
   A plan that would start after expiry must become a hold. Never turn
   the probability of a late shot into an earlier shot. */
static inline BFTiming bf_timing(const float *x,int enabled,int style,int support,
                                 unsigned remaining,unsigned seed){
    BFTiming d={.p={1},.prior=1,.allowed=1,.roll=(seed>>8)*(1.f/16777216.f)};
    for(int k=0;k<8;k++)if(!(x[k]>=0 && x[k]<=1))return d;
    float certainty=x[0]*(1-.66f*x[1]);
    if(certainty<.29f || x[1]>=1 || x[5]<7.f/30 || remaining<=bf_delay(1,seed))return d;
    d.allowed|=2u|8u;
    if(remaining>bf_delay(2,seed))d.allowed|=4u;
    d.rule=x[1]>.65f?0:x[7]>.1f && support && x[5]>=22.f/30?3:x[1]<.25f?2:1;
    d.chance=bf_unit(.13f+.52f*certainty+(style==BF_RUSH?.13f:style==BF_HOLD?-.11f:0)
                     +(support || style==BF_PIN?.11f:0));
    if(enabled){
        float y[4];memcpy(y,bf_weights+208,sizeof y);
        for(int h=0;h<16;h++){
            float v=bf_weights[128+h];
            for(int k=0;k<8;k++)v+=bf_weights[k*16+h]*x[k];
            if(v>0)for(int j=0;j<4;j++)y[j]+=v*bf_weights[144+4*h+j];
        }
        /* Temper exploration on the synthetic peek policy (T = 2/3). */
        for(int k=0;k<4;k++)y[k]*=1.5f;
        if(bp_advice_prob(y,15u,d.model,&d.confidence)==BP_AD_DRAW)
            d.prior=.26f-.18f*d.confidence;
    }
    for(int k=1;k<4;k++)if(d.allowed&(1u<<k)){
        d.p[k]=(1-d.prior)*d.model[k]+(d.rule==k?d.prior*d.chance:0);
        d.p[0]-=d.p[k];
    }
    d.p[0]=fmaxf(0,d.p[0]);
    d.action=bp_advice_sample(d.p,d.roll);
    return d;
}
static inline unsigned bf_age(int source){
    return source==BF_EYE?118u:source==BF_EAR?66u:source==BF_RADAR?100u:78u;
}
static inline int bf_usable(unsigned now,unsigned stamp,int src){
    return src>0 && src<=BF_FALL && stamp && now-stamp<bf_age(src);
}
static inline int bf_call_safe(float d,float y,unsigned since,int busy){
    return !busy && d>=0 && d<=43 && fabsf(y)<3.25f && since>100;
}
static inline int bf_depleted(int total,int high){
    return total>=0 && high>0 && total*5<=high*2;
}
#endif
