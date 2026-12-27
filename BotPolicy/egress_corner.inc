typedef struct {
    char *life;
    unsigned serial,sample,seen,after,until,advanced,failedAt,published;
    int n,k;
    int observed,checked;
    unsigned retryTrack;
    unsigned repairs,probe,hop,look;
    float path[2*(BPL_STEPS+1)][3];
    float failed[3],dest[3],origin[3],point[3],best;
    BPLTrail trail;
} BPLState;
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
