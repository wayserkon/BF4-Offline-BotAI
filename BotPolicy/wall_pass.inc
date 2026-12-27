/* The grid can contain an edge straight through an intact fence. Walk
   a short chain of real floor contacts parallel to the face, and only
   commit if there is also room to get to its far side. */
enum { BPW_DEPTH=7, BPW_MAX=24 };
/* Track actual travel, including backwards and sideways motion. */
typedef struct {
    char *life;
    float origin[3],target[3];
    unsigned seen,since,retry,until,attempt;
} BPWProgress;
/* A sidestep alone cannot recover a route from a disconnected floor.
   Keep the existing timer while the original recovery inputs run. */
static int bpw_no_path(const char *level,int count){
    return !count && level && !strcmp(level,"XP0_Metro_ConquestLarge0");
}
/* The original stuck check can reissue a 72-frame side step every
   61 frames. Leave one recovery window after repeated failed steps. */
static int bpw_yield_side(unsigned f,unsigned until,unsigned since,int failures){
    return failures>=2 && f-since>=126 && f<until && until-f<=15;
}
static int bpw_stalled(BPWProgress *s,char *life,const float *p,unsigned f){
    if(s->life!=life || f-s->seen>8){
        *s=(BPWProgress){.life=life,.since=f};
        memcpy(s->origin,p,12);
    }
    s->seen=f;
    if(bpl_range(s->origin,p)>1.35f || fabsf(s->origin[1]-p[1])>.95f){
        s->since=f;
        memcpy(s->origin,p,12);
    }
    return f-s->since>=156 && f>=s->retry;
}
typedef struct {
    float path[BPW_MAX][3];
    int n,k;
} BPWPath;
static int bpw_find(BPWPath *out,const float *p,float nx,float nz,float gap,int first){
    BPWPath side[2]={0};
    int live=3;
    /* Start a little way off the wall. Keep the other end of the
       crossing well beyond the plane, even at an oblique approach. */
    float back=fmaxf(0,.99f-gap);
    for(int depth=0;depth<BPW_DEPTH && live;depth++){
        for(int j=0;j<2;j++){
            if(!(live&(1<<j)))continue;
            BPWPath *a=side+j;
            const float *prev=depth?a->path[depth-1]:p;
            float *q=a->path[depth];
            float offset=(j?-first:first)*(1.48f+1.82f*depth);
            if(!bpl_step(prev,p[0]-back*nx+offset*nz,p[2]-back*nz-offset*nx,q) ||
               fabsf(q[1]-p[1])>1.45f){
                live&=~(1<<j);continue;
            }
            float across=gap+back+1.56f;
            if(!bpl_step(q,q[0]+across*nx,q[2]+across*nz,a->path[depth+1]))continue;
            a->n=depth+2;*out=*a;return 1;
        }
    }
    return 0;
}

/* Small live floor graph in wall coordinates. Edges are checked in the
   engine on the main thread in slices, never handed to pool workers. */
enum { BPW_BACK=7, BPW_FRONT=3, BPW_SIDE=11, BPW_WIDTH=BPW_SIDE*2+1,
       BPW_CELLS=(1+BPW_BACK+BPW_FRONT)*BPW_WIDTH };
typedef struct {
    float p[3];
    int x,z,parent,depth;
} BPWCell;
typedef struct {
    BPWCell cell[BPW_CELLS];
    const BPNMap *rejoin;
    unsigned char seen[BPW_CELLS];
    int head,n,first;
    float nx,nz,gap;
    BPWPath flank[2];
    int parallel,live,exits;
} BPWSearch;
static void bpw_begin(BPWSearch *s,const float *p,float nx,float nz,float gap,int first){
    s->rejoin=NULL;s->exits=1;
    s->head=0;s->n=1;s->first=first;
    s->nx=nx;s->nz=nz;s->gap=gap;
    s->parallel=0;s->live=3;
    memset(s->seen,0,sizeof s->seen);
    s->seen[BPW_BACK*BPW_WIDTH+BPW_SIDE]=1;
    s->cell[0]=(BPWCell){.parent=-1};
    memcpy(s->cell[0].p,p,12);
}
/* A nearby XZ cell can belong to a platform above us, or the floor below.
   Check all six layers of the nearest cell before trusting that surface. */
