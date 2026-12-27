/* Spawn legality has already been checked by squad_spawn_mate.
   Only the posterior ranking sees the position of friendly infantry. */
#include "relay_weights.h"
static float bp_relay_value(int i,int j,int t,int sq,const float *p,float *cost){
    float depth=bp_foothold(t,p);
    if(!(depth>0 && depth<=1) || bp_since_hit(j)<120)return 0;
    int held=0,total=0,closest=-1;
    float dist=INFINITY;
    for(int k=0;k<32 && k<g_flagN;k++){
        BPFlag *a=bp_flags+k;
        if(!a->valid || a->identity!=g_flag[k])continue;
        total++;
        if(flag_ours(k,t)){held++;continue;}
        float d=bp_metres(p,a->pos);
        if(d<dist){dist=d;closest=k;}
    }
    if(closest<0)return 0;
    const float *goal=bp_flags[closest].pos;
    int tight=0,local=0,fight=0,at=0;
    for(int n=0;n<H->botCount;n++){
        BPTeam *s=bp_team+n;
        if(i==n || !s->mobile || s->team!=t || player_vehicle(H->bots[n]))continue;
        const float *a=n==j?p:s->position;
        float d=bp_metres(p,a);
        tight+=d<16;local+=d<40;fight+=d<16 && DRIVE(n)->enemy;
        at+=bp_metres(goal,a)<32;
    }
    float x[]={1,tight/8.f,local/16.f,fight/4.f,dist/160.f,
        fabsf(p[1]-goal[1])/10,at/8.f,held/(float)total};
    float logit=0;
    for(int a=0;a<8;a++)logit+=bp_relay_w[a]*bf_unit(x[a]);
    float odds=1/(1+expf(-logit));
    int radio=bp_live_beacon(t,sq,p);
    float drive=bp_raid_drive(j);
    bpd_reinforce(&drive,cost,depth,radio);
    float rating=bpd_priority(drive,odds,bp_raiders[t].stall,bp_siege_level(t),tight,fight,radio);
    if(bpg_trial)bot_log("guerrilla: candidate team=%d squad=%d frame=%u b=%d mate=%d depth=%.2f odds=%.3f radio=%d local=%d rating=%.2f",
        t,sq,H->frame,i,j,depth,odds,radio,tight,rating);
    return rating;
}
