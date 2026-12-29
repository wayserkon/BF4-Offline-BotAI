#pragma once
#include "field.h"
#include "balance.h"
#include "siege_weights.h"

#include "siege_roles.h"
#include "lane_policy.h"
typedef struct {unsigned last, since; float level; unsigned lastTrap;} BPSiege;

/* A different floor can be within the same horizontal capture radius. */
static inline int bp_raid_sector(float metres,float dy,int taking){
    return metres<=(taking?12.f:5.f) && fabsf(dy)<=2.3f;
}
static inline unsigned bp_raid_duration(float metres){
    return (unsigned)fminf(4800,fmaxf(2160,600+metres*17));
}

/* Evaluate every strategy tick, never once per bot. Loss of all flags is
   sufficient evidence. A sole owned flag needs local pressure or isolation. */
static inline float bp_siege_sample(BPSiege *s,unsigned f,int total,int held,int other,
                                    int alive,int home,int busy,int advanced,int contested){
    if(!s->last || f<s->last || f-s->last>360)*s=(BPSiege){0};
    if(f==s->last)return s->level;
    unsigned dt=s->last?f-s->last:0;
    s->last=f;
    float crowd=home/fmaxf(1,alive),fire=busy/fmaxf(1,alive);
    int inferior=total>=2 && other>held && other*2>=total && held*3<=total;
    int trapped=!held || (alive>=4 && advanced*4<alive &&
        ((crowd>=.40f && (contested || fire>=.13f || crowd>=.60f)) ||
         (contested && crowd>=.22f) || (crowd>=.25f && fire>=.32f) ||
         (!advanced && alive>=8 && crowd>=.32f && busy>=1)));
    /* A fresh wave can briefly dilute the share around the last flag.
       Keep the warning through a short dip only while nobody has reached
       the next objective. Weak samples cannot renew the grace period. */
    if(!inferior || held!=1 || advanced || alive<8)s->lastTrap=0;
    else if(trapped)s->lastTrap=f;
    else if(s->lastTrap && f-s->lastTrap<=330 && crowd>=.20f && (busy || contested))
        trapped=1;
    else s->lastTrap=0;
    /* A briefly neutralised middle flag is an opportunity to finish
       breaking out. Do not drop the assault while the team is still
       bottled up. A neutral opening alone cannot start a siege. */
    int relief=s->level>0 && held==other && held>0 && held*3<=total &&
               advanced*4<alive && crowd>.35f;
    if(relief){
        /* One or two runners can neutralise B with almost everyone else
           still at home. Give reinforcements time to cross the first gate. */
        float fade=crowd>=.60f && advanced*8<alive ? 3000.f:2100.f;
        s->level=fmaxf(0,s->level-dt/fade);
        if(!s->level)s->since=0;
    }else if(inferior && trapped){
        if(!s->since)s->since=f;
        if(f-s->since>=(held?540u:360u) || s->level>0){
            float urgency=held?bf_unit(.46f+.44f*crowd+.32f*fire+.16f*contested):1.f;
            s->level+=fminf(dt/720.f,fmaxf(-(float)dt/1440.f,urgency-s->level));
        }
    }else{
        s->since=0;
        s->level=fmaxf(0,s->level-dt/(inferior?1440.f:720.f));
        if(held>other || held*2>total)s->level=0;
    }
    return s->level;
}

/* Same-life 9 m progress within six seconds towards the nearest unowned
   point. The training trace contains no private opponent positions. */
static inline float bp_advance_odds(float hp,int enemy,int medic,float distance,
                                    float height,int nearby,int engaged,int ahead){
    float h=bf_unit(hp/100),d=bf_unit(distance/160),n=bf_unit(nearby/8.f),e=bf_unit(engaged/4.f);
    float x[]={1,h,!!enemy,!!medic,d,bf_unit(fabsf(height)/10),n,e,bf_unit(ahead/6.f),
               n*e,d*d,h*!!enemy};
    float y=0;
    for(int j=0;j<12;j++)y+=bp_advance_w[j]*x[j];
    return 1.f/(1.f+expf(-y));
}

