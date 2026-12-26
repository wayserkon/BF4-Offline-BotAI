/* Exercise the same allocator as the live host, with an in-memory roster. */
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#define CHECK(expr) do { if(!(expr)){fprintf(stderr,"line %d: %s\n",__LINE__,#expr);exit(1);} } while(0)
#define MAX_BOTS 64
#define BF_FIELD 1
static unsigned bp_spawned[MAX_BOTS];
#define SQUAD_SIZE 5
typedef struct { int team,squad,kit,alive,pilot,vehicle; } Member;
static Member members[128];
static char *pl[128];
static struct {unsigned frame; int botCount;char *bots[MAX_BOTS];} host,*H=&host;
static struct {int manual,enemy;} drive[MAX_BOTS];
static int g_sRider[MAX_BOTS],g_gliding[MAX_BOTS],g_reviving[MAX_BOTS],g_giveOn[MAX_BOTS],g_placeAt[MAX_BOTS];
static int n,bots,blocked,calls;
#define DRIVE(i) (&drive[i])
#define BOT_CLASS(i) members[i].kit
#define bot_log(...) ((void)0)
static int player_team(char *p){return ((Member*)p)->team;}
static int player_squad(char *p){return ((Member*)p)->squad;}
static int bot_index(char *p){
    for(int i=0;i<bots;i++)if(p==H->bots[i])return i;
    return -1;
}
static char *player_vehicle(char *p){return ((Member*)p)->vehicle?p:NULL;}
static char *player_soldier(char *p){return ((Member*)p)->alive?p:NULL;}
static int is_pilot_bot(int i){return members[i].pilot;}
static char *player_name(char *p,char *nm,int len){(void)nm;(void)len;return p;}
static int roster_ordinal(char *p,int *side){*side=player_team(p);return bot_index(p);}
static int roster_set(int i){return i/5+1;}
static int seats(int team,int s){
    int count=0;
    for(int q=0;q<n;q++)count+=members[q].team==team && members[q].squad==s;
    return count;
}
static int set_squad(char *p,int s){
    CHECK(bot_index(p)>=0 && s>=0 && s<=32);
    CHECK(!s || seats(player_team(p),s)<5);
    calls++;
    if(s && s==blocked)return 0;
    ((Member*)p)->squad=s;
    return 1;
}
static int bp_fleet_enabled[3],bp_fleet_home[3],g_boardUntil[64];
#define vehicle_valid(v) 1
#define bp_key_vehicle(v) 1
#define rd32(x) 0
#define bp_essential(i,v) 0
#include "fleet_squads.inc"
#include "player_squads.inc"
static void setup(int b,int h){
    H->botCount=bots=b;n=b+h;blocked=0;H->frame+=300;
    memset(drive,0,sizeof drive);
    for(int i=0;i<n;i++){
        members[i]=(Member){1,i<b?2+i/5:1,i%4,1,0,0};
        pl[i]=(char*)&members[i];
        if(i<b)H->bots[i]=pl[i];
    }
}
static int tick(int team,int used){
    int humans[33]={0},moves=used;
    for(int i=bots;i<n;i++){
        int s=members[i].squad;
        if(members[i].team==team && s>=1 && s<=32)humans[s]++;
    }
    H->frame+=15;calls=0;
    int handled=bp_player_squads(team,pl,n,humans,&moves);
    CHECK(calls==moves-used && moves<=4);
    return handled;
}
int main(void){
    setup(8,4);bp_spawned[6]=H->frame;
    CHECK(tick(1,0) && members[6].squad==1 && calls==1);
    bp_spawned[6]=0;
    setup(8,0);CHECK(!tick(1,0) && calls==0);
    setup(8,1);members[8].squad=0;CHECK(!tick(1,0) && calls==0);
    members[8].squad=1;members[8].alive=0;
    CHECK(tick(1,0) && calls==4 && seats(1,1)==5);
    for(int t=0;t<240;t++){tick(1,0);CHECK(!calls && seats(1,1)==5);}
    members[8].alive=1;members[8].squad=32;
    tick(1,0);CHECK(seats(1,32)==5 && calls==4);
    for(int i=0;i<bots;i++)if(members[i].squad==32){members[i].team=2;break;}
    tick(1,0);CHECK(calls==1 && seats(1,32)==5 && seats(2,32)==1);
    setup(9,3);members[11].squad=4;members[0].squad=1;
    members[0].vehicle=1;members[1].team=2;
    tick(1,2);CHECK(calls==2 && seats(1,1)==3 && seats(1,4)==3);
    tick(1,0);CHECK(calls==4 && seats(1,1)==5 && seats(1,4)==5);
    CHECK(members[0].squad==1 && members[1].squad==2);
    setup(9,1);members[0].pilot=1;members[1].vehicle=1;drive[2].manual=1;
    drive[3].enemy=1;g_reviving[4]=1;g_gliding[5]=1;g_sRider[6]=1;g_giveOn[7]=1;g_placeAt[8]=1;
    tick(1,0);CHECK(calls==0);
    g_reviving[4]=g_gliding[5]=g_sRider[6]=g_giveOn[7]=g_placeAt[8]=0;
    drive[3].enemy=0;tick(1,0);CHECK(calls==4 && seats(1,1)==5);
    setup(7,3);members[1].squad=0;members[3].alive=0;
    tick(1,0);CHECK(members[1].squad==1 && members[3].squad==1 && calls==2);
    setup(5,3);tick(1,0);CHECK(members[0].squad==1 && members[2].squad==1 && calls==2);
    setup(5,5);tick(1,0);CHECK(calls==0);
    setup(5,1);blocked=1;tick(1,0);CHECK(calls==1 && seats(1,1)==1 && seats(1,2)==5);
    blocked=0;for(int t=0;t<7;t++){tick(1,0);CHECK(calls==0);}
    tick(1,0);CHECK(calls==4 && seats(1,1)==5);
    setup(2,1);tick(1,0);CHECK(calls==2 && seats(1,1)==3);
    setup(63,1);
    for(int i=0;i<63;i++){members[i].team=i<31?1:2;members[i].squad=0;}
    for(int t=0;t<10;t++){tick(1,0);CHECK(seats(1,1)==5);}
    CHECK(!calls && !tick(2,0));
    for(int i=0;i<63;i++)CHECK((members[i].squad>0)==(i<31));
    setup(19,1);bp_fleet_enabled[1]=1;
    for(int i=4;i<19;i+=5)members[i].pilot=1;
    int human[33]={0,1};
    for(int step=0;step<30;step++){
        int moves=0;H->frame+=15;
        bp_player_squads(1,pl,n,human,&moves);bp_fleet_squads(1,human,&moves);
        CHECK(moves<=4 && seats(1,1)==5);
    }
    CHECK(members[4].squad==2 && members[9].squad==2 && members[14].squad==2);
    CHECK(seats(1,2)==5 && seats(1,3)==5 && seats(1,4)==5);
    int adopted=0;
    for(int i=0;i<19 && adopted<5;i++)if(members[i].squad>2){
        members[i].vehicle=1;adopted++;
    }
    for(int step=0;step<30;step++){
        int moves=0;H->frame+=15;bp_fleet_squads(1,human,&moves);
        CHECK(moves<=4 && seats(1,1)==5 && (step<29 || !moves));
    }
    for(int i=0;i<19;i++)if(members[i].vehicle)CHECK(members[i].squad==2);
    puts("Player squad fill, persistence, switch, rejection and 64-slot tests passed");
    return 0;
}
