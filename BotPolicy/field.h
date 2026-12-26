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
    return quickBox || (tries>=90 && quickPack) || tries>=160;
}
static inline int bf_screen_time(float distance,unsigned age){
    return distance>=8 && distance<=21 && age+105+(unsigned)(distance*12)<360;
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
static inline int bf_lane(const float *a,const float *b,const float *p){
    float t=bf_segment(a[0],a[2],b[0],b[2],p[0],p[2]);
    float x=a[0]+t*(b[0]-a[0])-p[0],y=a[1]+t*(b[1]-a[1])-p[1],z=a[2]+t*(b[2]-a[2])-p[2];
    return fabsf(y)<1.8f && x*x+z*z<1.4f*1.4f;
}
static inline int bf_timing(const float *x){
    float y[4];memcpy(y,bf_weights+208,sizeof y);
    for(int k=0;k<8;k++)if(!(x[k]>=0 && x[k]<=1))return 0;
    for(int h=0;h<16;h++){
        float v=bf_weights[128+h];
        for(int k=0;k<8;k++)v+=bf_weights[k*16+h]*x[k];
        if(v>0)for(int j=0;j<4;j++)y[j]+=v*bf_weights[144+4*h+j];
    }
    int best=0;
    for(int j=1;j<4;j++)if(y[j]>y[best])best=j;
    return best;
}
static inline int bf_roll(int action,unsigned roll,float certainty,int style,int support){
    if(!action || !(certainty>=.29f))return 0;
    float chance=.13f+.52f*certainty+(style==BF_RUSH?.13f:style==BF_HOLD?-.11f:0);
    if(support || style==BF_PIN)chance+=.11f;
    return roll%100<chance*100;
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
