#include "metro_gates.h"
typedef struct {
    char *life;
    unsigned serial,sample,seen,after,until,advanced,failedAt,published;
    int n,k;
    int observed,checked;
    unsigned retryTrack;
    unsigned repairs,probe,hop,look;
    unsigned bendAt,bendRetry;
    int bend;
    float bendBest;
    float path[2*(BPL_STEPS+1)][3];
    float failed[3],dest[3],origin[3],point[3],best;
    BPLTrail trail;
} BPLState;
/* Follow just one measured bend. Bail out on a blocked entrance even if
   the agent keeps moving across the mouth of the passage. */
static int bpl_bend(BPLState *a,unsigned f,const float *p,int id,float gx,float gz,
                    float *x,float *z){
    float dist=hypotf(p[0]-gx,p[2]-gz);
    if(a->bend!=id || dist+.3f<a->bendBest){
        a->bend=id;a->bendBest=dist;a->bendAt=f;
    }else if(f-a->bendAt>48){
        a->bend=0;a->bendRetry=f+165;
        return 0;
    }
    *x=gx;*z=gz;return 1;
}
/* A concourse. Both stairs run across the approach axis. The first
   coarse node on the far side of the railing can look closer than the
   landing. Stay on the tread and turn through the opening on our side.
   Leave the parallel lower passage and the two outer approaches alone. */
static int bpl_metro_landing(BPLState *a,unsigned f,const float *p,float tx,float tz,
                             float *x,float *z){
    if(!(tz>-536 && fabsf(tx-p[0])<1.55f*(tz-p[2]) &&
         p[1]>62.55f && p[1]<65.15f && p[0]>-206.2f && p[0]<-189.95f &&
         p[2]>-544.55f && p[2]<-539.55f))return 0;
    if(p[0]>-197.18f){
        if(p[2]>-542.42f)return 0;
        return bpl_bend(a,f,p,6,-197.9f,-543.55f,x,z);
    }
    if(p[0]<-201.12f){
        if(p[2]>-542.42f)return 0;
        return bpl_bend(a,f,p,7,-200.25f,-543.46f,x,z);
    }
    if(p[1]<63.95f)return 0;
    return bpl_bend(a,f,p,8,fmaxf(-200.35f,fminf(-197.75f,p[0])),-537.4f,x,z);
}
/* C-side spawn, lower passage. The fine grid points through two corners:
   actual exits crossed Z=-220 west of X=-167.1, then Z=-226.5 west
   of X=-171.0. Follow only the two bends, never the parallel tunnel,
   reverse traffic or an order inside the passage. */
