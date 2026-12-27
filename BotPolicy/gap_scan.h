#ifndef BP_GAP_SCAN_H
#define BP_GAP_SCAN_H
#include "gap.h"
typedef struct {float edge,lip,width,height,land,chance;int deep;} BPGapLine;
/* All probes run on the server thread. A preview has no authority to
   jump. The actual takeoff repeats the tests from the soldier's position. */
static int bp_gap_scan(const float *p,float yaw,float err,float speed,
                       float gx,float gz,BPGapLine *line){
    float x=sinf(yaw),z=cosf(yaw),hit[3],q[3];
    if(bp_gap_floor(p,x,z,1.32f,0,hit) ||
       !bp_gap_floor(p,x,z,.42f,0,hit) || fabsf(hit[1]-p[1])>.2f ||
       nav_is_water(g_nav,p[0],p[1],p[2]))return 0;
    float edge=bp_gap_floor(p,x,z,.84f,0,hit)?.84f:.42f,lip=0;
    for(int j=0;j<=6;j++){
        float t=1.65f+j*.28f;
        if(bp_gap_floor(p,x,z,t,0,q)){lip=t;break;}
    }
    if(lip==0 || nav_is_water(g_nav,q[0],q[1],q[2]))return 0;
    float width=0;
    for(int j=1;j<=10;j++){
        float t=lip+j*.42f;
        if(!bp_gap_floor(p,x,z,t,0,hit) || fabsf(hit[1]-q[1])>.2f)break;
        width=j*.42f;
    }
    float rise=q[1]-p[1];
    float chance=bp_gap_chance(speed,edge,lip,width,rise,err);
    if(chance<.87f)return 0;
    float foot[]={p[0]+1.32f*x,p[1]+.06f,p[2]+1.32f*z};
    float below[]={foot[0],p[1]-3.5f,foot[2]};
    int deep=!ray_hit(foot,below,NULL,NULL);
    float land=.25f*(1+sqrtf(1-rise/.54f))*speed;
    if(land<lip+.25f || land>lip+width-.25f)return 0;
    /* A fall between elevated surfaces needs a wider landing margin and
       an exit. Conservatively require a flat runout past predicted impact. */
    if(deep && (chance<.955f || land<lip+.45f || land>lip+width-.85f ||
       !bp_gap_floor(p,x,z,land+.8f,0,hit) || fabsf(hit[1]-q[1])>.2f))return 0;
    for(int sign=-1;sign<=1;sign+=2){
        if(!bp_gap_floor(p,x,z,land,sign*.37f,hit) || fabsf(hit[1]-q[1])>.2f)return 0;
        for(int k=0;k<2;k++){
            float a[]={p[0]+sign*.28f*z,p[1]+(k?1.75f:.25f),p[2]-sign*.28f*x};
            for(int step=1;step<=4;step++){
                float t=step*.25f;
                float b[]={p[0]+sign*.28f*z+land*t*x,
                    p[1]+(k?1.75f:.25f)+rise*t+4*t*(1-t)*(k?.73f:.34f),
                    p[2]-sign*.28f*x+land*t*z};
                if(!bf_line_open(a,b))return 0;
                for(int j=0;j<3;j++)a[j]=b[j];
            }
        }
    }
    float center[]={p[0]+land*x,q[1],p[2]+land*z};
    if(!nav_snap(g_nav,center[0],center[1],center[2],hit) ||
       fabsf(hit[1]-q[1])>.55f || bp_metres(center,hit)>1.35f ||
       !bpz_progress(p,hit,gx,gz))return 0;
    *line=(BPGapLine){edge,lip,width,q[1],land,chance,deep};
    return 1;
}
#endif
