#include <stdio.h>
#include <fcntl.h>
#include <io.h>
#include "arena_routes.h"
int main(int argc,char **argv){
    if(argc!=2)return 1;
    NavGrid *g=nav_load(argv[1]);
    if(!g)return 2;
    _setmode(_fileno(stdin),_O_BINARY);
    _setmode(_fileno(stdout),_O_BINARY);
    int sample[3];
    while(fread(sample,sizeof(sample),1,stdin)==1){
        float quality[2],goal[2][3];
        v2_routes(g,sample[0],sample[1],sample[2],quality,goal);
        if(fwrite(quality,sizeof(quality),1,stdout)!=1)return 3;
    }
    nav_free(g);
    return 0;
}