/* Learned six-second movement logit, using the same units as train_siege.py.
   A separate preference for space away from the fight matters because the
   historical policy often advanced towards, rather than around, a firefight. */
static inline float bp_raid_logit(float hp,int enemy,int around,int engaged,float offset,
                                  float dist,float height,float separation,int fire,int allies){
    float d=bf_unit(dist/240);
    float x[]={1,bf_unit(hp/100),!!enemy,bf_unit(around/8.f),bf_unit(engaged/4.f),
        bf_unit(offset/70),d,d*d,bf_unit(fabsf(height)/10),bf_unit(separation/160),
        bf_unit(fire/4.f),bf_unit(allies/7.f)};
    float score=0;
    for(int j=0;j<12;j++)score+=bp_raid_w[j]*x[j];
    return score;
}

/* Expected share failing to gain 12 m or reach the target within nine
   seconds. Each strategic snapshot represents a whole team. */
static inline float bp_stall_odds(float recent,float contact,float nearFlag,float distance,
                                  float health,float held,float enemy){
    float x[]={1,recent,contact,nearFlag,distance,health,held,enemy},y=0;
    for(int j=0;j<8;j++)y+=bp_stall_w[j]*x[j];
    return 1.f/(1.f+expf(-y));
}
/* Stay is the other action. Squad budget and this prior limit simultaneous
   departures even if several equally good distant flags exist. */
static inline float bp_stay_cost(float stall,float level,int role){
    return 4.85f-3.95f*bf_unit((stall-.36f)/.42f)-1.65f*level-(role==BP_RAID?.8f:0);
}
static inline float bp_depth(const float *start,const float *goal,const float *p,float front){
    float dx=goal[0]-start[0],dz=goal[2]-start[2],length=hypotf(dx,dz);
    if(length<55 || fabsf(p[1]-goal[1])>14)return 0;
    float along=((p[0]-start[0])*dx+(p[2]-start[2])*dz)/length;
    float gap=hypotf(goal[0]-p[0],goal[2]-p[2]);
    if(along<fmaxf(front+10,.48f*length) || gap>fminf(94,length-32))return 0;
    return .5f+.5f*bf_unit(1-gap/94);
}

/* A raid can start without an order. Measure progress along the axis
   from the home sector through the observed front, not distance from HQ.
   A flank still has to be beyond the line, not just off to the side. */
typedef struct {
    char *home,*target;
    unsigned last;
    int start,goal;
    float origin[3],dx,dz,front,length,confidence;
} BPContactLine;
static inline float bp_behind(const BPContactLine *line,const float *p,unsigned f){
    if(!line->last || f-line->last>540 || !(line->confidence>0))return 0;
    float x=p[0]-line->origin[0],z=p[2]-line->origin[2];
    float along=x*line->dx+z*line->dz,across=fabsf(x*line->dz-z*line->dx);
    if(!isfinite(along+across) || along>line->length+36 ||
       across>fminf(120,.45f*line->length+20) || along<38 || along<line->front+13)return 0;
    return (.55f+.45f*bf_unit((along-line->front-13)/40))*line->confidence;
}

/* The last action is staying with the current orders. Normalise the flag
   family so adding an equally good flag does not multiply the raid odds. */
static inline int bp_raid_sample(const float score[32],float stay,unsigned seed,float *mass){
    float best=stay,weights[32]={0},sum=0;int count=0;
    *mass=0;
    for(int k=0;k<32;k++)if(isfinite(score[k])){count++;best=fmaxf(best,score[k]);}
    if(!count || !isfinite(stay))return -1;
    for(int k=0;k<32;k++)if(isfinite(score[k])){
        weights[k]=expf(score[k]-best)/count;sum+=weights[k];
    }
    float all=sum+expf(stay-best);
    *mass=sum/all;
    float roll=(bf_mix(seed)>>8)*(1.f/16777216.f)*all;
    for(int k=0;k<32;k++)if((roll-=weights[k])<0)return k;
    return -1;
}

static inline int bp_pass_contact(float drive,float distance,float alignment,int attacked,
                                  unsigned draw){
    if(!(drive>0) || attacked || distance<18 || (alignment>.80f && distance<32))return 0;
    float pass=bf_unit(drive)*bf_unit((distance-15)/14)*(alignment>.80f?.65f:1.f);
    return draw%1000<1000*pass;
}

