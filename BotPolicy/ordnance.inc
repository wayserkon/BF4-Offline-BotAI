/* Actual grenade slot of the spawned bot, as reported by the engine.
   No kit changes. A throw command is not confirmation of detonation. */
#include "smoke.h"
static int bf_grenade[MAX_BOTS];
static const char *bf_item_name[]={"unknown","frag","M18","M34","flash","flare"};
static BFArea bf_zones[16];
/* Prevent two throwers covering the same gap before inventory confirms it.
   This reservation is never used as smoke for movement or visibility. */
static BFArea bf_screens[MAX_BOTS];
static unsigned bf_ring;
static void bf_screen_reset(void){
    memset(bf_zones,0,sizeof bf_zones);bf_ring=0;
    memset(bf_screens,0,sizeof bf_screens);
    memset(bf_smoke_kit_at,0,sizeof bf_smoke_kit_at);
}
static int bf_kit_grenade(char *pl){
    char *kit=pl+rd32(EXE(0x02610c60)),name[96]={0};
    char *item=(char *)rd64(kit+0x20+6*0xc0);
    int kind=BF_UNKNOWN;
    if(item && safe_read((void*)rd64(item+0x10),name,95))kind=bf_item(name);
    return kind;
}
/* A first wave can leave before the pressure estimate rises. Give a
   depleted squad a chance to carry a screen on the next normal spawn. */
static float bf_screen_need(int i,int team,int squad,int row){
    float need=bp_siege_level(team);
    if(!g_brain || team<1 || team>2 || g_flagN<2 || squad<1 || squad>32 ||
       (row!=0 && row!=2 && row!=5) || need>=.95f)return need;
    for(int j=0;j<H->botCount;j++){
        char *pl=H->bots[j];
        if(j==i || !pl || player_team(pl)!=team || player_squad(pl)!=squad)continue;
        char *so=player_soldier(pl);
        if(!so || bf_kit_grenade(pl)!=BF_SMOKE)continue;
        int mag,reserve;
        if(!bf_stock(so,6,&mag,&reserve) || mag+reserve>0)return need;
    }
    return .95f;
}
static void bf_inventory(int i,char *pl){
    int kind=bf_grenade[i]=bf_kit_grenade(pl);
    bot_log("field: kit b=%d grenade=%s style=%d paddles=%d",i,bf_item_name[kind],
            bf_style(i,player_team(pl)),!!kit_gadget_action(pl,"defib"));
}
static int bf_smoked(const float *a,const float *b){
    if(!bf_ring || bp_metres(a,b)<3.f)return 0;
    for(int k=0;k<16;k++){
        BFArea *z=bf_zones+k;
        if(z->kind==BF_SMOKE && H->frame>=z->start && H->frame<z->end && bf_cloud(a,b,z->p,5.7f))return 1;
    }
    return 0;
}
static void bf_area(int i,const float *p){
    int kind=bf_grenade[i];
    bf_record_use(i,kind,p);
    bot_log("field: release b=%d grenade=%s command=1",i,bf_item_name[kind]);
}
static void bf_confirm_area(int i,int kind,const float *p,unsigned at){
#ifdef BP_JOBS
    if(kind==BF_FRAG)bpo_blast(p);
#endif
    int team=player_team(H->bots[i]);
    if(kind==BF_SMOKE)bf_screens[i].end=0;
    if(kind!=BF_SMOKE && kind!=BF_FIRE && kind!=BF_FLASH)return;
    BFArea *z=bf_zones+(bf_ring++%16);
    z->kind=kind;z->team=team;z->start=at+(kind==BF_SMOKE?118:87);
    z->end=z->start+(kind==BF_SMOKE?540:kind==BF_FIRE?300:64);
    memcpy(z->p,p,12);
#ifdef BP_NAV_RECORD
    if(kind==BF_SMOKE)
        bot_log("screen: zone b=%d team=%d frame=%u start=%u end=%u x=%.2f y=%.2f z=%.2f",
                i,team,H->frame,z->start,z->end,p[0],p[1],p[2]);
#endif
}
static int bf_near_cloud(int team,const float *p){
    for(int k=0;k<16;k++){
        BFArea *z=bf_zones+k;
        if(z->kind==BF_SMOKE && team==z->team && H->frame<z->end && z->end-H->frame<=658 &&
           fabsf(z->p[1]-p[1])<2.3f && bp_metres(z->p,p)<9.2f)return 1;
    }
    return 0;
}
static int bf_screen_reserved(int team,const float *p){
    for(int j=0;j<H->botCount;j++){
        BFArea *z=bf_screens+j;
        if(z->team==team && z->start<=H->frame && H->frame<z->end &&
           fabsf(z->p[1]-p[1])<2.3f && bp_metres(z->p,p)<9.2f)return 1;
    }
    return 0;
}
static int bf_throw_plan(int i,const float *p);
static void bf_sound(int i,char *so,const float *p,float bearing,float range);
