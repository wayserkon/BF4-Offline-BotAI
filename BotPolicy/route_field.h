#ifndef BP_ROUTE_FIELD_H
#define BP_ROUTE_FIELD_H
#include <limits.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
typedef struct {
    char magic[4],level[32];
    float x,z,cell,goal[3];
    unsigned w,h,lanes,rows;
} BPRHeader;
typedef struct {float y;uint32_t way[3];} BPRNode;
typedef struct {BPRHeader h;BPRNode *nodes;} BPRGrid;
static int bpr_load(BPRGrid *g,FILE *f,const char *level){
    BPRHeader h;
    if(!f || fread(&h,sizeof h,1,f)!=1 || (memcmp(h.magic,"BFR1",4) && memcmp(h.magic,"BFR2",4)) ||
       strncmp(h.level,level,32) || !(h.cell>=.4f && h.cell<=1.5f) ||
       !isfinite(h.x+h.z+h.goal[0]+h.goal[1]+h.goal[2]) ||
       !h.w || !h.h || h.w>290 || h.h>290 || !h.lanes || h.lanes>3 ||
       !h.rows || h.rows>h.w*h.h*6)return 0;
    BPRNode *nodes=calloc(h.w*h.h*6,sizeof *nodes);
    if(!nodes)return 0;
    unsigned prev=0;
    for(unsigned j=0;j<h.rows;j++){
        unsigned i;
        if(fread(&i,4,1,f)!=1 || i>=h.w*h.h*6 || (j && i<=prev) ||
           fread(nodes+i,sizeof *nodes,1,f)!=1 || !isfinite(nodes[i].y))goto fail;
        for(unsigned k=0;k<h.lanes;k++)if((nodes[i].way[k]>>16)>48)goto fail;
        prev=i;
    }
    if(fgetc(f)!=EOF || ferror(f))goto fail;
    *g=(BPRGrid){h,nodes};return 1;
fail:
    free(nodes);return 0;
}
static float bpr_x(const BPRGrid *g,int i){return g->h.x+g->h.cell*(i/6%g->h.w);}
static float bpr_z(const BPRGrid *g,int i){return g->h.z+g->h.cell*(i/6/g->h.w);}
static int bpr_near(const BPRGrid *g,const float *p){
    if(!g->nodes)return -1;
    float x=(p[0]-g->h.x)/g->h.cell,z=(p[2]-g->h.z)/g->h.cell;
    if(!(x>=0 && x<g->h.w && z>=0 && z<g->h.h))return -1;
    float best=1.6f;int node=-1;
    for(int v=(int)roundf(z)-2;v<=(int)roundf(z)+2;v++){
        if((unsigned)v>=g->h.h)continue;
        for(int u=(int)roundf(x)-2;u<=(int)roundf(x)+2;u++){
            if((unsigned)u>=g->h.w)continue;
            float d=((x-u)*(x-u)+(z-v)*(z-v))*g->h.cell*g->h.cell;
            if(d>=best)continue;
            int j=(v*g->h.w+u)*6;
            for(int i=j;i<j+6;i++){
                BPRNode *n=g->nodes+i;
                if(!(n->way[0]|n->way[1]|n->way[2]))continue;
                float dy=p[1]-n->y,s=d+1.6f*dy*dy;
                if(s<best){best=s;node=i;}
            }
        }
    }
    return node;
}
static int bpr_next(const BPRGrid *g,int i,int lane){
    static const int dx[]={1,1,0,-1,-1,-1,0,1},dz[]={0,1,1,1,0,-1,-1,-1};
    unsigned way=g->nodes[i].way[lane],a=(way>>16);
    if(!a || a>48 || (way&65535)>=(g->h.magic[3]=='2'?3600:1350))return -1;
    int dir=(a-1)/6,x=(int)(i/6%g->h.w)+dx[dir],z=(int)(i/6/g->h.w)+dz[dir];
    if((unsigned)x>=g->h.w || (unsigned)z>=g->h.h)return -1;
    int j=(z*g->h.w+x)*6+(a-1)%6;
    float dy=g->nodes[j].y-g->nodes[i].y;
    if(dy> .62f || dy< -1.26f || (g->nodes[j].way[lane]&65535)>=(way&65535))return -1;
    return j;
}
/* Two cost fields may describe the very same exit at a choke. */
static int bpr_shared_exit(const BPRGrid *g,int i,int a,int b){
    for(int n=0;n<4;n++){
        int u=bpr_next(g,i,a),v=bpr_next(g,i,b);
        if(u!=v)return 0;
        if(u<0)break;
        i=u;
    }
    return 1;
}
/* The first field may already penalize stalls. Keep that preference,
   but let a few teammates from other squads outweigh it during a push.
   Price is only used to rank valid fields, never to create new links. */
static int bpr_lane_price(int cost,int lane,int noise,int others,int mates,float split){
    int price=cost+(lane?0:-140)+noise+9*(others+mates);
    if(split>0){
        int offset=(lane?0:36)+26*others-19*mates-noise/2;
        price+=(int)(split*offset);
    }
    return price;
}
/* A candidate for a physical clearance test, never an unconditional skip. */
static int bpr_beyond(const BPRGrid *g,int i,int lane,const float *p,float *q){
    for(int n=0;n<6;n++){
        i=bpr_next(g,i,lane);
        if(i<0 || fabsf(g->nodes[i].y-p[1])>.85f)return 0;
        float x=bpr_x(g,i),z=bpr_z(g,i),len=hypotf(x-p[0],z-p[2]);
        if(len>3.2f)return 0;
        if(len<1.9f)continue;
        q[0]=x;q[1]=g->nodes[i].y;q[2]=z;return 1;
    }
    return 0;
}
/* Look ahead on straight runs only. Never smooth across a switchback. */
static int bpr_aim(const BPRGrid *g,int i,int k,float *out){
    int j=bpr_next(g,i,k);
    if(j<0)return 0;
    float dx=bpr_x(g,j)-bpr_x(g,i),dz=bpr_z(g,j)-bpr_z(g,i);
    for(int n=1;n<6;n++){
        int v=bpr_next(g,j,k);
        if(v<0)break;
        float x=bpr_x(g,v)-bpr_x(g,i),z=bpr_z(g,v)-bpr_z(g,i);
        if(x*dx+z*dz<=0 || x*x+z*z>9 || fabsf(x*dz-z*dx)>.54f*g->h.cell*(n+1))break;
        float ux=bpr_x(g,v)-bpr_x(g,j),uz=bpr_z(g,v)-bpr_z(g,j);
        if(ux*dx+uz*dz<=.01f)break;
        j=v;
    }
    out[0]=bpr_x(g,j);out[1]=g->nodes[j].y;out[2]=bpr_z(g,j);
    return 1;
}
/* A field can also guide a soldier past a bottleneck on the way to a more
   distant assignment. Recheck the heading when the assignment changes. */
static int bpr_aligned(const float *p,const float *via,float tx,float tz){
    float dx=via[0]-p[0],dz=via[2]-p[2];
    float x=tx-p[0],z=tz-p[2],len=hypotf(x,z),gap=hypotf(dx,dz);
    return gap>=5 && len>=gap-9 && len>=6 && dx*x+dz*z>.78f*len*gap;
}
#endif
