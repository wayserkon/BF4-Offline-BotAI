#include <stdio.h>
#include "path_search.h"
#include "gap.h"
#include "lip.h"
#include "egress.h"
#include "pass_trace.h"
#include "approach.h"
#include "placement.h"
#define REQUIRE(x) do{if(!(x)){fprintf(stderr,"path failure %d\n",__LINE__);return 1;}}while(0)
static BPNWork scratch;
static void link_pair(BPNMap *m,int a,int b,int d){
    m->v[a].links|=(1u+b%6)<<(d*3);
    m->v[b].links|=(1u+a%6)<<(((d+4)%8)*3);
}
static int trial(const char *path){
    NavGrid *g=nav_load(path);BPNMap m={0};
    REQUIRE(bpn_init(&m,g));
    for(int i=0;i<m.n;i++){
        bpn_copy(&m,g,i);
        bpn_filter_face(&m,g,i);
    }
    if(!strcmp(g->level,"XP0_Metro_ConquestLarge0")){
        const float flags[][3]={{-197.79f,64.69f,-528.64f},{-196.30f,64.62f,-400.93f},{-184.62f,59.26f,-283.32f}};
        for(int dir=0;dir<4;dir++)for(int sign=-1;sign<=1;sign+=2){
            int i=dir%2?1:dir,j=dir%2?dir-1:1;
            const float *from=flags[i],*to=flags[j];
            BPNPath route={.start=nav_nearest_node(g,from[0],from[1],from[2]),
                           .end=nav_nearest_node(g,to[0],to[1],to[2])};
            BPAFront assault={.enabled=1,.wing=bpn_wing(from,to,sign)};
            int count=bpa_plan(&m,&route,&assault,&scratch);
            printf("Metro %c->%c wing %d used %d steps %d gate %.1f %.1f %.1f\n",'A'+i,'A'+j,sign,assault.wingUsed,count,
                   assault.point[0],assault.point[1],assault.point[2]);
            REQUIRE(count>5 && route.nodes[count-1]==route.end && !route.leg && !route.swam);
            REQUIRE(assault.wingUsed==sign && bpn_lateral(&assault.wing,assault.point)>9);
            /* Replan at the first fork with the original squad axis. */
            BPNPath renewed={.start=route.nodes[count/3],.end=route.end};
            int length=bpa_plan(&m,&renewed,&assault,&scratch);
            REQUIRE(length>4 && renewed.nodes[length-1]==route.end && assault.wingUsed==sign);
            if(i==1 && j==2 && sign==1 && bpn_metro_grid(g)){
                /* The outer stair descends from B. Check this direction
                   independently; the reverse links are not equivalent. */
                assault.roll=85;
                int outer=bpa_plan(&m,&route,&assault,&scratch),lower=0;
                REQUIRE(outer>4 && route.nodes[outer-1]==route.end && assault.wingUsed==sign);
                for(int k=0;k<outer;k++){
                    float p[3];bpn_pos(&m,route.nodes[k],p);
                    lower+=p[0]>-172 && p[1]<61 && p[2]>-381 && p[2]<-325;
                }
                REQUIRE(lower>=16);
            }
        }
    }
    int lower=0,up=0,escape=0;
    for(int i=0;i<m.n && lower<160;i++){
        if(!m.v[i].links || m.v[i].links&BPN_WATER)continue;
        int above=-1;
        for(int k=i/6*6;k<i;k++)if(m.v[k].links && m.v[k].y>m.v[i].y+2.6f &&
            m.v[k].y<m.v[i].y+8)above=k;
        if(above<0)continue;
        lower++;
        BPLQuery q={.root=i};
        bpn_pos(&m,above,q.goal);
        if(!bpl_find(&m,&q,&scratch))continue;
        escape++;
        REQUIRE(q.path[0]==i && q.n<=BPL_STEPS+1);
        for(int j=1;j<q.n;j++){
            int ok=0;
            for(int d=0;d<8;d++)if(nav_step_node(g,q.path[j-1],d)==q.path[j])ok=1;
            REQUIRE(ok && !(m.v[q.path[j]].links&BPN_WATER));
        }
        if(m.v[q.path[q.n-1]].y>m.v[i].y+2.6f)up++;
    }
    printf("Lower layer samples %d connected exits %d climbs %d\n",lower,escape,up);
    if(!strncmp(g->level,"MP_Prison_ConquestLarge0",32)){
        int count=0,linked=0,climbs=0;
        for(int i=0;i<m.n;i++){
            float p[3];bpn_pos(&m,i,p);
            if(!m.v[i].links || fabsf(p[1]-997.1f)>1 || p[0]<-842 ||
               p[0]>-680 || p[2]<-390 || p[2]>-270)continue;
            count++;
            BPLQuery s={.root=i,.goal={-760,1001,-330}};
            if(!bpl_find(&m,&s,&scratch))continue;
            linked++;
            for(int j=1;j<s.n;j++){
                int ok=0;
                for(int d=0;d<8;d++)if(nav_step_node(g,s.path[j-1],d)==s.path[j])ok=1;
                REQUIRE(ok && fabsf(m.v[s.path[j]].y-m.v[s.path[j-1]].y)<=1.55f);
            }
            climbs+=m.v[s.path[s.n-1]].y>p[1]+2.6f;
        }
        printf("Prison basement positions=%d routes=%d climbs=%d\n",count,linked,climbs);
        REQUIRE(count>0 && climbs>0);
    }
    unsigned seed=61;int n=0,levels=0;
    for(int t=0;t<60000 && n<240;t++){
        seed=seed*1664525u+1013904223u;
        int i=seed%m.n;
        BPNReach reach;
        if(bpn_reach(&m,i,&reach)<64)continue;
        int last=reach.id[reach.n-1];
        for(int j=reach.n-1;j>12 && n%2;j--)if(fabsf(m.v[reach.id[j]].y-m.v[i].y)>2.6f){
            last=reach.id[j];break;
        }
        BPNPath route={.start=i,.end=last};
        int len=bpn_route(&m,&route,&scratch);
        REQUIRE(len>1 && route.nodes[0]==i && route.nodes[len-1]==last);
        for(int k=1;k<len;k++){
            int ok=0;
            for(int d=0;d<8;d++)if(nav_step_node(g,route.nodes[k-1],d)==route.nodes[k])ok=1;
            REQUIRE(ok);
        }
        levels+=fabsf(m.v[last].y-m.v[i].y)>2.6f;n++;
    }
    printf("%s routes=%d levels=%d\n",g->level,n,levels);
    REQUIRE(n==240);
    nav_free(g);free(m.v);return 0;
}
static int test_crossings(void){
    REQUIRE(bpt_map_enabled("MP_Prison_ConquestLarge0"));
    REQUIRE(!bpt_map_enabled(NULL));
#ifndef BP_ROUTE_TRIAL
    REQUIRE(!bpt_map_enabled("XP0_Metro_ConquestLarge0"));
    REQUIRE(!bpt_map_enabled("MP_Prison_ConquestLarge01"));
    REQUIRE(!bpt_map_enabled("MP_Prison_RushLarge0"));
#endif
    BPTTrack track={0};
    BPTExit crossing={0};
    float entry[]={0,0,0},goal[]={20,0,0},mate[3];
    for(int i=0;i<=40;i++)
        bpt_sample(&track,&track,1,8,15*i,(float[]){(i-30)*1.5f,0,0});
    REQUIRE(track.n==BPT_HISTORY);
    bpt_consider(&crossing,&track,2,8,600,entry,goal);
    bpt_consider(&crossing,&track,1,9,600,entry,goal);
    bpt_consider(&crossing,&track,1,8,615,entry,goal);
    bpt_consider(&crossing,&track,1,8,600,(float[]){0,3,0},goal);
    bpt_consider(&crossing,&track,1,8,600,entry,(float[]){-20,0,0});
    REQUIRE(!crossing.n);
    bpt_consider(&crossing,&track,1,8,600,entry,goal);
    REQUIRE(crossing.n>1 && crossing.p[crossing.n-1][0]>=9);
    REQUIRE(bpt_follow(&track,&track,1,600,7.5f,mate) && mate[0]==7.5f);
    REQUIRE(!bpt_follow(&track,&track,1,615,7.5f,mate));
    REQUIRE(!bpt_follow(&track,&crossing,1,600,7.5f,mate));
    bpt_sample(&track,&track,1,8,615,(float[]){15,3,0});
    REQUIRE(track.n==1);
    bpt_sample(&track,&track,1,8,630,(float[]){16,3,0});
    REQUIRE(track.n==2);
    bpt_sample(&track,&crossing,1,8,645,(float[]){17,3,0});
    REQUIRE(track.n==1);
    bpt_sample(&track,NULL,1,8,660,NULL);
    REQUIRE(!track.n);
    for(int i=0;i<=8;i++)bpt_sample(&track,&track,1,8,15*i,
        (float[]){fminf(i,4),.3f*i,fmaxf(0,i-4)});
    REQUIRE(bpt_follow(&track,&track,1,120,5,mate));
    REQUIRE(mate[0]==3 && mate[2]==0 && fabsf(mate[1]-.9f)<.01f);
    for(int i=0;i<=8;i++)bpt_sample(&track,&track,1,8,15*i,
        (float[]){4-abs(i-4),0,0});
    REQUIRE(!bpt_follow(&track,&track,1,120,7,mate));
    return 0;
}
static int test_low_lips(void){
    BPLip s={0};
    const float w[]={0,61,22},p[]={0,62,0};
    float edge[]={-178.37f,58.26f,-240.84f},aim[]={-175.82f,59.26f,-242.14f};
    REQUIRE(bp_lip_riser(edge,-184,-283));
    REQUIRE(!bp_lip_riser(edge,-180,-214));
    REQUIRE(!bp_lip_riser((float[]){-178,59.26f,-240},-184,-283));
    REQUIRE(!bp_lip_riser((float[]){-174,58.26f,-240},-184,-283));
    for(int k=0;k<3;k++)
        REQUIRE(bp_lip_observe(&s,p,1,10+10*k,edge,aim,-184,-283,1)==(k==2));
    for(int k=0;k<3;k++){
        edge[0]+=.16f;edge[2]+=.38f;
        REQUIRE(!bp_lip_observe(&s,p,1,40+10*k,edge,aim,-184,-283,1));
    }
    REQUIRE(!bp_lip_observe(&s,p,1,70,edge,aim,-184,-283,1));
    REQUIRE(!bp_lip_observe(&s,p,1,80,edge,aim,-184,-283,1));
    REQUIRE(!bp_lip_sample(&s,p,1,90,edge,aim,-184,-283));
    for(int scenario=0;scenario<9;scenario++){
        memset(&s,0,sizeof s);
        int ready=0;
        for(int k=0;k<=6;k++){
            float v[]={k%2?.42f:-.42f,62,.01f*k},aim[]={0,61,22};
            if(scenario==1)v[2]=.38f*k; /* Walking on a clear path. */
            if(scenario==2)v[1]+=.11f*k; /* Climbing. */
            if(scenario==3 && k>3){aim[0]=24;aim[2]=0;} /* New leg. */
            if(scenario==4)v[0]=k*.76f; /* Crossing the street laterally. */
            ready=bp_lip_sample(&s,scenario==5 && k>3?(void*)p:(void*)w,
                scenario==6 && k>3?2:1,100+10*k+(scenario==7 && k>3?25:0),
                v,aim,scenario==8 && k>3?20:0,44);
        }
        REQUIRE(ready==(scenario==0));
    }
    REQUIRE(bp_lip_landing(p,(float[]){0,61.7f,1.34f},.92f,0,1));
    REQUIRE(!bp_lip_landing(p,(float[]){0,59,1.34f},.92f,0,1));
    REQUIRE(!bp_lip_landing(p,(float[]){0,62,-1.34f},.92f,0,1));
    REQUIRE(!bp_lip_landing(p,(float[]){0,62,1.34f},1.8f,0,1));
    REQUIRE(!bp_lip_landing(p,(float[]){0,NAN,1.34f},.92f,0,1));
    return 0;
}
int main(int argc,char **argv){
    {
        float home[]={0,0,-60},front[]={0,0,0},deep[]={0,0,125};
        float entry[]={8,0,-48},past[]={11,0,15},exit[]={6,0,111};
        BPNWing a=bpn_wing(home,front,1),b=bpn_wing(front,deep,1);
        REQUIRE(!bpn_next_leg(&a,&b,entry));
        REQUIRE(bpn_next_leg(&a,&b,front) && bpn_next_leg(&a,&b,past));
        REQUIRE(!bpn_next_leg(&a,&b,exit));
        BPNWing empty={0};REQUIRE(bpn_next_leg(&empty,&b,past));
        b.sign=-1;REQUIRE(!bpn_next_leg(&a,&b,front));
        b=bpn_wing(front,home,1);REQUIRE(!bpn_next_leg(&a,&b,front));
    }
    REQUIRE(!test_low_lips());
    REQUIRE(!test_crossings());
    BPNCell road[17*5*6]={0};
    BPNMap lanes={17,5,17*5*6,0,0,2,1,road};
    for(int i=0;i<16;i++){
        link_pair(&lanes,i*6,(i+1)*6,0);
        link_pair(&lanes,(68+i)*6,(69+i)*6,0);
    }
    for(int i=0;i<4;i++){
        link_pair(&lanes,i*102,(i+1)*102,2);
        link_pair(&lanes,i*102+96,(i+1)*102+96,2);
    }
    BPNPath ar={.start=0,.end=96};
    BPAFront front={.enabled=1,.anchor=1,.smokes=1,.smoke={{16,0,0},{16,0,8}},.roll=86};
    REQUIRE(bpa_plan(&lanes,&ar,&front,&scratch)==17 && front.choice==BPA_KEEP);
    front.anchor=0;
    REQUIRE(bpa_plan(&lanes,&ar,&front,&scratch)==25 && front.choice==BPA_DIVERT &&
            front.unused && ar.nodes[1]==102);
    ar.jams=0;front.smokes=2;
    REQUIRE(bpa_plan(&lanes,&ar,&front,&scratch)==17 && front.choice==BPA_PUSH);
    front.smokes=1;front.roll=4;
    REQUIRE(bpa_plan(&lanes,&ar,&front,&scratch)==17 && front.choice==BPA_PUSH);
    front.smoke[0][1]=4;
    REQUIRE(bpa_plan(&lanes,&ar,&front,&scratch)==17 && front.choice==BPA_NORMAL);
    front.fires=2;front.fire[0][0]=front.fire[1][0]=16;
    REQUIRE(bpa_plan(&lanes,&ar,&front,&scratch)==17 && front.choice==BPA_PUSH);
    /* Breakout orders apply at the fork. One squad stays, another
       may use the second smoke-covered route. Neither gains new links. */
    BPAFront breakout={.enabled=1,.siege=1,.role=BP_FRONT,.roll=2,.smokes=2,
                       .smoke={{16,0,0},{16,0,8}},.allies=2,.ally={{16,0,0},{18,0,0}}};
    ar=(BPNPath){.start=0,.end=96};
    REQUIRE(bpa_plan(&lanes,&ar,&breakout,&scratch)==17 && breakout.choice==BPA_KEEP);
    breakout.role=BP_SPLIT;
    REQUIRE(bpa_plan(&lanes,&ar,&breakout,&scratch)==25 && breakout.choice==BPA_DIVERT &&
            ar.nodes[1]==102 && breakout.point[2]==8 && breakout.unused);
    /* Keep a recently chosen flank when a replan sees different traffic. */
    breakout.keepUntil=300;breakout.allies=0;
    ar=(BPNPath){.start=0,.end=96};
    REQUIRE(bpa_plan(&lanes,&ar,&breakout,&scratch)==25 && breakout.choice==BPA_DIVERT);
    ar=(BPNPath){.start=68*6,.end=96};
    REQUIRE(bpa_plan(&lanes,&ar,&breakout,&scratch)==21 && ar.nodes[1]==69*6);
    /* A moving blocker invalidates even a remembered detour. */
    ar=(BPNPath){.start=0,.end=96,.count=1,.blocks={{16,0,8,1}}};
    REQUIRE(bpa_plan(&lanes,&ar,&breakout,&scratch)==17 && breakout.choice==BPA_PUSH &&
            breakout.point[2]==0);
    ar=(BPNPath){.start=0,.end=96};
    breakout=(BPAFront){.enabled=1,.siege=.85f,.role=BP_RAID,.roll=99};
    REQUIRE(bpa_plan(&lanes,&ar,&breakout,&scratch)==25 && breakout.choice==BPA_DIVERT);
    ar=(BPNPath){.start=0,.end=96};
    breakout.fires=3;
    for(int k=0;k<3;k++)memcpy(breakout.fire[k],(float[]){18,0,15},12);
    REQUIRE(bpa_plan(&lanes,&ar,&breakout,&scratch)==17 && breakout.choice==BPA_PUSH);
    /* An actual crossing beneath a gate is not the same lane. */
    float separation;
    REQUIRE(bpa_closest(&lanes,&ar,17,(float[]){16,3,0},&separation)==8 && separation>=5);
    BPNPath reverse={.start=36,.end=96,.nodes={36,30,24,18}};
    REQUIRE(bpa_turnback(&lanes,&reverse,4) && !bpa_turnback(&lanes,&ar,17));
    /* Three entrances. When the initially selected flank fills up,
       another squad can take the remaining free one. */
    BPNCell branches[17*9*6]={0};
    BPNMap hub={17,9,17*9*6,0,0,2,1,branches};
    for(int j=0;j<=8;j+=4)for(int i=0;i<16;i++)
        link_pair(&hub,102*j+i*6,102*j+i*6+6,0);
    for(int j=0;j<8;j++)for(int i=0;i<=16;i+=16)
        link_pair(&hub,102*j+i*6,102*(j+1)+i*6,2);
    BPAFront third={.enabled=1,.siege=1,.role=BP_SPLIT,.allies=3,
                    .ally={{18,0,8},{18,0,8},{18,0,8}}};
    ar=(BPNPath){.start=408,.end=504};
    REQUIRE(bpa_plan(&hub,&ar,&third,&scratch)==25 && third.choice==BPA_DIVERT);
    float firstSide=third.point[2];
    memcpy(third.ally[third.allies++],third.point,12);
    memcpy(third.ally[third.allies++],third.point,12);
    REQUIRE(bpa_plan(&hub,&ar,&third,&scratch)==25 && third.choice==BPA_DIVERT &&
            third.unused && fabsf(firstSide-third.point[2])==16 && !ar.jams);
    for(int sign=-1;sign<=1;sign+=2){
        BPAFront split={.enabled=1,.siege=1,.role=BP_SPLIT,
            .wing=bpn_wing((float[]){0,0,8},(float[]){32,0,8},sign)};
        REQUIRE(bpa_plan(&hub,&ar,&split,&scratch)==25 && split.wingUsed==sign);
        REQUIRE(split.point[2]==8-8*sign);
        split.role=BP_FRONT;
        REQUIRE(bpa_plan(&hub,&ar,&split,&scratch)==17 && !split.wingUsed);
    }
    /* A brief sideways jog followed by the original central lane is not
       a flank, even when three consecutive nodes were outside the gate. */
    BPNPath early={.nodes={408,306,204,102,0,6,12,114,216,318,420,426,432,438,444,450,
                            456,462,468,474,480,486,492,498,504}};
    BPNWing axis=bpn_wing((float[]){0,0,8},(float[]){32,0,8},1);
    REQUIRE(!bpa_wing_gate(&hub,&early,25,&axis,0,32));
    BPAFront regular={.enabled=1,.wing=axis};
    ar=(BPNPath){.start=408,.end=504,.count=1,.blocks={{16,0,0,1}}};
    REQUIRE(bpa_plan(&hub,&ar,&regular,&scratch)==17 && !regular.wingUsed);
    BPLTrail circle={0},run={0},stairs={0},guard={0};
    BPNWatch watch={0},climb={0};
    float low[]={0,0,0},high[]={2,1.7f,0};
    for(int f=15;f<=105;f+=15){
        REQUIRE(bpn_watch(&watch,&watch,f,low,high)==(f==105));
        float progress[]={0,f*.01f,0};
        REQUIRE(!bpn_watch(&climb,&climb,f,progress,high));
    }
    BPNTransition missed=bpn_recent(&watch,&watch,120);
    REQUIRE(missed.sign==1 && !bpn_recent(&watch,&climb,120).sign);
    REQUIRE(!bpn_recent(&watch,&watch,1005).sign);
    REQUIRE(bpn_transition_cost(&missed,0,high)>0);
    REQUIRE(!bpn_transition_cost(&missed,1.7f,low));
    REQUIRE(!bpn_transition_cost(&missed,0,low));
    REQUIRE(!bpn_transition_cost(&missed,4,(float[]){2,5,0}));
    /* Prefer the second approach, but take the original if it is alone. */
    /* The detour adds eight narrow edges at three cost units each.
       Two metres of climb + 21 for the missed approach outweigh it. */
    road[6].y=2.f;
    BPNPath climbRoute={.start=0,.end=96};
    REQUIRE(bpn_route(&lanes,&climbRoute,&scratch)==17);
    climbRoute.failed=missed;
    REQUIRE(bpn_route(&lanes,&climbRoute,&scratch)==25 && climbRoute.nodes[1]==102);
    road[102].links=0;
    REQUIRE(bpn_route(&lanes,&climbRoute,&scratch)==17);
    REQUIRE(!bpn_watch(&watch,&climb,121,high,low));
    REQUIRE(!bpn_recent(&watch,&climb,121).sign);
    BPLTrail landing={0},warp={0};
    for(int k=0;k<BPL_SAMPLES;k++){
        float a=k*6.2831853f/(BPL_SAMPLES-1),p[]={3*cosf(a),0,3*sinf(a)};
        REQUIRE(bpl_loop(&circle,p,0)==(k==BPL_SAMPLES-1));
        REQUIRE(!bpl_loop(&run,(float[]){k,0,0},1));
        REQUIRE(!bpl_loop(&guard,(float[]){.05f*(k%2),0,0},1));
        p[1]=k*.25f;
        REQUIRE(!bpl_loop(&stairs,p,1));
        /* Returning to entry height after climbing a landing is progress. */
        p[1]=2.2f*sinf(.5f*a);
        REQUIRE(!bpl_loop(&landing,p,1));
        p[1]=k==BPL_SAMPLES/2?3.f:0;
        REQUIRE(!bpl_loop(&warp,p,1));
    }
    REQUIRE(warp.n==0);
    float ledge[]={.4f,1.f,.6f},base[]={0,0,0};
    REQUIRE(bpl_pinned(&guard,base,ledge,0,-170));
    REQUIRE(!bpl_pinned(&guard,base,ledge,0,-4));
    REQUIRE(!bpl_pinned(&guard,base,NULL,0,-170));
    REQUIRE(!bpl_pinned(&guard,base,base,0,-170));
    REQUIRE(!bpl_pinned(&guard,base,(float[]){2,1,0},0,-170));
    REQUIRE(bpl_pinned(&guard,base,(float[]){.11f,1.88f,-.84f},0,-150));
    REQUIRE(!bpl_pinned(&guard,base,(float[]){.11f,4,-.84f},0,-150));
    float floorChange[]={-1.84f,-.1f,.16f,-1.84f,1.94f,-3.84f};
    REQUIRE(bpl_stair_pin(&guard,base,floorChange,0,-100));
    REQUIRE(!bpl_stair_pin(&guard,base,floorChange,0,-5));
    REQUIRE(!bpl_stair_pin(&run,base,floorChange,0,-100));
    floorChange[4]=0;
    REQUIRE(!bpl_stair_pin(&guard,base,floorChange,0,-100));
    REQUIRE(!bpl_pinned(&run,base,ledge,0,-170));
    REQUIRE(!bpl_pinned(&landing,base,ledge,0,-170));
    REQUIRE(!bpl_pinned(&warp,base,ledge,0,-170));
    REQUIRE(bps_due(260,0,0,1) && !bps_due(260,0,0,0) && bps_due(1100,0,0,0));
    REQUIRE(bps_interval(1,1,0,15)<bps_interval(1,0,0,15));
    REQUIRE(bps_score(21,0,1,0,0,0,0,.4f)<0 && bps_score(21,0,1,1,1,0,1,.4f)<0);
    REQUIRE(bps_score(21,-4,-1,1,2,0,0,.4f)>bps_score(21,0,1,1,1,0,0,.4f));
    REQUIRE(bps_score(21,4,.2f,1,1,0,0,.4f)>bps_score(21,0,.2f,1,1,0,0,.4f));
    BPNCell fork[23*6]={0};
    BPNMap tunnel={23,1,23*6,0,0,2,1,fork};
    for(int i=0;i<22;i++)link_pair(&tunnel,i*6,(i+1)*6,0);
    for(int i=0;i<6;i++)fork[i*6].y=6-i;
    BPLQuery q={.root=66,.goal={22,6,0}};
    BPLQuery crest={.n=3,.path={48,18,60}};
    REQUIRE(bpl_layered(&tunnel,&crest,0));
    crest.path[1]=54;
    REQUIRE(!bpl_layered(&tunnel,&crest,0));
    REQUIRE(bpl_find(&tunnel,&q,&scratch)>1 && q.path[1]==60 && fork[q.path[q.n-1]].y>2);
    q.goal[1]=0;q.peers=3;
    for(int i=0;i<3;i++)q.crowd[i][0]=18-2*i;
    REQUIRE(bpl_find(&tunnel,&q,&scratch)>1 && q.path[1]==72);
    q.successes=5;
    REQUIRE(!bpl_find(&tunnel,&q,&scratch));
    q.successes=1;memcpy(q.proven[0],q.goal,12);
    REQUIRE(bpl_find(&tunnel,&q,&scratch)>1 && q.path[1]==72);
    fork[72].links|=BPN_WATER;fork[60].links=0;
    REQUIRE(!bpl_find(&tunnel,&q,&scratch));
    BPNCell v[54]={0};
    BPNMap m={3,3,54,0,0,2,1,v};
    link_pair(&m,0,6,0);link_pair(&m,6,25,2);link_pair(&m,25,19,4);
    link_pair(&m,19,1,6);v[1].y=4;v[19].y=3;v[25].y=2;v[6].y=1;
    REQUIRE(bpn_next(&m,0,0)==6 && bpn_next(&m,6,2)==25);
    BPNPath path={.start=0,.end=1};
    path.jams=1;path.jam[0][3]=1;
    REQUIRE(bpn_jam_cost(&path,(float[]){0,0,0})>0);
    REQUIRE(!bpn_jam_cost(&path,(float[]){0,3.8f,0}));
    REQUIRE(bpn_route(&m,&path,&scratch)==5);
    path.jams=0;
    REQUIRE(bpn_route(&m,&path,&scratch)==5);
    REQUIRE((path.first&3)==3 && !(path.first&16));
    REQUIRE(!bpn_direct(&m,0,1) && bpn_direct(&m,0,6));
    v[6].links|=BPN_WATER;
    REQUIRE(bpn_next(&m,0,0)<0 && bpn_step(&m,0,0)==6);
    REQUIRE(bpn_route(&m,&path,&scratch)==5 && path.swam && !path.leg);
    v[6].links&=~BPN_WATER;
    path.count=1;path.blocks[0][0]=2;path.blocks[0][3]=.5f;
    REQUIRE(!bpn_route(&m,&path,&scratch));
    path.count=0;path.end=7;REQUIRE(!bpn_route(&m,&path,&scratch));
    path.end=-1;REQUIRE(!bpn_route(&m,&path,&scratch));
    BPNCell cells[6*32*3]={0};
    BPNMap longMap={32,3,6*32*3,0,0,2,2,cells};
    for(int k=0;k<16;k++){
        int u=(32+k)*6;
        link_pair(&longMap,u,u+6,0);
        link_pair(&longMap,u,u+192,2);
        link_pair(&longMap,u,u-192,6);
    }
    path=(BPNPath){.start=192,.end=372};
    REQUIRE(!bpn_route(&longMap,&path,&scratch));
    path.allowLeg=1;
    int n=bpn_route(&longMap,&path,&scratch);
    REQUIRE(n>10 && path.leg && path.end==372 && path.nodes[n-1]==282);
    path.end=192+17*6;
    REQUIRE(!bpn_route(&longMap,&path,&scratch));
    REQUIRE(bp_gap_chance(6,.5f,1.7f,3,0,0)>.87f);
    REQUIRE(!bp_gap_chance(6,.5f,1.7f,.5f,0,0));
    REQUIRE(!bp_gap_chance(6,.5f,1.7f,3,-3,0));
    REQUIRE(!bp_gap_chance(NAN,.5f,1.7f,3,0,0));
    for(int k=1;k<argc;k++)if(trial(argv[k]))return 1;
    return 0;
}