typedef struct {int n,smoke;float odds,value[3];} BPWave;
typedef struct {float x,z,drive;} BPFlank;
/* One draw for a short crossing, shared by all peripheral candidates.
   Retaliation, direct orders and an existing engagement take precedence. */
static inline int bp_focus_roll(BPFlank a,float value,unsigned seed){
    return a.drive>.18f && seed%1000<1000*bf_unit(.27f+.48f*a.drive+.23f*(value-.5f));
}
static inline int bp_peripheral(BPFlank a,float x,float z){
    float length=hypotf(x,z);
    return length>=18 && a.drive>.18f && x*a.x+z*a.z<.40f*length;
}
/* Credit evasion even when forced back. During an offensive step replace
   part of the distance bonus with progress along the chosen corridor. */
static inline float bp_step_credit(BPFlank a,float x,float z){
    float travel=bf_unit(hypotf(x,z)/2.2f);
    return a.drive>0?.40f*travel+.60f*bf_unit((x*a.x+z*a.z)/1.65f):travel;
}
/* When the home flag is lost a route on one side of the spawn-to-home
   axis may still be in the middle of the next leg. Count actual bodies
   between the rear entrance and the second cut, not assigned wings. */
static inline int bp_gate_side(const float *p,float length){
    if(!(length>=65 && length<=200 && p[0]>=-32 && p[0]<=.58f*length &&
         fabsf(p[1])<=5 && fabsf(p[2])<=60))return 0;
    return bpl_band(p[2],length);
}
static inline int bp_gap_side(int left,int right){
    return left>=3 && right<=1?1:right>=3 && left<=1?-1:0;
}
static inline int bp_gap_runner(const float *p,int side){
    /* Never send an already committed soldier back across the other wing. */
    return side && p[0]>=-130 && p[0]<=18 && fabsf(p[1])<=6 &&
           p[2]*side>=(p[0]<-48?-24:-17) && p[2]*side<=49;
}
static inline float bp_gap_odds(float pressure,float value,int covered){
    return bf_unit(.63f+.28f*pressure+.4f*(value-.5f)-.22f*covered);
}
/* A teammate can deploy on the opposite side of the squad. For a long
   approach, estimate the value of continuing on the local side, retaining
   the original capture objective. The caller samples once per wave/life. */
static inline float bp_outer_odds(float lateral,float along,float length,float pressure,
                                  int role,float advantage,int covered){
    float span=fabsf(lateral);
    if(role<BP_SPLIT || !(pressure>=.45f && length>=65 && span>=23 && span<=70 &&
       along>=-42 && along<.64f*length && isfinite(advantage)))return 0;
    float logit=-.85f+1.45f*pressure+1.2f*bf_unit((span-23)/22.f)+
        1.8f*advantage+.35f*(role==BP_RAID)-.52f*covered;
    return 1.f/(1.f+expf(-logit));
}
static inline int bp_outer_recall(float along,float toward,float lateral,float across){
    return toward<along-8 || (toward<along+18 && fabsf(lateral-across)>21);
}
/* Select a mobile squad for each side before balancing the remaining headcount.
   Existing orders and physical position discourage mid-wave crossings. */
static inline void bp_wave_wings(const BPWave *wave,const unsigned char *roles,
                                 const float *lateral,signed char *wing,unsigned seed){
    int count[2]={0},done[33]={0};
    signed char old[33];memcpy(old,wing,33);memset(wing,0,33);
    int first=bf_mix(seed+107)%2;
    for(int j=0;j<32;j++){
        int side=j<2?(first^j):count[1]<count[0];
        int sign=2*side-1,best=0;
        float merit=-INFINITY;
        for(int q=1;q<=32;q++)if(!done[q] && wave[q].n && roles[q]>=BP_SPLIT){
            float reach=wave[q].odds/wave[q].n;
            float loc=fmaxf(-1,fminf(1,lateral[q]/(18*wave[q].n)));
            float score=sign*(.82f*loc+.38f*old[q])+.32f*reach+wave[q].value[sign+1]+
                .058f*fminf(wave[q].n,4)+.08f*(roles[q]==BP_RAID)+
                .15f*(bf_mix(seed+q*331u)%1000)*.001f;
            if(score>merit){merit=score;best=q;}
        }
        if(!best)break;
        if(j>=2 && lateral[best]*sign< -14*wave[best].n){side^=1;sign=-sign;}
        wing[best]=(signed char)sign;done[best]=1;count[side]+=wave[best].n;
    }
}
/* Ordinary approaches share one physical leg, even if some squads are
   heading for the next flag beyond it. Retain the centre and both wings
   without giving healthy teams any of the siege bonuses. */
