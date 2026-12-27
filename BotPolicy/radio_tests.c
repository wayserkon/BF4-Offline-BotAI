#define main team_suite
#include "team_tests.c"
#undef main
#undef player_squad
enum { ORD_NEED_MEDIC=1,ORD_NEED_AMMO=3,ORD_NEED_REPAIR=6,ORD_NEED_RIDE=7,
       ORD_GO_GO_GO=8,ORD_NEGATIVE=10,ORD_AFFIRMATIVE=13,ORD_GET_IN=15,ORD_GET_OUT=16 };
static char message[256];
static int groups[8]={1,1,2,2,2,1,1};
static int fixture_squad(char *p){
    for(int j=0;j<7;j++)if(p==(char*)actors[j])return groups[j];
    return 0;
}
#define player_squad(p) fixture_squad(p)
#define chat_rcon(...) snprintf(message,sizeof message,__VA_ARGS__)
#define bot_say_later(...) ((void)0)
#define bot_say(...) ((void)0)
#define is_pilot_bot(i) 0
#define vehicle_valid(v) 0
#define bp_key_vehicle(v) 0
#define bp_strategy_goal(team,sq) 1
#define bf_member(p) 1
static struct {int n;} g_inject[8];
static int g_repVeh[8];
static struct {const char *level;} fixture_nav={"fixture"};
#define BF_FIELD 1
#define g_nav (&fixture_nav)
#include "radio.inc"
#undef g_nav
#undef BF_FIELD
#include "field.h"
static char *br_only,*g_rideFor[8],*g_boardVeh[8];
static int g_brain=1,g_sRider[8],g_ordN;
typedef struct {char *from,*to;unsigned type;} OrderEv;
static OrderEv g_ord[8];
typedef struct {char *client;int last;} BFTicket;
static BFTicket bf_ticket[3],bf_jobs[8];
#define bf_end_give(i) (g_giveOn[i]=0)
#define player_name(p,b,n) snprintf(b,n,"[BOT] Medic US %d",bot_index(p))
#define find_player_by_name(n) ((char*)actors[5])
#define bot_dist_to(i,p) 8
#define repair_call_by(...) ((void)0)
#define ride_request(...) ((void)0)
#define vehicle_speed(v) 0
#define vehicle_kind(v) 0
#define VK_LIGHT 1
#define vehicle_free_seats(v,p) 0
#define vehicle_health_frac(v) 1
#include "radio_host.inc"
int main(void){
    host.frame=900;host.botCount=5;
    for(int i=0;i<5;i++){
        host.bots[i]=(char*)actors[i];actors[i][0]=15;actors[i][2]=15;
        bp_team[i]=(BPTeam){.mobile=1,.body=host.bots[i],.team=1,.squad=groups[i],.position={15,0,15}};
    }
    bp_flag_update();br_leaders();char *player=(char*)actors[5];
    CHECK(br_captain(player) && br_captain(host.bots[2]));
    CHECK(br_scope(0,1,0,0)==BR_LOCAL && br_scope(0,1,1,0)==BR_SIDE);
    CHECK(br_scope(0,1,0,1)==BR_SIDE && br_scope(1,1,1,1)==BR_DIRECT);
    CHECK(!br_reaches(1,1,2,1,BR_SIDE,-1,1));
    CHECK(!br_reaches(1,1,1,2,BR_LOCAL,-1,1));
    CHECK(br_reaches(1,1,1,2,BR_DIRECT,2,2));
    CHECK(br_chat("p","!进攻 B",0) && br_moves[0].until && br_moves[1].until && !br_moves[2].until);
    CHECK(strstr(message,"\tsquad\t1\t1") && !strstr(message,"\tall"));
    CHECK(br_chat("p","!取消",0) && !br_moves[0].until);
    host.frame+=180;message[0]=0;
    CHECK(br_chat("p","@2 go B",0) && br_moves[2].until && !br_moves[3].until && !message[0]);
    CHECK(br_move(2,actors[2]));host.frame+=800;CHECK(!br_move(2,actors[2]));
    CHECK(br_chat("p","@Medic US 3 弹药",0) && g_ordN==1 && g_ord[0].to==host.bots[3]);
    CHECK(br_chat("p","@99 go",0) && !br_moves[1].until);
    CHECK(!br_chat("p","!map",1) && !br_chat("p","!help",0));
    host.frame+=200;
    CHECK(br_chat("p","!go B",1) && br_moves[3].until);
    br_message(1,2,BR_SIDE,2,"测试",0);CHECK(strstr(message,"\tteam\t1") && !strstr(message,"\tall"));
    message[0]=0;br_message(1,2,BR_SIDE,2,"重复",0);CHECK(!message[0]);
    br_message(1,2,BR_DIRECT,2,"私发",0);CHECK(!message[0]);
    host.frame+=1300;br_message(1,1,BR_LOCAL,2,"跨队",0);CHECK(!message[0]);
    br_cancel(player,-1);
    CHECK(br_plan(host.bots[2],(BRCall){ORD_GO_GO_GO,BR_SIDE,1,-1})>0);
    CHECK(!br_moves[0].until && !br_moves[1].until);
    actors[5][3]=atan2f(110,20);
    CHECK(br_facing(player)==1);
    g_ord[0]=(OrderEv){player,host.bots[0],ORD_GO_GO_GO};
    CHECK(br_order(0) && br_moves[0].sender==player && br_moves[1].sender==player);
    CHECK(br_moves[1].flag==1);
    g_ord[0].type=ORD_NEGATIVE;br_order(0);
    CHECK(!br_moves[0].until && !br_moves[1].until);
    groups[5]=2;br_leaders();CHECK(!br_captain(player) && br_captain(host.bots[2]));
    CHECK(br_keep(5,150,2,100) && !br_keep(5,150,2,151));
    unsigned token=bp_call_sign("p");
    CHECK(token==0xf50c43efu);
    bp_roster(5,0,token,0);
    CHECK(bp_occupied(1) && !bp_occupied(2) && !bp_holder[2]);
    CHECK(!br_directive("p","go B",2) && !br_directive("p","go B",-1));
    CHECK(!br_directive("stranger","go B",1));
    host.frame+=1100;message[0]=0;
    CHECK(br_chat("p","!go B",1) && bp_directed(1,1,g_flag[1],0,host.frame));
    CHECK(strstr(message,"\tteam\t1") && !strstr(message,"\tall"));
    CHECK(!bp_directed(1,1,g_flag[1],0,host.frame+1800));
    CHECK(br_chat("p","!防守 A",1) && bp_directed(1,0,g_flag[0],1,host.frame));
    CHECK(br_chat("p","!go A",1) && bp_directed(1,0,g_flag[0],1,host.frame));
    CHECK(br_chat("p","!cancel",1) && !bp_directive[1].holder);
    CHECK(br_chat("p","!go B",1));bp_roster(5,1,token+1,0);
    CHECK(!bp_directive[1].holder);
    bp_roster(7,0,0,33);CHECK(bp_occupied(1) && !br_directive("p","go B",1));
    bp_roster(4,0,0,0);CHECK(!bp_occupied(1) && !bp_occupied(2));
    bp_command[1]=(BPCommand){.ready=1,.pending=1,.main=1,.other=-1,.rescue=-1};
    message[0]=0;host.frame=(host.frame/15+100)*15;host.botCount=0;br_tick();
    CHECK(strstr(message,"[指挥官]") && strstr(message,"\tteam\t1"));
    fixture_nav.level="XP0_Metro_ConquestLarge0";
    bp_flags[0].pos[0]=-196.304f;bp_flags[0].pos[2]=-400.929f;
    bp_flags[1].pos[0]=-197.793f;bp_flags[1].pos[2]=-528.641f;
    CHECK(br_letter(0)=='B' && br_letter(1)=='A' && br_flag(0)==1 && br_flag(1)==0);
    CHECK(br_flag(2)==-1);
    bp_roster(6,1,0,token);
    CHECK(br_chat("p","!进攻 B",2) && bp_directed(2,0,g_flag[0],0,host.frame));
    CHECK(!bp_directive[1].holder);
    memcpy(bp_flags[1].pos,bp_flags[0].pos,sizeof bp_flags[0].pos);
    CHECK(br_flag(1)==-1);
    puts("Squad leadership, targeting, channels, throttling and expiry passed");
    return 0;
}
