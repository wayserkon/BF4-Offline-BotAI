/* Procedural two-platform fixture. No game process or engine geometry. */
#include <stdio.h>
#include <math.h>
#include "hit_zone.h"
static float elevation, lip, width, half, ceiling, floorY, snapError;
static int wet, g_nav;
static int bp_gap_floor(const float *p,float x,float z,float dist,float side,float *out){
    float a=p[0]+x*dist+z*side,b=p[2]+z*dist-x*side;
    if(b>.92f && (b<lip || b>lip+width || fabsf(a)>half))return 0;
    out[0]=a;out[1]=b>.92f?elevation:0;out[2]=b;
    return 1;
}
static int nav_is_water(int grid,float x,float y,float z){return wet && z>1;}
static int ray_hit(float *a,float *b,float *out,float *n){return floorY>=b[1];}
static int bf_line_open(float *a,float *b){return a[1]<ceiling && b[1]<ceiling;}
static int nav_snap(int grid,float x,float y,float z,float *out){
    out[0]=x;out[1]=y+snapError;out[2]=z;return 1;
}
static float bp_metres(float *a,float *b){
    return hypotf(a[1]-b[1],hypotf(a[0]-b[0],a[2]-b[2]));
}
#include "gap_scan.h"
#define CHECK(e) do{if(!(e)){fprintf(stderr,"gap failure at %d\n",__LINE__);return 1;}}while(0)
int main(void){
    float p[3]={0};
    BPGapLine line;
    lip=1.65f;width=5;half=2;ceiling=4;floorY=-12;
    CHECK(bp_gap_scan(p,0,0,6,0,12,&line) && line.deep);
    CHECK(line.land>line.lip && line.land<line.lip+line.width);
    CHECK(!bp_gap_scan(p,0,0,6,0,-12,&line));
    ceiling=2.15f;CHECK(!bp_gap_scan(p,0,0,6,0,12,&line));ceiling=4;
    half=.32f;CHECK(!bp_gap_scan(p,0,0,6,0,12,&line));half=2;
    lip=3.7f;CHECK(!bp_gap_scan(p,0,0,6,0,12,&line));lip=1.65f;
    elevation=-2;CHECK(!bp_gap_scan(p,0,0,6,0,12,&line));elevation=0;
    snapError=-1;CHECK(!bp_gap_scan(p,0,0,6,0,12,&line));snapError=0;
    wet=1;CHECK(!bp_gap_scan(p,0,0,6,0,12,&line));wet=0;
    width=1.1f;CHECK(!bp_gap_scan(p,0,0,6,0,12,&line));width=5;
    floorY=-2;CHECK(bp_gap_scan(p,0,0,6,0,12,&line) && !line.deep);
    puts("Gap clearance, landing, floor and goal tests passed");
    return 0;
}
