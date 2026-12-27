#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include "bearing.h"
int main(void){
    assert(bp_strafe_input(1)==-1 && bp_strafe_input(-1)==1);
    for(int j=-360;j<=360;j+=5)for(int k=0;k<360;k+=7){
        float yaw=j*.017453293f,dx=sinf(k*.017453293f),dz=cosf(k*.017453293f);
        float forward=dx*sinf(yaw)+dz*cosf(yaw);
        float side=bp_strafe_input(dx*cosf(yaw)-dz*sinf(yaw));
        assert(fabsf(forward*sinf(yaw)-side*cosf(yaw)-dx)<.00001f);
        assert(fabsf(forward*cosf(yaw)+side*sinf(yaw)-dz)<.00001f);
    }
    BPTurn s={0};
    int a=1,b=2;
    float e=bp_arc(&s,&a,10,-6.02f,-.23f,1);
    assert(e>.48f && e<.51f);
    for(unsigned f=11; f<=100; f++)
        assert(fabsf(bp_arc(&s,&a,f,.2f,0,0)-.2f)<.001f);
    for(unsigned f=101; f<=106; f++)
        assert(fabsf(bp_arc(&s,&a,f,.2f,0,1)-.2f)<.001f);
    assert(bp_arc(&s,&a,107,.2f,0,1)<-6);
    assert(bp_arc(&s,&a,108,.2f,-.6f,1)<-5);
    assert(bp_arc(&s,&b,109,.2f,-.6f,1)>0);
    assert(bp_arc(&s,&b,110,-.02f,-6.27f,1)<0);
    assert(bp_arc(&s,&a,111,NAN,0,1)==0);
    for(int i=-314;i<=314;i++)for(int j=-628;j<=0;j++){
        float d=bp_arc(&s,&a,1,i*.01f,j*.01f,0);
        assert(fabsf(d)<=3.141593f);
        assert(fabsf(remainderf(d-(i-j)*.01f,6.2831853f))<.027f);
    }
    BPOrbit o={0};
    for(int j=0;j<50;j++)assert(!bp_orbit(&o,&a,j,0,0,j%2?-.01f:-6.28f));
    for(int j=50;j<80;j++)bp_orbit(&o,&a,j,0,0,-.2f*(j-50));
    assert(bp_orbit(&o,&a,80,0,0,-6));
    assert(!bp_orbit(&o,&a,81,2,0,-6));
    assert(!bp_orbit(&o,&b,82,0,0,-1));
    puts("Turn checks passed");
    return 0;
}