static int bpl_metro_bends(BPLState *a,const NavGrid *grid,unsigned f,const float *p,
                            float tx,float tz,float *x,float *z){
    /* Approach to B. Follow a cluster of completed same-floor walks,
       lining up on the near side rather than cutting across the fixtures.
       The two outside routes and travel in the reverse direction stay free. */
    if(p[2]>-439.5f && p[2]<-432.15f && p[0]>-202.86f && p[0]<-178.9f &&
       p[1]>64.32f && p[1]<64.94f && tz>-426 && fabsf(tx-p[0])<1.2f*(tz-p[2]) &&
       f>=a->bendRetry && bpn_metro_grid(grid)){
        int k=0;
        for(int j=1;j<(int)(sizeof bpl_gates/sizeof bpl_gates[0]);j++)
            if(fabsf(p[0]-bpl_gates[j])<fabsf(p[0]-bpl_gates[k]))k=j;
        float delta=fabsf(p[0]-bpl_gates[k]);
        float tolerance=a->bend==40+k && f-a->bendAt<50?.38f:.21f;
        if(p[2]<-434.18f && delta>tolerance)
            return bpl_bend(a,f,p,20+k,bpl_gates[k],-435.96f,x,z);
        if(delta<.48f)
            return bpl_bend(a,f,p,40+k,bpl_gates[k],-430.62f,x,z);
    }
    /* A east, upper floor. A squad spawn can be inside the blind spur.
       The next coarse waypoint may be across the end wall. The gap at
       the back of the recess leads to a narrow stem, not to the adjacent
       passage. Completed walks changed corridors around Z=-540. */
    if(p[2]>-542.6f && p[2]<-514.64f && p[0]>-169.48f && p[0]<-146.9f &&
       p[1]>64.05f && p[1]<65.1f && tz>-500 && fabsf(tx-p[0])<1.4f*(tz-p[2]) &&
       f>=a->bendRetry && bpn_metro_grid(grid)){
        int recess=p[2]>-518.7f && p[0]<-154.19f;
        int stem=p[0]>-163.6f && p[0]<-158.15f;
        if(recess && fabsf(p[0]+161.2f)>.81f)
            return bpl_bend(a,f,p,17,-161.2f,-516.0f,x,z);
        if((recess || stem) && p[2]>-539.3f)
            return bpl_bend(a,f,p,18,-161.2f,-540.75f,x,z);
        if(p[2]<=-539.3f && (stem || (a->bend==19 && f-a->bendAt<=48)))
            return bpl_bend(a,f,p,19,-144.8f,-540.1f,x,z);
    }
    if(p[2]<-530 && f>=a->bendRetry && bpn_metro_grid(grid))
        return bpl_metro_landing(a,f,p,tx,tz,x,z);
    /* A, raised island. The east waypoint is behind a second, lengthwise
       railing. Take the open end on this floor before turning north.
       Do not steer the adjacent, lower east passage onto the island. */
    if(p[2]>-527.8f && p[2]<-518.8f && p[0]>-204.8f && p[0]<-198.04f &&
       p[1]>64.88f && p[1]<65.96f && tz>-512 && fabsf(tx-p[0])<1.4f*(tz-p[2]) &&
       f>=a->bendRetry && bpn_metro_grid(grid)){
        if(p[0]>-203.32f && p[2]<-520.53f)
            return bpl_bend(a,f,p,11,-204.45f,-521.87f,x,z);
        if(p[0]<=-202.93f)
            return bpl_bend(a,f,p,12,-203.87f,-517.03f,x,z);
    }
    /* C, finish the upper turn before the split. The floor directly
       below this bend has a different exit, checked by the lip probe. */
    if(p[2]<=-230 && p[2]>-236.5f && p[1]>59.05f && p[1]<59.55f &&
       p[0]>-175.6f && p[0]<-172.3f && tz<-244 && fabsf(tx-p[0])<1.4f*(p[2]-tz) &&
       f>=a->bendRetry && bpn_metro_grid(grid)){
        if(p[2]>-234.15f && p[0]>-174.15f)
            return bpl_bend(a,f,p,13,-174.68f,-234.25f,x,z);
        return bpl_bend(a,f,p,14,-175.45f,-237.32f,x,z);
    }
    /* Already on the west fork. Keep the upper pavement underfoot instead
       of cutting the corner into the lower trench. Leave the east fork free. */
    if(p[2]<-238.6f && p[2]>-244.65f && p[1]>59.08f && p[1]<59.52f &&
       p[0]<-176.73f && p[0]>-179.4f && tz<-250 && fabsf(tx-p[0])<1.4f*(p[2]-tz) &&
       f>=a->bendRetry && bpn_metro_grid(grid)){
        if(p[2]>-240.6f)
            return bpl_bend(a,f,p,15,-177.48f,-241.04f,x,z);
        return bpl_bend(a,f,p,16,-178.95f,-245.85f,x,z);
    }
    /* West concourse, forward only. The short chest ray usually misses
       the low edge at Z=-520.2. Approach the observed gap before turning. */
    if(p[2]>-528.9f && p[2]<-518.55f && p[0]>-249.1f && p[0]<-239.9f &&
       p[1]>64.05f && p[1]<65.1f && tz>-510 && fabsf(tx-p[0])<1.4f*(tz-p[2]) &&
       f>=a->bendRetry && bpn_metro_grid(grid)){
        if(p[0]>-246.65f && p[2]<-520.05f)
            return bpl_bend(a,f,p,9,-247.55f,-521.45f,x,z);
        if(p[0]<=-246.15f)
            return bpl_bend(a,f,p,10,-247.05f,-516.75f,x,z);
    }
    if(!(p[2]<-213 && p[2]>-230 && p[1]>58.05f && p[1]<59.65f &&
         p[0]>-174 && p[0]<-162.3f && tz<-244 && fabsf(tx-p[0])<1.4f*(p[2]-tz)) ||
       f<a->bendRetry || !bpn_metro_grid(grid))return 0;
    static const float via[][2]={{-168.1f,-218.85f},{-169.3f,-222.1f},
                                  {-170.1f,-224.35f},{-171.95f,-226.25f},{-173.25f,-231.55f}};
    int k;
    if(p[2]>-220.55f && p[0]>-167.48f)k=0;
    else if(p[2]>-221.45f)k=1;
    else if(p[2]>-223.65f)k=2;
    else if(p[2]>-226.45f && p[0]>-171.44f)k=3;
    else k=4;
    /* Stay in the measured lane. Do not pull a soldier walking through
       the other opening back towards the obstacle. */
    if(p[0]<via[k][0]-1.1f || p[0]>via[k][0]+4.35f)return 0;
    return bpl_bend(a,f,p,k+1,via[k][0],via[k][1],x,z);
}
/* A descending grid sample can be directly below the soldier. Walk to
   the next tread only when the full-width lip and dry landing are clear. */