static int bpw_connected(const BPNMap *m,const float *p,int degree){
    if(!m->v || !isfinite(p[0]+p[1]+p[2]))return 0;
    int x=(int)floorf((p[0]-m->x)/m->step+.5f);
    int z=(int)floorf((p[2]-m->z)/m->step+.5f);
    if((unsigned)x>=m->w || (unsigned)z>=m->h)return 0;
    const BPNCell *cell=m->v+6*(x+m->w*z);
    for(int k=0;k<6;k++)
        if(cell[k].links && !(cell[k].links&BPN_WATER) &&
           fabsf(cell[k].y-p[1])<.6f && bpn_degree(cell[k].links)>=degree)return 1;
    return 0;
}
static int bpw_mapped(const BPNMap *m,const float *p){
    return bpw_connected(m,p,1);
}
/* For a long wall, check a strip set back from protruding posts. Both
   sides advance together so the first viable opening wins. Every step,
   including the crossing itself, still needs body and floor clearance. */
static int bpw_strip(BPWSearch *s,BPWPath *out){
    const float *p=s->cell[0].p;
    int side=s->parallel&1,k=s->parallel++/2;
    if(!(s->live&(1<<side)))return 0;
    BPWPath *a=s->flank+side;
    float *q=a->path[k];
    float back=fmaxf(1.35f,2.55f-s->gap);
    float dz=k*2.16f*(side?-s->first:s->first);
    if(!bpl_step(k?a->path[k-1]:p,p[0]-back*s->nx+dz*s->nz,
                 p[2]-back*s->nz-dz*s->nx,q) || fabsf(q[1]-p[1])>1.65f){
        s->live&=~(1<<side);return 0;
    }
    if(k<2)return 0;
    float reach=back+s->gap+1.46f;
    if(!bpl_step(q,q[0]+reach*s->nx,q[2]+reach*s->nz,a->path[k+1]))return 0;
    a->n=k+2;a->k=0;*out=*a;
    return 1;
}
/* Return 1 with an actual crossing, 0 while pending, -1 on exhaustion. */
static int bpw_search(BPWSearch *s,BPWPath *out,int budget){
    const float *p=s->cell[0].p;
    while(budget-->0){
        if((s->head>=16 || s->head==s->n) && s->live && s->parallel<2*17){
            if(bpw_strip(s,out))return 1;
            continue;
        }
        if(s->head==s->n)return -1;
        int parent=s->head++;
        const BPWCell *u=s->cell+parent;
        if(u->depth>=BPW_MAX)continue;
        for(int j=0;j<4;j++){
            int x=u->x+(j==0?1:j==3?-1:0);
            int z=u->z+s->first*(j==1?1:j==2?-1:0);
            if(x < -BPW_BACK || x>BPW_FRONT || z < -BPW_SIDE || z>BPW_SIDE)continue;
            int id=(x+BPW_BACK)*BPW_WIDTH+z+BPW_SIDE;
            if(s->seen[id])continue;
            float a=x*1.32f,b=z*1.32f,hit[3];
            if(!bpl_step(u->p,p[0]+a*s->nx+b*s->nz,p[2]+a*s->nz-b*s->nx,hit) ||
               fabsf(hit[1]-p[1])>1.75f)continue;
            s->seen[id]=1;
            int k=s->n++;
            BPWCell *v=s->cell+k;
            *v=(BPWCell){.x=x,.z=z,.parent=parent,.depth=u->depth+1};
            memcpy(v->p,hit,12);
            if(s->rejoin){
                if(a*a+b*b<16 || !bpw_connected(s->rejoin,hit,s->exits))continue;
            }else if(a<s->gap+1.25f)continue;
            out->n=v->depth;out->k=0;
            for(int t=out->n-1;t>=0;t--){
                memcpy(out->path[t],s->cell[k].p,12);
                k=s->cell[k].parent;
            }
            return 1;
        }
    }
    return 0;
}
