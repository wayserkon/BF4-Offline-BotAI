#include "route_field.h"
#include "formation.h"
#include "gaze.h"
#include "cadence.h"
#include "exposure.h"
#include "hit_zone.h"
#include "pursuit.h"
#define CHECK(test) do { if(!(test)){fprintf(stderr,"failed line %d\n",__LINE__);return 1;} }while(0)

int main(int argc,char **argv){
    float cue[BPU_DIM]={1,0,0,0,1,.4f,.7f,.6f,.1f,.5f,.1f,.3f,1,0,0};
    float healthy=bpu_probability(cue);
    cue[13]=bpu_weak(BPU_SIGHT,17,15);
    CHECK(healthy>.09f && bpu_probability(cue)>healthy && bpu_probability(cue)<.91f);
    CHECK(bpu_weak(BPU_RADAR,17,15)==0 && bpu_weak(BPU_GUN,10,7)==0);
    CHECK(!bpu_weak(BPU_STEP,20,7) && !bpu_weak(BPU_SIGHT,20,151));
    CHECK(bpu_project(20,3,1,0)>bpu_project(20,3,0,0));
    CHECK(bpu_project(20,6,0,1)<bpu_project(20,6,0,0));
    CHECK(bpu_project(20,50,0,0)==100);
    float safe=bpu_abort(bpu_value(.7f,.9f,0,0,.2f,0,0,0,.5f,.8f));
    float risk=bpu_abort(bpu_value(.2f,.4f,.9f,.8f,.7f,.6f,1,0,.2f,.2f));
    CHECK(safe>0 && risk>safe && risk<1);
    CHECK(bpu_reward(0,1,1,0,10)>bpu_reward(1,1,1,1,0));
    float here[]={0,0,0},via[]={0,0,80};
    float behind[]={0,0,-29},beside[]={30,0,0},closeGun[]={0,0,-15},steps[]={-7,0,0};
    float along[]={1,0,21},upstairs[]={1,6,2},roof[]={2,10,4};
    float wounded=bpu_probability(cue),off=bpu_detour(1,BPU_SIGHT,here,behind,via);
    CHECK(off==1 && bpu_detour(0,BPU_SIGHT,here,behind,via)==0);
    CHECK(!bpu_detour(1,BPU_GUN,here,closeGun,via));
    CHECK(!bpu_detour(1,BPU_STEP,here,steps,via));
    CHECK(!bpu_detour(1,BPU_RADAR,here,along,via));
    CHECK(!bpu_detour(1,BPU_STEP,here,upstairs,roof));
    CHECK(bpu_detour(1,BPU_STEP,here,upstairs,via)>.5f);
    CHECK(bpu_detour(.5f,BPU_RADAR,here,beside,via)==.5f);
    CHECK(bpu_start_chance(wounded,0)==wounded && bpu_cancel_chance(safe,0)==safe);
    CHECK(bpu_start_chance(wounded,off)<healthy && bpu_start_chance(wounded,off)>.09f);
    CHECK(bpu_cancel_chance(safe,off)>.8f && bpu_cancel_chance(risk,off)<.99f);
    CHECK(bpr_aligned(here,via,15,110));
    CHECK(!bpr_aligned(here,via,0,30));
    CHECK(!bpr_aligned(here,via,0,-90));
    /* With a 63-unit hazard adjustment, three soldiers from another
       squad can justify a second approach, unlike one's own fireteam. */
    int normal=bpr_lane_price(800,1,40,0,0,0);
    int split=bpr_lane_price(800,1,40,0,0,1);
    CHECK(bpr_lane_price(863,0,40,3,0,0)<normal);
    CHECK(bpr_lane_price(863,0,40,3,0,1)>split);
    CHECK(bpr_lane_price(863,0,40,0,3,1)<split);
    BPRGrid g={0};
    BPRHeader h={"BFR1","fixture",0,0,.5f,{1,4,1},3,3,1,3};
    CHECK(argc==2);
    FILE *f=fopen(argv[1],"w+b");CHECK(f);
    fwrite(&h,sizeof h,1,f);
    unsigned id[]={0,1,6};
    BPRNode row[]={{4,{(1u<<16)|10}},{0,{(1u<<16)|10}},{4,{4}}};
    for(int i=0;i<3;i++){
        fwrite(id+i,4,1,f);fwrite(row+i,sizeof *row,1,f);
    }
    rewind(f);CHECK(!bpr_load(&g,f,"another map"));
    rewind(f);CHECK(bpr_load(&g,f,"fixture"));fclose(f);
    float pos[]={0,0,0},aim[3];
    CHECK(bpr_near(&g,pos)==1 && bpr_next(&g,1,0)<0);
    pos[1]=4;
    CHECK(bpr_near(&g,pos)==0 && bpr_aim(&g,0,0,aim));
    CHECK(aim[0]==.5f && aim[1]==4);
    g.nodes[0].way[1]=(1u<<16)|18;
    g.nodes[6].way[1]=6;
    CHECK(bpr_shared_exit(&g,0,0,1));
    g.nodes[0].way[1]=(13u<<16)|18;
    g.nodes[18]=(BPRNode){4,{0,6}};
    CHECK(!bpr_shared_exit(&g,0,0,1));
    g.h.cell=1;
    CHECK(!bpr_beyond(&g,0,0,pos,aim));
    g.nodes[6].way[0]=(1u<<16)|5;
    g.nodes[12]=(BPRNode){4,{1}};
    CHECK(bpr_beyond(&g,0,0,pos,aim) && aim[0]==2 && aim[1]==4);
    g.nodes[12].y=4.95f;
    CHECK(!bpr_beyond(&g,0,0,pos,aim));
    g.nodes[6].way[0]=11;
    CHECK(!bpr_aim(&g,0,0,aim));
    g.nodes[0].way[0]=(25u<<16)|10;
    CHECK(bpr_next(&g,0,0)<0);
    free(g.nodes);

    BPFormation m;bpf_reset(&m);
    BPChoice c={.x={1,.6f,.2f}};
    CHECK(bpf_pick(&m,&c,2,.99f) && !bpf_update(&m,&c,1));
    CHECK(!bpf_pick(&m,&c,1,0) && !c.valid);
    CHECK(bpf_pick(&m,&c,3,.1f));
    CHECK(bpf_update(&m,&c,1) && !bpf_update(&m,&c,1));
    CHECK(bpf_chance(&m,c.x)>.5f && !bpf_pick(&m,&c,3,.99f));
    CHECK(bpf_update(&m,&c,0));
    for(int k=0;k<100;k++){
        bpf_pick(&m,&c,3,.99f);CHECK(bpf_update(&m,&c,1));
        bpf_pick(&m,&c,3,.01f);CHECK(bpf_update(&m,&c,0));
    }
    CHECK(bpf_chance(&m,c.x)<.5f && bpf_chance(&m,c.x)>=.12f);
    BPGaze s={0};int body;
    bpg_observe(&s,&body,50,-6.28f,0);
    bpg_observe(&s,&body,51,-.002f,.1f);
    CHECK(fabsf(s.vx)<.2f && s.vy>1 && s.speed>1);
    CHECK(bpg_error(s.speed)>bpg_error(1) && bpg_error(10)>bpg_error(s.speed));
    for(int i=1;i<80;i++){
        float x=i*.25f;
        CHECK(bpg_error(x+.25f)+bpg_error(x-.25f)>2*bpg_error(x));
    }
    CHECK(bpg_flick_scale(.019f)<1 && bpg_flick_scale(.02f)==1);
    BPGaze flick={.speed=9};BPAim fa={0,0,10,1};
    BPView fv={.distance=18};
    bpg_project(&flick,&fa,&fv,0,0);
    int roll=flick.flick;
    for(int i=1;i<30;i++){
        fa.frame++;fa.enemy++;
        bpg_project(&flick,&fa,&fv,0,0);CHECK(roll && flick.flick==roll);
    }
    flick.body=&body;flick.frame=50;
    bpg_observe(&flick,&body,51,0,0);
    CHECK(!flick.flick);
    int lucky=0;
    for(unsigned i=1;i<=10000;i++){
        BPGaze fast={.speed=10};
        BPAim test={0,0,i,132};
        bpg_project(&fast,&test,&fv,0,0);
        lucky+=fast.flick==2;
        CHECK(fast.flick==2 || hypotf(test.yaw,test.pitch)>.049f);
    }
    CHECK(lucky>140 && lucky<260);
    printf("Low-error sweeps %d / 10000, one roll per continuous turn\n",lucky);
    BPView v={.target=57,.distance=30};
    BPAim a={0,0,51,57};
    bpg_project(&s,&a,&v,0,0);
    CHECK(fabsf(a.yaw)+fabsf(a.pitch)>0);
    for(int i=52;i<85;i++)bpg_observe(&s,&body,i,-.002f,.1f);
    CHECK(s.speed<.01f);
    CHECK(bpg_motor(bpg_w,0,0,0,0,0,20,5)==0);
    for(int axis=0;axis<2;axis++){
        float rate=axis?12:5;
        float fast=bpg_motor(bpg_w,.6f,0,0,0,0,32,rate);
        float slow=bpg_motor(bpg_w,.016f,0,0,0,0,32,rate);
        CHECK(fast>slow && slow>0 && fast<=1);
        CHECK(fast==-bpg_motor(bpg_w,-.6f,0,0,0,0,32,rate));
    }
    bpg_observe(&s,&g,85,1,0);
    CHECK(!s.speed && !s.target);
    v=(BPView){.personality=1,.target=123,.kit=BP_RIFLE,.gun=bp_lookup("U_M416"),
               .distance=24,.now=200,.visible=1,.facing=1,.aligned=1};
    CHECK(v.gun && bp_style(&v)==BP_VOLUME);
    CHECK(bp_trigger_ready(BP_VOLUME,.05f,0,24,3,0));
    CHECK(!bp_trigger_ready(BP_PRECISE,.05f,0,24,3,0));
    CHECK(!bp_trigger_ready(BP_VOLUME,.05f,0,80,3,0));
    CHECK(!bp_trigger_ready(BP_VOLUME,.21f,0,5,3,0));
    BPState st={0};BPHandling hand={0};
    CHECK(bp_tick(&st,&v)==BP_WAIT);
    v.now+=st.delay/2;
    CHECK(bp_tick(&st,&v)==BP_WAIT);
    v.now=st.first+st.delay;
    CHECK(bp_tick(&st,&v)==BP_FIRE);
    float x[20],score[3];
    BPCInput ci={.area=.5f,.speed=3.2f,.period=80,.mag=9};
    bpc_features(&v,&ci,x);
    CHECK(x[4]==.5f && x[5]==.5f && !x[6] && !x[7] && !x[8] && !x[12] && !x[13]);
    for(int k=1;k<=3;k++){
        ci.effects=(BPWeaponEffects){k,.8f,1.2f,.9f};
        bpc_features(&v,&ci,x);bpc_scores(x,score);
        CHECK(x[5+k]==1 && x[6]+x[7]+x[8]==1 && x[12] && x[13]);
        CHECK(isfinite(score[0]+score[1]+score[2]));
        CHECK(x[9]<0 && x[10]>0 && x[11]<0);
    }
    for(int k=0;k<3;k++){
        bpc_apply(&st,v.gun,k,80);
        CHECK(st.on==(k==0?48:k==1?208:604) && st.rest>=85);
    }
    CHECK(bpc_clock(v.gun,5)==bpc_clock(v.gun,0));
    float motion[]={4,4,4,4},backward[]={-4,-4,-4,-4},still[4]={0};
    CHECK(bpt_lead(motion,.033f,.1f,0)>0 && bpt_lead(still,.033f,.1f,0)==0);
    CHECK(fabsf(bpt_lead(motion,.033f,.1f,0)+bpt_lead(backward,.033f,.1f,0))<1.e-5f);
    a=(BPAim){0};
    bp_walk_burst(BP_VOLUME,&a,&st,&v,&hand);
    CHECK(fabsf(a.yaw)>.005f);
    a=(BPAim){0};v.now+=280;
    bp_walk_burst(BP_VOLUME,&a,&st,&v,&hand);
    CHECK(a.yaw==0 && a.pitch==0);
    bp_tiers[0]=2;
    CHECK(bp_style(&v)==BP_VOLUME);
    float u[10];
    BPEView scene={.hp=40,.pressure=1,.length=6,.progress=1,.wait=1,.range=25};
    bpe_values(scene,u);
    CHECK(u[3]>u[0] && bpe_motion(u,4,.5f)==BPE_RUN);
    float open=u[2];scene.mid=scene.end=1;bpe_values(scene,u);
    CHECK(u[2]>open && bpe_motion(u,12,.45f)>=BPE_RUN);
    CHECK(bpe_fire(u,.01f)==BP_VOLUME && bpe_fire(u,.99f)==BP_PRECISE);
    float zctx[12]={.1f,0,0,0,0,1,0,0,0,1,0,.5f},zone[6];
    bpz_scores(zctx,zone);
    CHECK(zone[1]>zone[0] && bpz_pick(zone,1,1,.1f));
    CHECK(!bpz_pick(zone,1,0,0) && bpz_pick(zone,0,1,.999f) && !bpz_pick(zone,0,0,0));
    zctx[0]=zctx[1]=zctx[2]=zctx[3]=zctx[4]=zctx[6]=1;
    bpz_scores(zctx,zone);
    CHECK(zone[1]<zone[0]);
    float origin[3]={0},leftleg[]={-1,0,2},rightleg[]={1,0,2};
    CHECK(bpz_progress(origin,leftleg,0,10) && bpz_progress(origin,rightleg,0,10));
    CHECK(!bpz_progress(origin,leftleg,0,-8) && !bpz_progress(origin,leftleg,0,2));
    CHECK(!bpz_progress(leftleg,rightleg,0,10) && !bpz_progress(origin,leftleg,NAN,1));
    bp_walk_burst(BP_PRECISE,&a,&st,&v,&hand);
    CHECK(a.yaw==0 && a.pitch==0);
    v.gun=bp_lookup("U_M200");
    CHECK(v.gun && bp_style(&v)==BP_TAP);
    v.visible=0;CHECK(bp_tick(&st,&v)==BP_IGNORE);
    puts("routes, formation, gaze and burst styles OK");
}