static int bpl_descent(const float *p,const float *q){
    float d=bpl_range(p,q),drop=p[1]-q[1];
    if(!(d>1.1f && d<=3.35f && drop>.7f && drop<=1.65f))return 0;
    float dx=(q[0]-p[0])/d,dz=(q[2]-p[2])/d;
    for(int j=-1;j<=1;j++){
        float x=.26f*j*dz,z=-.26f*j*dx;
        float a[]={p[0]+x,p[1]+.35f,p[2]+z},b[]={q[0]+x,a[1],q[2]+z};
        if(!bf_line_open(a,b))return 0;
        a[1]+=1.15f;b[1]+=1.15f;
        if(!bf_line_open(a,b))return 0;
        float down[]={b[0],q[1]-.35f,b[2]},hit[3],n[3];
        if(ray_hit(b,down,hit,n)<=0 || !sane_pos(hit) || n[1]<.74f ||
           fabsf(hit[1]-q[1])>.25f || nav_is_water(g_nav,hit[0],hit[1],hit[2]))return 0;
    }
    float mid[]={(p[0]+q[0])*.5f,p[1]+.35f,(p[2]+q[2])*.5f};
    float down[]={mid[0],q[1]-.3f,mid[2]},hit[3],n[3];
    return ray_hit(mid,down,hit,n)>0 && sane_pos(hit) && n[1]>.7f &&
           !nav_is_water(g_nav,hit[0],hit[1],hit[2]);
}
/* Two turns around an obstructed corner, with a checked return to the
   original route. Only one bot may run this probe per server frame. */
static int bpl_step(const float *p,float x,float z,float *hit){
    float up[]={x,p[1]+.79f,z},down[]={x,p[1]-.95f,z},normal[3];
    return ray_hit(up,down,hit,normal)>0 && normal[1]>.70f && sane_pos(hit) &&
        !nav_is_water(g_nav,hit[0],hit[1],hit[2]) && bf_floor_link(p,hit);
}
static int bpl_bridge(int i,BPLState *a,const float *p,unsigned f){
    static unsigned spent;
    if(spent==f || a->n+2>2*(BPL_STEPS+1))return 0;
    spent=f;
    int k=a->k;
    const float *w=a->point;
    if(k+1<a->n && bpl_range(p,w)<1.85f && bpl_range(p,a->path[k+1])<5 &&
       fabsf(a->path[k+1][1]-p[1])<1.05f)w=a->path[++k];
    float r=bpl_range(p,w);
    if(!(r>.45f) || fabsf(w[1]-p[1])>1.5f)return 0;
    a->probe=f+42;
    if(k>a->k && bf_floor_link(p,w)){a->k=k;return 1;}
    float dx=(w[0]-p[0])/r,dz=(w[2]-p[2])/r,t=fminf(3.3f,r)/r;
    /* Limit the second offset, but validate all the way back to the
       actual waypoint. A clear first 3 m may end on the wrong side of a wall. */
    float x=p[0]+t*(w[0]-p[0]),z=p[2]+t*(w[2]-p[2]);
    for(int j=0;j<6;j++){
        float offset=((i+j)&1?1.f:-1.f)*(j<2?1.22f:1.82f);
        float along=j<2?.64f:j<4?-.48f:1.25f;
        float first[3],next[3];
        if(!bpl_step(p,p[0]+along*dx+offset*dz,p[2]+along*dz-offset*dx,first))continue;
        int n=1;
        if(!bf_floor_link(first,w)){
            if(!bpl_step(first,x+offset*dz,z-offset*dx,next) ||
               !bf_floor_link(next,w))continue;
            n=2;
        }
        memmove(a->path+k+n,a->path+k,(a->n-k)*sizeof a->path[0]);
        memcpy(a->path[k],first,12);
        if(n==2)memcpy(a->path[k+1],next,12);
        a->n+=n;a->k=k;a->until+=n*28;
        if(bpg_trial)bot_log("egress: bend b=%d turns=%d",i,n);
        return 1;
    }
    return 0;
}
