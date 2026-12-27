/* Synthetic multi-floor goal plus an optional read-only check of a local
   Metro navigation cache. This never saves or changes the cache. */
#include "layer.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define REQUIRE(x) do { if(!(x)){fprintf(stderr,"floor test line %d: %s\n",__LINE__,#x);return 1;} } while(0)
int main(int argc,char **argv){
    NavGrid g={0};
    float alt[9*NAV_LAYERS]={0};
    unsigned char flags[9*NAV_LAYERS]={0},edges[9*NAV_LAYERS]={0};
    int labels[9*NAV_LAYERS]={0};
    g.w=g.h=3;g.cell=2;g.height=alt;g.flags=flags;g.edges=edges;
    for(int k=0;k<9;k++){
        int i=k*NAV_LAYERS;
        alt[i]=14;alt[i+1]=9;
        flags[i]=flags[i+1]=NAV_WALKABLE;
        edges[i]=edges[i+1]=0xff;labels[i]=3;labels[i+1]=1;
    }
    float x=2,y=NAN,z=2;
    REQUIRE(bp_floor_goal(&g,labels,1,&x,&y,&z) && y==9);
    REQUIRE(!bp_floor_goal(&g,labels,3,&x,&y,&z) && y==9);
    y=NAN;
    REQUIRE(!bp_floor_goal(&g,labels,2,&x,&y,&z) && isnan(y));
    REQUIRE(!bp_floor_goal(&g,NULL,1,&x,&y,&z));
    for(int i=1;i<9*NAV_LAYERS;i+=NAV_LAYERS)flags[i]|=NAV_WATER;
    REQUIRE(!bp_floor_goal(&g,labels,1,&x,&y,&z));
    x=999;REQUIRE(!bp_floor_goal(&g,labels,1,&x,&y,&z));
    puts("Floor selection scenarios: 6 passed");
    float water[]={2,17.5f,2},start_p[3];
    REQUIRE(!bp_swim_origin(&g,water,start_p));
    for(int i=0;i<9*NAV_LAYERS;i+=NAV_LAYERS)flags[i]|=NAV_WATER;
    REQUIRE(bp_swim_origin(&g,water,start_p) && start_p[1]==14 && water[1]==17.5f);
    REQUIRE(bp_water_weapon(&g,water));
    int deck=4*NAV_LAYERS+2;
    flags[deck]=NAV_WALKABLE;alt[deck]=17.3f;
    REQUIRE(!bp_water_weapon(&g,water));
    flags[deck]=flags[4*NAV_LAYERS]=0;
    REQUIRE(bp_water_weapon(&g,water));
    flags[4*NAV_LAYERS]=NAV_WALKABLE|NAV_WATER;
    water[1]=21;REQUIRE(!bp_water_weapon(&g,water));
    puts("Weapon use on water and bridges: 4 passed");
    water[1]=16; REQUIRE(!bp_swim_origin(&g,water,start_p));
    water[1]=30; REQUIRE(!bp_swim_origin(&g,water,start_p));
    water[1]=17.5f;water[0]=NAN;REQUIRE(!bp_swim_origin(&g,water,start_p));
    puts("Water origin scenarios: 5 passed");
    if(argc!=2)return 0;
    NavGrid *grid=nav_load(argv[1]);
    REQUIRE(grid);
    if(strstr(grid->level,"MP_Siege")){
        float swim[]={3,59.6f,-281},out[3],route[3*256];
        REQUIRE(bp_swim_origin(grid,swim,out));
        REQUIRE(bp_water_weapon(grid,swim));
        REQUIRE(bp_water_weapon(grid,(float[]){-10.267f,59.463f,-246.818f}));
        REQUIRE(!bp_water_weapon(grid,(float[]){98.716f,60.629f,-181.685f}));
        printf("Siege wet origin %.1f -> %.1f\n",swim[1],out[1]);
        int count=nav_find_path(grid,NULL,out[0],out[1],out[2],30,58.7f,-338,route,256);
        printf("Siege route %d waypoints, %s\n",count,nav_last_error());
        REQUIRE(count>0);
        return 0;
    }
    int *group=nav_twoway_labels(grid);
    REQUIRE(group);
    int start=nav_node_label(grid,group,-216,62.2f,-581);
    float ax=-199,ay=NAN,az=-406,path[3*256];
    int previous=nav_node_label(grid,group,ax,ay,az);
    REQUIRE(start>0 && bp_floor_goal(grid,group,start,&ax,&ay,&az));
    int target=nav_node_label(grid,group,ax,ay,az);
    int count=nav_find_path(grid,NULL,-216,62.2f,-581,ax,ay,az,path,256);
    printf("Metro source %d, default %d, selected %d, height %.1f, waypoints %d\n",
           start,previous,target,ay,count);
    REQUIRE(target==start && count>0);
    return 0;
}
