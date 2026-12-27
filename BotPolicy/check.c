#include "engagement.h"
#include "handling.h"
#include "medic.h"
#include "response.h"
#include "tempo.h"
#include <stdio.h>
#include <stdlib.h>

static int failures, checks;
#define CHECK(expr) do { ++checks; if (!(expr)) { \
    fprintf(stderr, "Failed line %d: %s\n", __LINE__, #expr); ++failures; } } while (0)

static BPView view(int kit, float d) {
    BPView v = {0, 17, 123, (BPKit)kit, d, 1, 0, 1, 1, NULL};
    return v;
}

/* Return first trigger time, or -1. Keep the same opponent in sight. */
static int first(BPView v, unsigned step) {
    BPState s = {0};
    for (v.now=0; v.now <= 1500; v.now+=step)
        if (bp_tick(&s, &v) == BP_FIRE) return (int)v.now;
    return -1;
}
static void tests(void) {
    CHECK(bp_return_cost(3,12,0,0,100)<bp_return_cost(3,35,0,1,100));
    CHECK(bp_return_cost(3,12,0,1,100)<bp_return_cost(3,12,0,0,100));
    CHECK(bp_return_cost(3,12,4,1,100)==3 && bp_return_cost(3,12,0,1,901)==3);
    CHECK(bp_return_cost(3,NAN,0,1,100)==3);
    BPRetry backoff={0};
    CHECK(bp_eligible(&backoff,1,0,0));
    CHECK(!bp_eligible(&backoff,1,0,1) && !bp_eligible(&backoff,1,0,NAN));
    bp_result(&backoff,100,0);
    CHECK(!bp_eligible(&backoff,1,120,0) && bp_eligible(&backoff,1,130,0));
    bp_result(&backoff,140,0);
    CHECK(!bp_eligible(&backoff,1,180,0) && bp_eligible(&backoff,1,200,0));
    bp_result(&backoff,200,0);
    CHECK(!bp_eligible(&backoff,1,260,0) && bp_eligible(&backoff,2,260,0));
    CHECK(!bp_stagger(&backoff,270,0,-1) && bp_stagger(&backoff,280,260,-1));
    CHECK(!bp_stagger(&backoff,300,260,0) && bp_stagger(&backoff,320,260,-1));
    CHECK(!bp_stagger(&backoff,400,380,-1));
    bp_result(&backoff,400,1);
    CHECK(!bp_stagger(&backoff,401,400,-1));
    CHECK(bp_eligible(&backoff,3,420,0) && bp_stagger(&backoff,420,400,-1));
    CHECK(bp_queue_slot(59,0,60)==59 && bp_queue_slot(59,1,60)==0);
    CHECK(bp_queue_slot(59,1,0)==-1 && bp_queue_slot(60,1,59)==2);
    CHECK(bp_drive_limit(20)==6200 && bp_drive_limit(200)==9200 && bp_drive_limit(800)==12500);
    CHECK(!bp_drive_replan(29,3,20,1) && bp_drive_replan(30,3,20,1));
    CHECK(!bp_drive_replan(31,3,2,19) && bp_drive_replan(31,3,2,9));
    CHECK(!bp_drive_replan(180,0,1,0) && bp_drive_replan(181,0,1,0));
    CHECK(!bp_drive_replan(600,1,2,30) && bp_drive_replan(601,1,2,30));
    for(int n=1;n<=16;n++)for(int j=0;j<6;j++){
        int a=bp_lane(j,n,0,n/2),c=bp_lane(j,n,1,n-1);
        CHECK(a>=0 && a<n && c>=0 && c<n);
    }
    CHECK(bp_lane(1,5,0,2)==2 && bp_lane(2,5,0,2)==2 && bp_lane(0,0,0,-1)<0);
    BPBalance b={0};int teams[64];
    for(int i=0;i<64;i++)teams[i]=1+i%2;
    for(int t=0;t<90000;t+=6000){bp_score(&b,1,t,900,1500);CHECK(!b.level);}
    bp_score(&b,1,90000,1300,1500);CHECK(!b.level);
    for(int t=96000;t<=162000;t+=6000)bp_score(&b,1,t,900,1500);
    CHECK(b.level==1 && b.side==1 && bp_select(&b,teams,64)==8);
    for(int i=0;i<64;i++)CHECK(!bp_boost[i] || teams[i]==1);
    bp_score(&b,1,168000,1450,1500);CHECK(b.level>0 && b.level<1);
    bp_score(&b,1,174000,1450,1300);CHECK(!b.level);
    for(int t=180000;t<=246000;t+=6000)bp_score(&b,1,t,1400,800);
    CHECK(b.side==2 && b.level==1 && bp_select(&b,teams,59)==7);
    bp_score(&b,1,262000,1400,800);CHECK(!b.level);
    bp_score(&b,2,268000,1500,900);CHECK(!b.side && !bp_select(&b,teams,64));
    BPView assisted=view(0,10);BPHandling u={0},w={0};
    int ordinary=first(assisted,1);
    bp_follow(&u,&assisted,0,0,0,10,0,1);
    bp_boost[16]=1;
    CHECK(first(assisted,1)==ordinary);
    bp_follow(&w,&assisted,0,0,0,10,0,1);
    CHECK(w.aim_chance<u.aim_chance && w.kick_chance<u.kick_chance);
    assisted.visible=0;CHECK(first(assisted,1)<0);
    bp_boost[16]=0;
    for(int n=2;n<=64;n++){
        int hist[2][5]={{0}};
        bp_assign(teams,n,23,hist);
        for(int team=0;team<2;team++){
            int *h=hist[team];
            CHECK(h[0]+h[1]+h[2]+h[3]+h[4]==(n+1-team)/2);
            CHECK(h[0]==h[4] && h[1]==h[3]);
            if(n==60)CHECK(h[0]==3 && h[1]==6 && h[2]==12);
        }
    }
    assisted.visible=1;
    unsigned prev=100;
    for(int t=-2;t<=2;t++){
        BPHandling h={0};
        bp_tiers[16]=t;
        CHECK(first(assisted,1)==ordinary);
        bp_follow(&h,&assisted,0,0,0,10,0,1);
        CHECK(h.aim_chance<prev && h.aim_chance>0);
        prev=h.aim_chance;
    }
    for(int i=0;i<64;i++)bp_tiers[i]=0;
    for (int k=0;k<BP_COUNT;++k) {
        BPView v=view(k,8);
        CHECK(first(v,10)>=180 && first(v,10)<=300);
        v.facing=-1; v.distance=3;
        CHECK(first(v,10)>0);
        v.distance=4;
        CHECK(first(v,10)==-1);
        v.facing=1;
        v.distance=bp_range[k].automatic+1;
        CHECK(first(v,10)==-1);
        v.recent_attacker=1;
        CHECK(first(v,10)>0);
        v.visible=0;
        CHECK(first(v,10)==-1);
        v.visible=1; v.aligned=0;
        CHECK(first(v,10)==-1);
        v.aligned=1; v.distance=bp_range[k].retaliate+1;
        CHECK(first(v,10)==-1);
        v.distance=NAN;
        CHECK(first(v,10)==-1);
    }
    BPView v=view(BP_RIFLE,20);
    BPState s={0};
    CHECK(bp_tick(&s,&v)==BP_WAIT);
    for(v.now=10; v.now<s.delay; v.now+=10) CHECK(bp_tick(&s,&v)==BP_WAIT);
    CHECK(bp_tick(&s,&v)==BP_FIRE);
    v.visible=0; ++v.now;
    CHECK(bp_tick(&s,&v)==BP_IGNORE);
    v.visible=1; ++v.now;
    CHECK(bp_tick(&s,&v)==BP_WAIT);
    v.now+=200; ++v.target;
    CHECK(bp_tick(&s,&v)==BP_WAIT && s.first==v.now);
    v.now+=1000;
    CHECK(bp_tick(&s,&v)==BP_WAIT);
    /* Inside both guaranteed detection regions, only the kit should change. */
    v.distance=10; v.now+=20; CHECK(bp_tick(&s,&v)==BP_WAIT);
    v.kit=BP_PISTOL; v.now+=100;
    CHECK(bp_tick(&s,&v)==BP_WAIT && s.first==v.now);
    v.target=0;
    CHECK(bp_tick(&s,&v)==BP_IGNORE);
    v=view(BP_RIFLE,100); v.recent_attacker=1;
    int n=0;
    for(v.now=0;v.now<1000;v.now+=10)n+=bp_tick(&s,&v)==BP_FIRE;
    CHECK(n>0 && n<=20);
    v.recent_attacker=0;
    CHECK(bp_tick(&s,&v)==BP_IGNORE);
    v=view(BP_RIFLE,10); v.now=UINT32_MAX-100;
    CHECK(bp_tick(&s,&v)==BP_WAIT);
    v.now+=150; CHECK(bp_tick(&s,&v)==BP_WAIT);
    v.now+=200; bp_tick(&s,&v);
    v.now+=150; CHECK(bp_tick(&s,&v)==BP_FIRE);
    v.distance=130; CHECK(bp_tick(&s,&v)==BP_IGNORE);
    v=view(BP_RECON,50); v.aligned=0;
    for(v.now=0;v.now<900;v.now+=20)bp_tick(&s,&v);
    CHECK(bp_tick(&s,&v)==BP_TRACK);
    v.aligned=1; CHECK(bp_tick(&s,&v)==BP_FIRE);
    v.now+=60; CHECK(bp_tick(&s,&v)==BP_PAUSE);
    for (unsigned i=1;i<=64;++i) {
        v=view(BP_RIFLE,70); v.personality=i;
        CHECK((first(v,8)>=0)==(first(v,34)>=0));
        float limit=bp_limit(&v);
        v.now+=60000;
        CHECK(bp_limit(&v)==limit);
    }
}

static void motion_checks(void){
    CHECK(bp_point_state(1,2,0,1,0)==BP_LOSING);
    CHECK(bp_point_state(1,1,0,1,0)==BP_LOSING);
    CHECK(bp_point_state(1,1,0,0,0)==BP_TAKING);
    CHECK(bp_point_state(2,2,2,2,1)==BP_CONTEST);
    CHECK(bp_point_state(2,2,2,2,0)==BP_OWN);
    CHECK(bp_point_state(2,1,1,1,0)==BP_HOSTILE);
    CHECK(bp_point_state(2,0,0,0,0)==BP_NEUTRAL);
    CHECK(!bp_flank_slots(BP_TAKING,4,4) && !bp_flank_slots(BP_CONTEST,9,2));
    CHECK(bp_flank_slots(BP_TAKING,6,5)==1 && bp_flank_slots(BP_OWN,8,5)==2);
    BPToss calm=bp_toss(10,0,0,22,109), rushed=bp_toss(25,1,1,22,109);
    CHECK(!calm.miss && rushed.miss && rushed.chance>calm.chance);
    CHECK(fabsf(rushed.side)>fabsf(calm.side) && fabsf(rushed.depth)>fabsf(calm.depth));
    BPToss left=bp_toss(20,1,0,0,0), right=bp_toss(20,1,0,0,3);
    CHECK(left.side<0 && right.side>0 && left.depth<0 && right.depth>0);
    CHECK(bp_map_order(19,90,1,1,0,0,0,0,1,2)==BP_STAY);
    CHECK(bp_map_order(19,90,0,1,0,0,0,0,1,1)==BP_PUSH);
    CHECK(bp_map_order(19,90,0,1,0,0,0,0,1,2)==BP_FLANK);
    CHECK(bp_map_order(19,90,0,0,0,0,0,0,1,2)==BP_WATCH);
    CHECK(bp_map_order(19,90,0,1,1,0,0,0,1,2)==BP_WATCH);
    CHECK(bp_map_order(19,90,0,1,0,1,0,0,1,2)==BP_AVOID);
    CHECK(bp_map_order(19,90,0,1,0,1,1,0,1,2)==BP_WATCH);
    CHECK(bp_map_order(19,90,0,1,0,0,0,1,1,2)==BP_WATCH);
    CHECK(bp_map_order(66,90,0,1,0,0,0,0,0,2)==BP_STAY);
    CHECK(bp_map_order(20,30,0,1,0,0,0,0,1,2)==BP_WATCH);
    CHECK(bp_step_radius(0,0,0,0)==0 && bp_step_radius(20,0,0,0)==0);
    CHECK(bp_step_radius(6,0,0,0)==32 && bp_step_radius(3,0,0,0)==22);
    CHECK(bp_step_radius(1,0,0,0)==12 && bp_step_radius(1,1,0,0)==7);
    CHECK(bp_step_radius(6,0,0,1)<15 && bp_step_radius(6,0,3,1)<9);
    CHECK(!bp_step_radius(5,0,6,0) && !bp_step_radius(NAN,0,0,1));
    CHECK(bp_run(6,.46f,0) && bp_run(4,.4f,0) && bp_run(2,.4f,1));
    CHECK(!bp_run(2.8f,.3f,0) && bp_run(9,.65f,0) && !bp_run(9,.78f,0));
    CHECK(!bp_run(20,1,1) && !bp_run(.9f,0,1));
    CHECK(bp_escape_jump(1,4,15,35) && !bp_escape_jump(1,4,42,35));
    CHECK(!bp_escape_jump(0,4,15,35) && !bp_escape_jump(1,2,19,3));
    CHECK(bp_throw_ok(14,2,1,1,1) && !bp_throw_ok(14,2,2,1,1));
    CHECK(!bp_throw_ok(9,0,0,1,1) && !bp_throw_ok(27,0,0,1,1));
    CHECK(!bp_throw_ok(14,0,0,0,1) && !bp_throw_ok(14,0,0,1,0));
    float from[]={0,1,0},impact[]={0,1,25},near[]={0,1,19},cross[]={0,1,5},away[]={4,1,6};
    CHECK(bp_friendly_block(from,impact,near,8,0));
    CHECK(bp_friendly_block(from,impact,cross,5,1) && !bp_friendly_block(from,impact,away,5,1));
    CHECK(bp_attack_count(8,1)==8 && bp_attack_count(8,0)==0 && bp_attack_count(1,1)==1);
    CHECK(bp_partner_cost(13,1,0)<bp_partner_cost(8,0,0));
    CHECK(bp_partner_cost(16,1,1)<bp_partner_cost(10,1,0));
    CHECK(bp_escort_cost(14,1,0,1,1,1)<bp_escort_cost(14,1,1,1,1,0));
    CHECK(bp_escort_cost(5,0,0,1,1,0)<bp_escort_cost(40,1,1,1,1,1));
    CHECK(bp_escort_cost(12,1,0,1,1,0)<bp_escort_cost(4,1,1,0,0,0));
    BPHandling h={0};BPView v=view(BP_RIFLE,25);
    bp_follow(&h,&v,0,0,0,25,0,0);
    unsigned steady=h.aim_chance, steadyKick=h.kick_chance;
    v.now=50;bp_follow(&h,&v,.3f,0,-.3f,25,.65f,-.65f);
    CHECK(h.aim_chance>steady && h.kick_chance>steadyKick);
    CHECK(h.lead_x<0 && h.cross>0);
    for(int i=0;i<50;++i){v.now+=50;bp_follow(&h,&v,.3f,0,-.3f,25,.65f,0);}
    CHECK(fabsf(h.lead_x)<.005f && h.aim_chance<=steady+1);
    v.target++;v.now+=32;bp_follow(&h,&v,0,0,4,25,0,.95f);
    CHECK(h.lag<0 && h.aim_chance>steady && !h.lead_x);
    BPHandling climb={0},observer={0},along={0};
    BPView up=view(BP_RIFLE,20);
    bp_follow3(&climb,&up,0,0,0,0,0,20,0,0,0,.8f);
    CHECK(climb.aim_chance>steady && !climb.lag);
    bp_follow3(&observer,&up,0,0,0,0,0,20,0,0,0,0);
    bp_follow3(&along,&up,0,0,0,0,20,20,0,0,0,0);
    for(int j=1;j<=8;j++){
        up.now+=50;
        bp_follow3(&climb,&up,0,0,0,0,.2f*j,20,0,0,0,0);
        bp_follow3(&observer,&up,0,.2f*j,0,0,0,20,0,0,0,0);
        bp_follow3(&along,&up,0,0,0,0,20+.2f*j,20+.2f*j,0,0,0,0);
    }
    CHECK(climb.cross>.5f && climb.lead_y>0 && !climb.lead_x && !climb.lead_z);
    CHECK(observer.cross>.5f && observer.move>.5f && fabsf(observer.lead_y)<1.e-5f);
    CHECK(along.cross<.001f);
    up.now+=50;
    bp_follow3(&observer,&up,0,1.6f,0,0,0,20,0,0,.3f,0);
    CHECK(observer.swing>.99f);
    up.now+=50;
    bp_follow3(&climb,&up,0,0,0,0,9,20,0,0,0,0);
    CHECK(!climb.cross && !climb.lead_y && !climb.vy);
    BPAim arc=bp_sight(&(BPHandling){0},0,40.4f,30,0,100,10,900,42);
    CHECK(fabsf(arc.pitch-atan2f(41.25f,30))<.0001f && arc.frame==900 && arc.enemy==42);
    for(int sign=-1;sign<=1;sign+=2){
        BPTurret seat={0};float pos[3]={0},to[3]={0,0,100},az=0,el=0;
        bp_turret(&seat,2,4,5,2,10,pos,to,0,&az,&el);
        to[1]=.25f*sign;az=el=0;
        bp_turret(&seat,2,4,5,2,60,pos,to,0,&az,&el);
        CHECK((el-seat.up)*sign>.001f);
        az=el=0;bp_turret(&seat,2,4,6,2,110,pos,to,0,&az,&el);
        CHECK(fabsf(el-seat.up)<.0001f && !seat.motion.vy);
    }
    CHECK(fabsf(bp_angle(-6.27f))<.02f);
    CHECK(bp_stand_ground(66,9,1,0) && bp_stand_ground(58,25,1,1));
    CHECK(!bp_stand_ground(35,8,1,0) && !bp_stand_ground(90,9,0,1));
    CHECK(!bp_stand_ground(75,36,1,1) && !bp_stand_ground(55,22,1,0));
    CHECK(bp_turn_gain(10)>bp_turn_gain(30) && bp_turn_gain(30)>bp_turn_gain(80));
    CHECK(bp_settled(.08f,.065f,6) && !bp_settled(.08f,.065f,45));
    CHECK(!bp_settled(.15f,.02f,2));
    int jumps=0;
    for(unsigned k=1;k<=1024;++k){
        BPHandling m={0};v.personality=k;v.distance=9;
        CHECK(!bp_approach(&m,&v,0));
        jumps+=bp_approach(&m,&v,1);
        CHECK(!bp_approach(&m,&v,1));
        if(m.jumped){v.target++; v.now+=500;CHECK(!bp_approach(&m,&v,1));}
    }
    CHECK(jumps>170 && jumps<300);
    for(unsigned kind=0;kind<3;kind++){
        BPTurret t={0}; float pos[3]={0},to[3]={0,0,100},az=0,el=0;
        bp_turret(&t,2,4,5,kind,10,pos,to,0,&az,&el);
        unsigned still=t.chance;
        CHECK(isfinite(az) && isfinite(el) && fabsf(az)>0);
        for(unsigned n=1;n<=39;++n){
            az=el=0;pos[0]+=.38f;to[0]-=.4f;
            bp_turret(&t,2,4,5,kind,10+n*40,pos,to,.09f*n,&az,&el);
            CHECK(isfinite(az+el) && fabsf(az)<.15f && fabsf(el)<.02f);
        }
        CHECK(t.chance>still);
        CHECK(t.chance<=68);
        // Come to a stop without switching targets. The extra turn and
        // crossing penalties should decay, even for the slower main gun.
        for(unsigned n=40;n<=150;++n){
            az=el=0;
            bp_turret(&t,2,4,5,kind,10+n*40,pos,to,.09f*39,&az,&el);
        }
        CHECK(t.chance==still && fabsf(t.motion.vx)<.001f);
        // A new target must not inherit the old target's velocity.
        to[0]+=.5f;az=el=0;
        bp_turret(&t,2,4,5,kind,6050,pos,to,.09f*39,&az,&el);
        CHECK(t.motion.vx>0);
        if(kind==2) CHECK(az>t.side);
        else CHECK(fabsf(az-t.side)<.0001f);
        az=.9f;el=0;
        bp_turret(&t,2,4,6,kind,6090,pos,to,.09f*39,&az,&el);
        CHECK(t.motion.vx==0 && t.motion.lag<0 && az<.9f);
        // Switching seats and re-acquiring after a gap both reset tracking.
        az=el=0;
        bp_turret(&t,2,7,6,kind,6130,pos,to,0,&az,&el);
        CHECK(t.seat==7 && t.chance==still && !t.motion.lag);
        to[0]+=.5f;az=el=0;
        bp_turret(&t,2,7,6,kind,6170,pos,to,1,&az,&el);
        CHECK(t.motion.vx>0);
        az=el=0;
        bp_turret(&t,2,7,6,kind,6900,pos,to,1,&az,&el);
        CHECK(!t.motion.vx && t.chance==still);
    }
    BPGap gap={0};
    CHECK(!bp_gap(&gap,1,2,40,0,1,0));
    CHECK(bp_gap(&gap,1,2,41,1,1,0) && bp_gap(&gap,1,2,82,1,0,0));
    CHECK(!bp_gap(&gap,1,2,83,1,0,0));
    CHECK(bp_gap(&gap,1,2,84,1,1,0) && !bp_gap(&gap,1,2,85,1,1,1));
    CHECK(!bp_gap(&gap,1,2,86,1,0,0));
    CHECK(bp_gap(&gap,1,2,90,1,1,0) && !bp_gap(&gap,1,3,91,1,0,0));
    CHECK(bp_gap(&gap,1,2,92,1,1,0) && !bp_gap(&gap,3,2,93,1,0,0));
    unsigned risks=0;
    for(unsigned at=0;at<3000;at+=3){
        unsigned risk=bp_rescue_style(BP_EXPOSED,0,at,17);
        risks+=!!risk;
        CHECK(risk==bp_rescue_style(BP_EXPOSED,0,at,17));
        CHECK(bp_rescue_style(BP_EXPOSED,1,at,-1)&BP_PLAYER);
        CHECK(bp_rescue_style(BP_SCREEN|BP_RELOAD_GAP,0,at,17));
    }
    CHECK(risks>110 && risks<210);
    CHECK(!bp_rescue_style(0,1,0,0));
    CHECK(bp_charge_time(BP_EXPOSED,50,200)==6);
    CHECK(bp_charge_time(BP_RELOAD_GAP,50,200)==14 && bp_charge_time(BP_PLAYER,50,200)==22);
    CHECK(bp_charge_time(BP_SCREEN,50,200)==40 && bp_charge_time(BP_SCREEN,50,2)==6);
    CHECK(bp_charge_time(BP_PLAYER,4,200)==4);
    CHECK(bp_final_approach(1.01f,0) && bp_final_approach(3.25f,-.4f));
    CHECK(!bp_final_approach(3.26f,0) && !bp_final_approach(2,.9f));
    CHECK(!bp_final_approach(1,0) && !bp_final_approach(NAN,0));
    CHECK(bp_in_reach(.95f,.1f) && !bp_in_reach(.8f,.83f) && !bp_in_reach(.6f,.9f));
    CHECK(!bp_in_reach(NAN,0) && !bp_in_reach(.5f,NAN));
    BPRetired removed={41,55,400};
    CHECK(bp_forced_exit(&removed,41,55,402) && !bp_forced_exit(&removed,41,55,431));
    CHECK(!bp_forced_exit(&removed,41,56,402) && !bp_forced_exit(&removed,42,55,402));
    CHECK(!bp_forced_exit(&removed,0,55,402) && !bp_forced_exit(&removed,41,0,402));
    BPRescueProgress progress={10,100};
    CHECK(!bp_rescue_stalled(&progress,9.7f,248) && bp_rescue_stalled(&progress,9.7f,251));
    CHECK(!bp_rescue_stalled(&progress,9,252) && !bp_rescue_stalled(&progress,9,402));
    CHECK(bp_rescue_stalled(&progress,9,403) && bp_rescue_stalled(&progress,NAN,404));
    CHECK(!bp_lookup("U_Unknown") && !bp_lookup("U_P90_Silencer"));
    CHECK(bp_lookup("XP3/Gameplay/Weapons/SAIGA20K/U_SAIGA_20K")==bp_lookup("saiga20k"));
    for(unsigned i=0;i<BP_GUN_COUNT;i++){
        const BPGun *g=bp_guns+i;
        CHECK(bp_lookup(g->key)==g && g->active<g->back && g->hold && g->rest);
        v=view(g->style,8);v.gun=g; CHECK(first(v,10)>=180);
        v.distance=g->active+1;CHECK(first(v,10)<0);
        v.recent_attacker=1;CHECK(first(v,10)>0);
        v.distance=g->back+1;CHECK(first(v,10)<0);
    }
    fprintf(stderr,"%u gun profiles, %d jumps in 1024 approaches\n",(unsigned)BP_GUN_COUNT,jumps);
}

static int sample(int k, int distance, int retaliate, int *ms) {
    int n=0, total=0;
    BPView v=view(k,(float)distance);
    v.recent_attacker=retaliate;
    for (unsigned a=1;a<=64;a++) for (unsigned b=1;b<=64;b++) {
        v.personality=a;
        v.target=b;
        int t=first(v,10);
        if(t>=0){n++; total+=t;}
    }
    *ms=n?total/n:-1;
    return n;
}
int main(void) {
    tests();motion_checks();
    const char *kit[]={"Rifle","Carbine","Support","Recon","Pistol"};
    puts("kit,metres,initiated,returned,pairs,init_mean_ms,return_mean_ms");
    for (int k=0;k<BP_COUNT;++k) {
        int prev=4096;
        for(int d=5;d<=225;d+=5) {
            int a,b;
            int active=sample(k,d,0,&a),back=sample(k,d,1,&b);
            CHECK(active<=prev && back>=active);
            CHECK(d<=bp_range[k].automatic || active==0);
            CHECK(d<=bp_range[k].retaliate || back==0);
            printf("%s,%d,%d,%d,4096,%d,%d\n",kit[k],d,active,back,a,b);
            prev=active;
        }
    }
    /* More than 20 million fixed-distance observations. The idealized
       shooter is already aligned, so first trigger = delay rounded to 10 ms. */
    for(unsigned k=0;k<BP_GUN_COUNT;k++){
        const BPGun *g=bp_guns+k;
        for(int d=5;d<=225;d+=5){
            int n[2]={0},sum[2]={0};
            BPView v=view(g->style,d);v.gun=g;
            for(unsigned a=1;a<=64;a++)for(unsigned b=1;b<=64;b++){
                v.personality=a;v.target=b;
                for(int r=0;r<2;r++){
                    v.recent_attacker=r;
                    BPState st={0};
                    if(bp_tick(&st,&v)!=BP_WAIT)continue;
                    n[r]++;sum[r]+=10*((st.delay+9)/10);
                }
            }
            printf("%s,%d,%d,%d,4096,%d,%d\n",g->label,d,n[0],n[1],n[0]?sum[0]/n[0]:-1,n[1]?sum[1]/n[1]:-1);
        }
    }
    fprintf(stderr,"%d checks, %d failures\n", checks,failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
