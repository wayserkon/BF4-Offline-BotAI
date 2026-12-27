#include <stdio.h>
#include "close_arms.h"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"arms line %d: %s\n",__LINE__,#x);return 1;}}while(0)
int main(void){
    CHECK(bc_reach(1.75f,.2f,.95f,1,0));
    CHECK(!bc_reach(1.75f,.2f,.95f,1,1) && !bc_reach(1.75f,.2f,.95f,0,0));
    CHECK(!bc_reach(1.75f,.85f,.95f,1,0) && !bc_reach(2.5f,0,1,1,0));
    CHECK(!bc_reach(1.6f,.1f,.6f,1,0) && !bc_reach(NAN,0,1,1,0));
    BCEncounter q={10,100,1,0,0,0,0,20,7,0,1};
    int seen[4]={0},rear=0,front=0;
    float p;
    for(unsigned i=0;i<4096;i++){
        int k=bc_choose(q,i,&p);
        CHECK((k==BC_LOAD || k==BC_SWAP) && p>0 && p<1 && k==bc_choose(q,i,&p));
        seen[k]++;
        BCEncounter v=q;v.distance=1.2f;v.mag=5;v.canKnife=1;
        front+=bc_choose(v,i,&p)==BC_KNIFE;
        v.behind=1;rear+=bc_choose(v,i,&p)==BC_KNIFE;
    }
    CHECK(seen[BC_SWAP]>seen[BC_LOAD] && seen[BC_LOAD]>0 && rear>front && front>0);
    q.canSwap=0;CHECK(bc_choose(q,0,&p)==BC_LOAD && p==1);
    q.reserve=0;CHECK(bc_choose(q,0,&p)<0);
    q.canSwap=1;CHECK(bc_choose(q,0,&p)==BC_SWAP);
    q.other=0;CHECK(bc_choose(q,0,&p)<0);
    q.mag=2;CHECK(bc_choose(q,0,&p)==BC_STAY);
    q.distance=40;q.other=5;CHECK(bc_choose(q,0,&p)==BC_STAY);
    q.mag=0;q.reserve=5;CHECK(bc_choose(q,0,&p)==BC_LOAD);
    q.distance=NAN;CHECK(bc_choose(q,0,&p)<0);
    q.distance=3;q.other=-1;CHECK(bc_choose(q,0,&p)<0);
    printf("Close choices over 4096 draws: loaded backup %d reload %d, knife front %d rear %d\n",
        seen[BC_SWAP],seen[BC_LOAD],front,rear);
    return 0;
}
