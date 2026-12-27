#pragma once
#include "terrain.h"
#include "path_search.h"
enum {BPA_NORMAL,BPA_KEEP,BPA_DIVERT,BPA_PUSH};
typedef struct {
    int enabled,anchor,allies,fires,smokes,roll,choice,unused;
    float ally[40][3],fire[24][3],smoke[12][3],point[3];
    float risk,terrain;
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
/* Score the actual approach, not a straight line through the map. Only
   the distances before entrances diverge matter, not the shared flag. */
static BPAGate bpa_gate(const BPNMap *m,const BPNPath *a,int n,const BPAFront *s){
    BPAGate pick={0};float origin[3],goal[3];
    bpn_pos(m,a->start,origin);bpn_pos(m,a->end,goal);
    for(int k=2;k<n-1 && k<=27;k+=2){
        int v=a->nodes[k];
        float p[3];bpn_pos(m,v,p);
        float r=hypotf(p[0]-origin[0],p[2]-origin[2]);
        if(r<5 || r>48 || hypotf(p[0]-goal[0],p[2]-goal[2])<4)continue;
        float y[BPT_OUT];bpt_predict(m,v,y);
        int crowd=bpa_near(p,s->ally,s->allies,7,2.2f);
        int fighting=bpa_near(p,s->fire,s->fires,11,3.2f);
        int obscured=bpa_near(p,s->smoke,s->smokes,7,3);
        float vertical=goal[1]-p[1];
        float link=vertical>2?y[1]:vertical< -2?y[2]:0;
        float terrain=(1-y[0])*.72f-.32f*link-.10f*y[3]+.08f*y[4];
        float risk=fminf(3,.79f*fighting+1.75f*obscured);
        float cost=risk+.41f*fminf(6,crowd)+terrain;
        if(!pick.at || cost>pick.cost)
            pick=(BPAGate){{p[0],p[1],p[2]},risk,terrain,cost,crowd,
                           fighting>=2 || obscured || (fighting && crowd>=2),k};
    }
    return pick;
}
static int bpa_plan(const BPNMap *m,BPNPath *a,BPAFront *s,BPNWork *w){
    int n=bpn_route(m,a,w);
    s->choice=BPA_NORMAL;s->unused=0;
    if(!s->enabled || n<5 || a->swam || a->leg || a->expanded>5500)return n;
    BPAGate front=bpa_gate(m,a,n,s);
    if(!front.at)return n;
    memcpy(s->point,front.p,12);s->risk=front.risk;s->terrain=front.terrain;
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
