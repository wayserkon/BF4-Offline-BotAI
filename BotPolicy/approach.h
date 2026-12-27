#pragma once
#include "terrain.h"
#include "path_search.h"
#include "siege_roles.h"
enum {BPA_NORMAL,BPA_KEEP,BPA_DIVERT,BPA_PUSH};
typedef struct {
    int enabled,anchor,allies,fires,smokes,roll,choice,unused;
    float ally[40][3],fire[24][3],smoke[12][3],point[3];
    float risk,terrain;
    /* Snapshot only. A previous diversion remembers the gate it avoided
       as well as its own entrance, not a fixed world-space steering order. */
    float siege,blocked[3];
    int role,side,squad,goal;
    unsigned keepUntil,epoch;
    BPNWing wing;
    int wingUsed;
} BPAFront;
typedef struct {
    float p[3],risk,terrain,cost;
    int allies,pressure,at;
} BPAGate;
static int bpa_near(const float *p,const float q[][3],int n,float radius,float height){
    int count=0;
    for(int j=0;j<n;j++){
        float x=p[0]-q[j][0],z=p[2]-q[j][2];
        count+=fabsf(p[1]-q[j][1])<height && x*x+z*z<radius*radius;
    }
    return count;
}
static BPAGate bpa_sample(const BPNMap *m,int v,int at,const BPAFront *s,float goalY){
    float p[3],y[BPT_OUT];bpn_pos(m,v,p);bpt_predict(m,v,y);
    int crowd=bpa_near(p,s->ally,s->allies,7,2.2f);
    int fighting=bpa_near(p,s->fire,s->fires,11,3.2f);
    int obscured=bpa_near(p,s->smoke,s->smokes,7,3);
    float vertical=goalY-p[1];
    float link=vertical>2?y[1]:vertical< -2?y[2]:0;
    float terrain=(1-y[0])*.72f-.32f*link-.10f*y[3]+.08f*y[4];
    /* A smoke screen is a possible crossing, not evidence the route is
       closed. Never discount actual reports down to zero. */
    float risk=s->role?fminf(3,.79f*fighting)*(obscured?.73f:1):
                       fminf(3,.79f*fighting+1.75f*obscured);
    float cost=risk+.41f*fminf(6,crowd)+terrain;
    return (BPAGate){{p[0],p[1],p[2]},risk,terrain,cost,crowd,
                      fighting>=2 || obscured || (fighting && crowd>=2),at};
}
/* Score the actual approach, not a straight line through the map. Only
   the distances before entrances diverge matter, not the shared flag. */
static BPAGate bpa_gate(const BPNMap *m,const BPNPath *a,int n,const BPAFront *s){
    BPAGate pick={0};float origin[3],goal[3];
    float best=-INFINITY;
    bpn_pos(m,a->start,origin);bpn_pos(m,a->end,goal);
    for(int k=2;k<n-1 && k<=27;k+=2){
        int v=a->nodes[k];
        float p[3];bpn_pos(m,v,p);
        float r=hypotf(p[0]-origin[0],p[2]-origin[2]);
        if(r<5 || r>48 || hypotf(p[0]-goal[0],p[2]-goal[2])<4)continue;
        BPAGate gate=bpa_sample(m,v,k,s,goal[1]);
        /* The crowd at the shared spawn should not hide a fork ahead. */
        float score=gate.cost;
        if(s->role)score-=.033f*fabsf(r-22)+.29f*fmaxf(0,12-r);
        if(score>best){best=score;pick=gate;}
    }
    return pick;
}
/* Return the closest point on an actual path. Compare layers so a route
   through a tunnel below the gate still counts as a separate approach. */
static int bpa_closest(const BPNMap *m,const BPNPath *a,int n,const float *gate,float *gap){
    int at=0;float best=INFINITY;
    for(int k=0;k<n;k++){
        float p[3];bpn_pos(m,a->nodes[k],p);
        float dx=p[0]-gate[0],dy=p[1]-gate[1],dz=p[2]-gate[2];
        float d=dx*dx+dz*dz+4*dy*dy;
        if(d<best){best=d;at=k;}
    }
    *gap=sqrtf(best);return at;
}
/* An unused lane behind us is not a reason to run back to spawn. A
   necessary hairpin on the original connected route is still allowed. */