static inline void bp_march_wings(const BPWave *wave,const float *lateral,
                                  signed char *wing,unsigned seed){
    unsigned char roles[33]={0};
    int n=0;
    for(int q=1;q<=32;q++)if(wave[q].n){roles[q]=BP_SPLIT;n++;}
    int centre=n?(n+2)/3:0;
    for(int j=0;j<centre;j++){
        float best=-INFINITY;int anchor=0;
        for(int q=1;q<=32;q++)if(roles[q]){
            float score=wave[q].value[1]+.08f*fminf(5,wave[q].n)-fabsf(lateral[q]/wave[q].n)*.05f
                      -.76f*!!wing[q]+.12f*(bf_mix(seed+q*131u)%1000)*.001f;
            if(score>best){anchor=q;best=score;}
        }
        roles[anchor]=0;
    }
    /* If only one flank is available, keep it on its current side. */
    if(n-centre==1){
        for(int q=1;q<=32;q++)if(roles[q]){
            int sign=wing[q];
            if(fabsf(lateral[q])>5*wave[q].n)sign=lateral[q]>0?1:-1;
            if(!sign){
                float prob=bf_unit(.5f+.65f*(wave[q].value[2]-wave[q].value[0]));
                sign=bf_mix(seed+q)%1000<1000*prob?1:-1;
            }
            memset(wing,0,33);wing[q]=(signed char)sign;return;
        }
    }
    bp_wave_wings(wave,roles,lateral,wing,seed);
}
/* Keep one squad on the front. Rank mobile squads once per wave. */
static inline void bp_wave_roles(const BPWave *wave,unsigned char *roles,float level,
                                int targets,unsigned seed){
    int candidates[32],n=0;
    float merit[33]={0};
    memset(roles,0,33);
    if(level<.18f || !targets)return;
    for(int q=1;q<=32;q++)if(wave[q].n){
        merit[q]=wave[q].odds/wave[q].n+.055f*fminf(wave[q].n,4)+
            .12f*!!wave[q].smoke+.18f*(bf_mix(seed+q*479u)%1000)*.001f;
        int j=n++;
        while(j && merit[candidates[j-1]]<merit[q]){candidates[j]=candidates[j-1];j--;}
        candidates[j]=q;
        roles[q]=BP_SPLIT;
    }
    if(!n)return;
    roles[candidates[0]]=BP_FRONT;
    if(targets<2 || n<3)return;
    int quota=1+(n>=6 && level>=.6f);
    for(int j=1;j<n-1 && quota;j++){
        int q=candidates[j];
        float p=.22f+.44f*level+.26f*wave[q].odds/wave[q].n;
        if((j==1 && n>=5 && level>=.55f) || bf_mix(seed+q*809u)%1000<1000*p){
            roles[q]=BP_RAID;quota--;
        }
    }
}

/* Preserve the ticket streak independently. One losing side, one set of
   selected bots, no stacking. Zero tickets also means disabled in the UI. */
static inline BPBalance bp_siege_balance(BPBalance b,int a,int c,float first,float second){
    if(!b.round || a<=0 || c<=0)return (BPBalance){0};
    if(first==second)return b;
    int side=first>second?1:2;
    float level=fmaxf(first,second);
    if((side==1?a-c:c-a)>.06f*fmaxf(400,fmaxf(a,c)))return b;
    if(level>b.level){b.side=side;b.level=level;}
    return b;
}
