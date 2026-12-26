/* Read only a local trial survey. Use the exact server's layer matching. */
#include <stdio.h>
#include <io.h>
#include <fcntl.h>
#include "nav.h"
int main(int argc,char **argv){
    if(argc!=2)return 1;
    NavGrid *g=nav_load(argv[1]);
    if(!g)return 2;
    _setmode(_fileno(stdout),_O_BINARY);
    for(int i=0;i<g->w*g->h*NAV_LAYERS;i++){
        int row[8];
        for(int d=0;d<8;d++)row[d]=nav_step_node(g,i,d);
        if(fwrite(row,sizeof row,1,stdout)!=1)return 3;
    }
    nav_free(g);
    return 0;
}