static int bpa_turnback(const BPNMap *m,const BPNPath *path,int count){
    float p[3],q[3],goal[3];
    bpn_pos(m,path->start,p);bpn_pos(m,path->end,goal);
    float dx=goal[0]-p[0],dz=goal[2]-p[2],len=hypotf(dx,dz);
    for(int j=1;j<count && j*m->step<=7;j++){
        bpn_pos(m,path->nodes[j],q);
        if((q[0]-p[0])*dx+(q[2]-p[2])*dz < -3.5f*len)return 1;
    }
    return 0;
}
/* Count forward distance, not nodes: a staircase, sideways walk or loop
   beside the first fork must not qualify as a sustained flank. Evaluate
   only the remaining leg when a path is refreshed halfway through. */
static int bpa_wing_gate(const BPNMap *m,const BPNPath *path,int count,
                         const BPNWing *axis,float here,float end){
    float begin=fmaxf(0,here),finish=fminf(axis->length,end);
    if(finish-begin<8)return 0;
    float limit=finish-fminf(16,.22f*(finish-begin));
    float target=begin+.38f*(limit-begin),progress=begin,covered=0,last=begin;
    float best=INFINITY;
    int run=0,gate=0;
    for(int k=1;k<count-1;k++){
        float p[3];bpn_pos(m,path->nodes[k],p);
        float along=bpn_forward(axis,p),side=bpn_lateral(axis,p);
        float next=fminf(limit,along),gain=fmaxf(0,next-progress);
        progress=fmaxf(progress,next);
        if(side<axis->width*.30f || along<begin || along>finish-3){run=0;continue;}
        if(gain>0){covered+=gain;last=next;}
        if(++run<3 || side<axis->width*.38f)continue;
        float score=fabsf(along-target)+.18f*fabsf(side-axis->width);
        if(score<best){best=score;gate=k;}
    }
    if(covered<.42f*(limit-begin) || last<begin+.74f*(limit-begin))return 0;
    return gate;
}
/* Try the squad's side before the short local detour. Role zero is an
   ordinary march. A front squad keeps the centre during a breakout. */
static int bpa_wing_path(const BPNMap *m,BPNPath *a,int n,BPAFront *s,BPNWork *w){
    const BPNWing *axis=&s->wing;
    if(!axis->sign || (s->role && s->role<BP_SPLIT) || n<8)return 0;
    float start[3],end[3];
    bpn_pos(m,a->start,start);bpn_pos(m,a->end,end);
    float here=bpn_forward(axis,start);
    if(here>axis->length-12 || bpn_forward(axis,end)<here+9 ||
       (here>8 && bpn_lateral(axis,start)<-.48f*axis->width))return 0;
    BPNPath path=*a;
    BPNWing route=*axis;
    route.outside=!s->role && !s->anchor && s->roll>=75 && axis->length>=80 &&
                  here>=-8 && start[1]-end[1]>=3;
    int count=bpn_search(m,&path,w,&route);
    if(count<5 || path.swam || path.leg || count>n+(route.outside?40:34) || count>n*1.65f+4 ||
       bpa_turnback(m,&path,count))return 0;
    int gate=bpa_wing_gate(m,&path,count,axis,here,bpn_forward(axis,end));
    if(!gate)return 0;
    BPAGate chosen=bpa_sample(m,path.nodes[gate],gate,s,end[1]);
    if(chosen.risk>=2.7f && s->risk<.5f && chosen.allies>=3)return 0;
    *a=path;
    if(gate<63)a->first&=(UINT64_C(1)<<(gate+1))-1;
    s->wingUsed=axis->sign;s->choice=BPA_DIVERT;s->unused=!chosen.allies;
    memcpy(s->point,chosen.p,12);
    s->risk=chosen.risk;s->terrain=chosen.terrain;
    return count;
}
/* Keep the connected front route if a flank is unavailable, excessively
   long or exposed. A cheap first search may also compare a third lane. */
