/* Synthetic observations. No launcher, shared memory or game required. */
#include <stdio.h>
#include "advice_policy.h"
#define CHECK(c) do{if(!(c)){fprintf(stderr,"Advice failed line %d: %s\n",__LINE__,#c);return 1;}}while(0)

int main(void){
    const float scores[]={0,0.69314718f,1.09861229f,1.38629436f}; /* weights 1,2,3,4 */
    int body,reporter,target,other;
    BPAdviceInput q={.body=&body,.contact=&reporter,.target=&target,.team=1,.squad=2,
        .kind=BP_AD_REPORT,.flag=4,.frame=105,.allowed=15,.x={.4f,.8f,0,1,.3f,0,.55f,.1f}};
    BPAdvice s={0};
    BPAdviceDecision d=bp_advice_decide(&s,&q,NULL,2,0);
    CHECK(!s.active && d.reason==BP_AD_STALE && d.action==2);
    q.frame+=15;
    d=bp_advice_decide(&s,&q,scores,2,0);
    CHECK(d.reason==BP_AD_DRAW && d.action==0 && s.active);
    CHECK(d.prior>0 && d.p[2]>.3f && fabsf(d.p[3]-.4f*(1-d.prior))<1e-5f);
    BPAdvice warm=s;
    for(int j=0;j<3;j++){
        BPAdviceInput same=q;same.frame+=15*j;
        d=bp_advice_decide(&s,&same,scores,2,UINT32_MAX);
        CHECK(d.action==0 && d.reason==BP_AD_HOLD && d.roll<0);
    }
    BPAdviceInput later=q;later.frame+=45;
    d=bp_advice_decide(&s,&later,scores,2,UINT32_MAX);
    CHECK(d.action==3 && d.reason==BP_AD_DRAW);

    for(int reason=0;reason<12;reason++){
        s=warm;
        BPAdviceInput next=q;next.frame+=15;
        switch(reason){
            case 0:next.body=&other;break;      /* death/slot reuse */
            case 1:next.contact=&other;break;   /* another reporter */
            case 2:next.target=&other;break;    /* same reporter, new enemy */
            case 3:next.kind=BP_AD_MARK;break;
            case 4:next.team=2;break;
            case 5:next.squad++;break;
            case 6:next.flag++;break;
            case 7:next.x[1]=.4f;break;
            case 8:next.x[5]=NAN;break;
            case 9:next.frame+=15;break;       /* skipped observation */
            case 10:next.allowed=14;break;     /* previous action no longer legal */
            case 11:next.side=1;break;
        }
        d=bp_advice_decide(&s,&next,scores,2,0);
        CHECK(!s.active && d.action==2 && d.reason==BP_AD_CHANGED);
    }
    q.frame+=15;
    for(int reason=0;reason<4;reason++){
        s=warm;
        float uncertain[]={0,.01f,0,0};
        if(reason==1)uncertain[2]=NAN;
        if(reason==2)uncertain[1]=101;
        d=bp_advice_decide(&s,&q,reason==3?NULL:uncertain,2,0);
        CHECK(!s.active && d.action==2);
        CHECK(d.reason==(reason==0?BP_AD_WEAK:reason==3?BP_AD_STALE:BP_AD_INVALID));
    }
    /* A pair of equally good choices need not revert to a weak default. */
    s=warm;float pair[]={4,4,-4,-4};
    d=bp_advice_decide(&s,&q,pair,2,0);
    CHECK(s.active && d.reason==BP_AD_HOLD);

    CHECK(bp_advice_steps(1,1,0,80,8)==15);
    CHECK(bp_advice_steps(0,1,0,80,8)==5);
    CHECK(bp_advice_steps(1,1,1,80,8)==11);
    CHECK(bp_advice_steps(1,1,0,37,8)==11);
    CHECK(bp_advice_steps(0,1,0,80,5)==1);
    q.kind=BP_AD_DUEL;q.x[7]=-1.5f;
    int bins[4]={0};
    for(int i=0;i<10000;i++){
        BPAdvice plan={.sent=q};
        uint32_t u=(uint32_t)(((uint64_t)(2*i+1)<<31)/10000);
        d=bp_advice_decide(&plan,&q,scores,-1,u);
        CHECK(d.reason==BP_AD_DRAW && d.action>=0 && d.action<4);
        bins[d.action]++;
    }
    for(int i=0;i<4;i++)CHECK(bins[i]==1000*(i+1));
    q.allowed=5;
    s=(BPAdvice){.sent=q};
    d=bp_advice_decide(&s,&q,scores,-1,UINT32_MAX);
    CHECK(d.action==2 && !d.p[1] && !d.p[3] && fabsf(d.p[0]-.25f)<1e-5f);
    q.frame+=15;
    CHECK(bp_advice_decide(&s,&q,scores,-1,0).reason==BP_AD_HOLD);
    q.frame+=15;
    d=bp_advice_decide(&s,&q,scores,-1,0);
    CHECK(d.reason==BP_AD_DRAW && d.action==0);
    q.allowed=1;s=(BPAdvice){.sent=q};
    d=bp_advice_decide(&s,&q,scores,-1,0);
    CHECK(!s.active && d.reason==BP_AD_RESTRICTED && d.action==-1);
    puts("Advisor: masked probabilities, context, expiry and fallback OK");
    return 0;
}
