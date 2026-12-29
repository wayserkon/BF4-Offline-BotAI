#pragma once
#include "path_search.h"
enum {BPL_SAMPLES=17,BPL_STEPS=40,BPL_PEERS=18};
typedef struct {
    float p[BPL_SAMPLES][3];
    int n;
} BPLTrail;
static inline float bpl_range(const float *a,const float *b){
    return hypotf(a[0]-b[0],a[2]-b[2]);
}
/* A large distance travelled in a small area, with repeated returns.
   A stair climb, straight sprint, or a stationary guard is not a loop. */
static int bpl_loop(BPLTrail *t,const float *p,int crowded){
    if(t->n==BPL_SAMPLES){
        memmove(t->p,t->p+1,(BPL_SAMPLES-1)*sizeof t->p[0]);t->n--;
    }
    memcpy(t->p[t->n++],p,sizeof t->p[0]);
    if(t->n<BPL_SAMPLES)return 0;
    float walk=0,radius=0,lo=p[1],hi=p[1];int visits=0;
    for(int k=0;k<t->n-1;k++){
        float step=bpl_range(t->p[k],t->p[k+1]);
        if(step>4 || fabsf(t->p[k][1]-t->p[k+1][1])>2.5f){t->n=0;return 0;}
        lo=fminf(lo,t->p[k][1]);hi=fmaxf(hi,t->p[k][1]);
        walk+=step;
        float dist=bpl_range(p,t->p[k]);
        radius=fmaxf(radius,dist);
        if(k<t->n-7 && dist<3.5f && fabsf(p[1]-t->p[k][1])<1.3f)visits++;
    }
    return walk>=(crowded?4.5f:7.f) && radius<10 && visits>=2 &&
           hi-lo<1.8f && bpl_range(p,t->p[0])<fminf(5,.45f*walk);
}
/* A soldier pressed against a raised first step can be completely still.
   Only consider a distant order and a full, flat four-second history. */
static inline int bpl_pinned(const BPLTrail *t,const float *p,const float *step,
                             float gx,float gz){
    if(t->n!=BPL_SAMPLES || !step || !(hypotf(gx-p[0],gz-p[2])>45))return 0;
    float rise=step[1]-p[1];
    if(!(rise>.55f && rise<2.45f && bpl_range(p,step)<1.45f))return 0;
    for(int j=0;j<t->n;j++)
        if(bpl_range(t->p[j],p)>.85f || fabsf(t->p[j][1]-p[1])>.28f)return 0;
    return 1;
}
/* Some stair approaches end at a flat node in front of the actual rise.
   Permit the same bounded exit search after four seconds without motion.
   Never skip to the next node or infer that the upper floor is clear. */
static inline int bpl_stair_pin(const BPLTrail *t,const float *p,const float *step,
                                float gx,float gz){
    if(!step || t->n!=BPL_SAMPLES || !(bpl_range(p,step)<2.1f &&
       fabsf(step[1]-p[1])<.5f && bpl_range(step,step+3)<4.6f &&
       step[4]-p[1]>1.25f && step[4]-p[1]<2.45f &&
       hypotf(gx-p[0],gz-p[2])>45))return 0;
    for(int j=0;j<t->n;j++)
        if(bpl_range(t->p[j],p)>.65f || fabsf(t->p[j][1]-p[1])>.23f)return 0;
    return 1;
}
typedef struct {
    int root,n,peers,seed,avoid;
    float goal[3],crowd[BPL_PEERS][3],failed[3];
    int successes;
    float proven[4][3];
    BPLTrail trail;
    BPNTransition transition;
    int path[BPL_STEPS+1];
} BPLQuery;
/* Equal endpoint heights can hide a flight of stairs in between. */
static inline int bpl_layered(const BPNMap *m,const BPLQuery *q,float y){
    float low=y,high=y;
    for(int k=0;k<q->n;k++){
        float h=m->v[q->path[k]].y;
        low=fminf(low,h);high=fmaxf(high,h);
    }
    return high-low>1.05f;
}
/* Bounded local search on the worker's immutable graph. Walk both ways
   across each stair link. The destination can lie behind the current goal
   when it is necessary to leave a dead end. */
static int bpl_find(const BPNMap *m,BPLQuery *s,BPNWork *w){
    s->n=0;
    if((unsigned)s->root>=m->n || !m->v[s->root].links ||
       (unsigned)s->peers>BPL_PEERS || (unsigned)s->successes>4 ||
       (unsigned)s->trail.n>BPL_SAMPLES)return 0;
    float start[3];bpn_pos(m,s->root,start);
    float len=bpl_range(start,s->goal),dy=s->goal[1]-start[1];
    float best=-1e6f;int pick=-1;
    w->n=w->used=0;memset(w->seen,0,sizeof w->seen);
    bpn_push(w,s->root,-1,0,0);
    int depth[BPN_LIMIT];int inspected=0;
    while(w->n && ++inspected<=1800){
        int k=bpn_pop(w),id=w->v[k].id,parent=w->v[k].parent;
        depth[k]=parent<0?0:depth[parent]+1;
        float p[3];bpn_pos(m,id,p);
        float dist=bpl_range(p,start),rise=p[1]-start[1];
        if((dist>=10 || (dist>=5 && fabsf(rise)>=2.6f)) && bpn_degree(m->v[id].links)>=2){
            float fresh=14;
            for(int j=0;j<s->trail.n;j++)
                fresh=fminf(fresh,bpl_range(p,s->trail.p[j])+fabsf(p[1]-s->trail.p[j][1]));
            float change=fabsf(dy)-fabsf(s->goal[1]-p[1]);
            float score=.58f*(len-bpl_range(p,s->goal))+.92f*fresh+
                 3.4f*fmaxf(-4,fminf(6,change))+(change>2.6f?68.f:0)+.36f*bpn_degree(m->v[id].links)-
                 .37f*w->v[k].cost-.66f*fmaxf(0,dist-14);
            float bonus=0;
            for(int j=0;j<s->successes;j++)
                if(fabsf(p[1]-s->proven[j][1])<1.5f)
                    bonus=fmaxf(bonus,6-bpl_range(p,s->proven[j]));
            score+=bonus;
            if(score>best){best=score;pick=k;}
        }
        if(depth[k]>=BPL_STEPS || dist>49)continue;
        for(int u=0;u<8;u++){
            int d=(u+s->seed)&7,v=bpn_next(m,id,d);
            if(v<0 || bpn_next(m,v,(d+4)&7)!=id || fabsf(m->v[v].y-p[1])>1.55f)continue;
            float q[3];bpn_pos(m,v,q);
            float penalty=0;
            for(int j=0;j<s->peers;j++){
                const float *r=s->crowd[j];
                if(fabsf(q[1]-r[1])<1.6f)
                    penalty+=fmaxf(0,3.8f-fabsf(q[0]-r[0])-fabsf(q[2]-r[2]));
            }
            penalty=fminf(penalty,9);
            penalty+=bpn_transition_cost(&s->transition,p[1],q);
            if(s->avoid && bpl_range(q,s->failed)<2.5f && fabsf(q[1]-s->failed[1])<1.6f)penalty+=22;
            bpn_push(w,v,k,w->v[k].cost+m->step*(d&1?1.414214f:1)+penalty,0);
        }
    }
    if(pick<0)return 0;
    s->n=depth[pick]+1;
    for(int j=s->n-1;j>=0;j--){s->path[j]=w->v[pick].id;pick=w->v[pick].parent;}
    return s->n;
}