static int bpa_breakout(const BPNMap *m,BPNPath *a,int n,BPAFront *s,BPNWork *w,BPAGate front){
    if(s->role==BP_FRONT){
        s->choice=BPA_KEEP;memcpy(s->point,front.p,12);return n;
    }
    float gap,preferred[3]={0};
    if(s->keepUntil){
        /* Do not switch back and forth as the crowd moves. Replanning
           still uses current blockers and the original objective. */
        bpa_closest(m,a,n,s->blocked,&gap);
        if(gap>=5){s->choice=BPA_DIVERT;return n;}
        memcpy(preferred,s->point,12);
        memcpy(s->point,front.p,12);
        memcpy(front.p,s->blocked,12);
    }else{
        memcpy(s->point,front.p,12);
        if(!front.pressure && !front.allies && s->role!=BP_RAID && s->roll>=25+40*s->siege)return n;
    }
    s->choice=BPA_PUSH;
    if(n<8 || a->jams>=8)return n;
    BPNPath alt=*a;
    int chosen=n,jams=a->jams,work=a->expanded;
    float avoid[3],best=INFINITY;memcpy(avoid,front.p,12);
    for(int pass=0;pass<2 && alt.jams<8;pass++){
        float *extra=alt.jam[alt.jams++];
        memcpy(extra,avoid,12);extra[3]=5+2*s->siege;
        int count=bpn_route(m,&alt,w);
        if(count<5 || alt.swam || alt.leg || count>n+22 || count>n*1.65f+3)break;
        int k=bpa_closest(m,&alt,count,front.p,&gap);
        if(gap<5 || k<2 || k>=count-2)break;
        if(s->keepUntil){
            /* Do not replace the previous flank with the opposite flank. */
            k=bpa_closest(m,&alt,count,preferred,&gap);
            if(gap>5 || k<2 || k>=count-2)break;
        }
        BPAGate other=bpa_sample(m,alt.nodes[k],k,s,m->v[a->end].y);
        float score=other.cost+.035f*(count-n);
        if(other.risk<=front.risk+.65f && other.cost<=front.cost+.2f+.23f*s->siege &&
           (s->keepUntil || other.allies<=front.allies || other.risk<front.risk) &&
           score<best && !bpa_turnback(m,&alt,count)){
            *a=alt;a->jams=jams;
            a->first&=(UINT64_C(1)<<((k<31?k:31)+1))-1;
            s->choice=BPA_DIVERT;s->unused=!other.allies;
            memcpy(s->blocked,front.p,12);memcpy(s->point,other.p,12);
            chosen=count;best=score;
        }
        if(s->keepUntil || (!other.allies && !other.risk) || work+alt.expanded>3500)break;
        memcpy(avoid,other.p,12);
    }
    return chosen;
}
static int bpa_plan(const BPNMap *m,BPNPath *a,BPAFront *s,BPNWork *w){
    int n=bpn_route(m,a,w);
    s->choice=BPA_NORMAL;s->unused=s->wingUsed=0;
    if(!s->enabled || n<5 || a->swam || a->leg || a->expanded>5500)return n;
    BPAGate front=bpa_gate(m,a,n,s);
    if(!front.at)return n;
    s->risk=front.risk;s->terrain=front.terrain;
    if(s->wing.sign){
        int count=bpa_wing_path(m,a,n,s,w);
        if(count){memcpy(s->blocked,front.p,12);return count;}
    }
    if(s->role)return bpa_breakout(m,a,n,s,w,front);
    memcpy(s->point,front.p,12);
    if(front.pressure && s->anchor){s->choice=BPA_KEEP;return n;}
    if(!front.pressure && (front.allies<4 || s->roll>=16))return n;
    /* Reserve a small fraction of squads for a direct screened push. */
    if(front.pressure && s->roll<12){s->choice=BPA_PUSH;return n;}
    BPNPath alt=*a;
    if(alt.jams>6)alt.jams=6;
    for(int attempt=0;attempt<2;attempt++){
        float *avoid=alt.jam[alt.jams++];
        memcpy(avoid,s->point,12);avoid[3]=6;
        int count=bpn_route(m,&alt,w);
        if(count<4 || alt.swam || alt.leg || count>n+22 || count>n*1.85f+4)break;
        BPAGate other=bpa_gate(m,&alt,count,s);
        if(!other.at)break;
        int separate=1;
        for(int j=1;j<count-1;j++){
            float p[3];bpn_pos(m,alt.nodes[j],p);
            if(fabsf(p[1]-front.p[1])<2.3f &&
               hypotf(p[0]-front.p[0],p[2]-front.p[2])<5){separate=0;break;}
        }
        if(separate && !other.pressure && (other.cost<front.cost-.22f || !other.allies)){
            if(!front.pressure || !other.allies || s->roll<74){
                *a=alt;
                /* Do not smooth the first turn straight back to the gate. */
                int keep=other.at<31?other.at:31;
                a->first&=(UINT64_C(1)<<(keep+1))-1;
                s->choice=BPA_DIVERT;s->unused=!other.allies;
                memcpy(s->point,other.p,12);
                return count;
            }
            break;
        }
        if(!front.pressure || !separate || alt.expanded>4000)break;
        memcpy(s->point,other.p,12);
    }
    memcpy(s->point,front.p,12);
    if(front.pressure)s->choice=BPA_PUSH;
    return n;
}
